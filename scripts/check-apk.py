#!/usr/bin/env python3
# SPDX-License-Identifier: GPL-3.0-or-later

"""Check the complete APK published by the APK workflow, independently of build logs."""

import argparse
from collections import Counter
from pathlib import Path
import re
import struct
import zipfile


REQUIRED_FILES = (
    "AndroidManifest.xml",
    "classes.dex",
    "lib/arm64-v8a/libikernel.so",
    "lib/arm64-v8a/libidroidpanel.so",
    "lib/arm64-v8a/libidroidrelay.so",
    "lib/arm64-v8a/libfwprep.so",
    "lib/arm64-v8a/libgpuhost.so",
    "lib/arm64-v8a/libreims_vgpu.so",
    "lib/arm64-v8a/libreims_vgpu_compile.so",
    "lib/arm64-v8a/libvulkan_freedreno.so",
    "lib/arm64-v8a/libidroid_vulkan.so",
    "lib/arm64-v8a/libfile_redirect_hook.so",
    "lib/arm64-v8a/libgsl_alloc_hook.so",
    "lib/arm64-v8a/libhook_impl.so",
    "lib/arm64-v8a/libmain_hook.so",
    "assets/gpu/reims-graphics.bundle/Info.plist",
    "assets/gpu/reims-graphics.bundle/reims-graphics",
    "assets/audio/iDroidAudio.driver/Info.plist",
    "assets/audio/iDroidAudio.driver/iDroidAudio",
    "assets/daemons/idroid-installd",
    "assets/daemons/idroid-dns",
    "assets/LICENSE",
    "assets/NOTICES.txt",
)
# build-gpu.sh creates an empty marker whose name carries the pinned protocol version.
WIRE_PREFIX = "assets/gpu/reims-graphics.bundle/wire-version-"


def check_guest_library(data, name):
    """Catch dependency-free guest libraries, which iOS dyld refuses to load.

    Mach-O's public loader.h defines these headers and command numbers. This checks
    the load declarations only; it cannot replace loading the image on the guest.
    """
    def fail(reason):
        raise ValueError(name + ": " + reason)

    if data[:4] == b"\xca\xfe\xba\xbe":  # universal Mac bundle (fat_header/fat_arch)
        if len(data) < 8:
            fail("truncated universal Mach-O header")
        count, = struct.unpack_from(">I", data, 4)
        if count == 0 or count > (len(data) - 8) // 20:
            fail("invalid universal Mach-O architectures")
        for i in range(count):
            offset, size = struct.unpack_from(">II", data, 8 + i * 20 + 8)
            if offset < 8 + count * 20 or size > len(data) - offset:
                fail("invalid universal Mach-O slice")
            check_guest_library(data[offset:offset + size], name + " slice " + str(i))
        return
    if len(data) < 32 or data[:4] != b"\xcf\xfa\xed\xfe":
        fail("expected a 64-bit Mach-O guest library")
    filetype, count, size = struct.unpack_from("<III", data, 12)
    if filetype not in (6, 8):  # MH_DYLIB, MH_BUNDLE
        fail("expected MH_DYLIB or MH_BUNDLE")
    if size > len(data) - 32 or count > size // 8:
        fail("invalid Mach-O load command bounds")
    pos, end, dependencies = 32, 32 + size, 0
    for _ in range(count):
        if pos + 8 > end:
            fail("truncated Mach-O load command")
        command, length = struct.unpack_from("<II", data, pos)
        if length < 8 or length % 8 or length > end - pos:
            fail("invalid Mach-O load command size")
        # LOAD_DYLIB, LOAD_WEAK_DYLIB, REEXPORT_DYLIB, LOAD_UPWARD_DYLIB. ID_DYLIB
        # names this image and is deliberately excluded: it supplies no dependency.
        if command in (0xc, 0x80000018, 0x8000001f, 0x80000023):
            if length < 24:
                fail("truncated dylib load command")
            start, = struct.unpack_from("<I", data, pos + 8)
            if start < 24 or start >= length:
                fail("invalid dylib dependency name offset")
            dependency = data[pos + start:pos + length].split(b"\0", 1)
            if len(dependency) != 2 or not dependency[0]:
                fail("invalid dylib dependency name")
            dependencies += 1
        pos += length
    if pos != end:
        fail("Mach-O load command size mismatch")
    if not dependencies:
        fail("no dynamic library dependencies; iOS dyld requires linked system libraries")


def check_apk(path):
    with zipfile.ZipFile(path) as archive:
        counts = Counter(archive.namelist())
        problems = []
        for name in REQUIRED_FILES:
            if counts[name] == 0:
                problems.append("missing " + name)
            elif counts[name] != 1:
                problems.append("duplicate " + name)
            elif archive.getinfo(name).file_size == 0:
                problems.append("empty " + name)
        markers = [name for name in counts if re.fullmatch(re.escape(WIRE_PREFIX) + r"[0-9]+", name)]
        if len(markers) != 1:
            problems.append("expected exactly one GPU wire-version marker")
        elif counts[markers[0]] != 1:
            problems.append("duplicate " + markers[0])
        if problems:
            raise ValueError("; ".join(problems))
        bad = archive.testzip()
        if bad:
            raise ValueError("CRC check failed: " + bad)
        for name in counts:
            if ((name.startswith("assets/gpu") and name.endswith("/reims-graphics"))
                    or (name.startswith("assets/daemons/") and name.endswith(".dylib"))):
                if counts[name] != 1:
                    raise ValueError("duplicate " + name)
                check_guest_library(archive.read(name), name)


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("apk", type=Path)
    args = parser.parse_args()
    try:
        check_apk(args.apk)
    except (OSError, ValueError, RuntimeError, zipfile.BadZipFile) as error:
        parser.exit(1, "check-apk: " + str(error) + "\n")
    print("check-apk: complete APK verified: " + str(args.apk))


if __name__ == "__main__":
    main()
