#!/usr/bin/env python3
# SPDX-License-Identifier: GPL-3.0-or-later

"""Check the complete APK published by the APK workflow, independently of build logs."""

import argparse
from collections import Counter
from pathlib import Path
import re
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
