# SPDX-License-Identifier: GPL-3.0-or-later

import argparse
import importlib.util
from pathlib import Path
import tempfile
import subprocess
import struct
import sys
import unittest
import warnings
import zipfile


ROOT = Path(__file__).resolve().parents[2]


def module(name, path):
    spec = importlib.util.spec_from_file_location(name, ROOT / path)
    result = importlib.util.module_from_spec(spec)
    spec.loader.exec_module(result)
    return result


checker = module("check_apk", "scripts/check-apk.py")
packager = module("local_test_apk", "scripts/build-local-test-apk.py")


def guest_library(linked=True, filetype=8):
    dependency = b"/usr/lib/libSystem.B.dylib\0"
    length = (24 + len(dependency) + 7) & ~7
    command = struct.pack("<6I", 0xc, length, 24, 0, 0, 0) + dependency
    command += bytes(length - len(command))
    if not linked:
        # A flat-namespace image can still carry its own install name, which is not
        # a dependency. This was the test9 module's loader failure.
        command = struct.pack("<I", 0xd) + command[4:]
    return struct.pack("<8I", 0xfeedfacf, 0x100000c, 0, filetype, 1, len(command), 0, 0) + command


class CompleteAPKTest(unittest.TestCase):
    def setUp(self):
        self.directory = tempfile.TemporaryDirectory()
        self.addCleanup(self.directory.cleanup)
        self.apk = Path(self.directory.name) / "app.apk"

    def write(self, omit=None, empty=None, wire_version="3"):
        with zipfile.ZipFile(self.apk, "w") as archive:
            if wire_version is not None:
                archive.writestr(checker.WIRE_PREFIX + wire_version, b"")
            for name in checker.REQUIRED_FILES:
                if name != omit:
                    content = guest_library() if name.endswith("/reims-graphics") else b"component"
                    archive.writestr(name, b"" if name == empty else content)

    def test_complete_apk_needs_no_git_metadata(self):
        self.write()
        checker.check_apk(self.apk)

    def test_each_missing_component_is_rejected(self):
        for name in checker.REQUIRED_FILES:
            with self.subTest(name=name):
                self.write(omit=name)
                with self.assertRaisesRegex(ValueError, "missing "):
                    checker.check_apk(self.apk)

    def test_empty_component_is_rejected(self):
        self.write(empty="assets/daemons/idroid-dns")
        with self.assertRaisesRegex(ValueError, "empty "):
            checker.check_apk(self.apk)

    def test_empty_wire_version_marker_is_valid(self):
        self.write(empty="assets/gpu/reims-graphics.bundle/wire-version-3")
        checker.check_apk(self.apk)

    def test_new_wire_protocol_version_is_valid(self):
        self.write(wire_version="22")
        checker.check_apk(self.apk)

    def test_missing_wire_protocol_is_rejected(self):
        self.write(wire_version=None)
        with self.assertRaisesRegex(ValueError, "exactly one GPU wire-version"):
            checker.check_apk(self.apk)

    def test_ambiguous_wire_protocol_is_rejected(self):
        self.write()
        with zipfile.ZipFile(self.apk, "a") as archive:
            archive.writestr(checker.WIRE_PREFIX + "22", b"")
        with self.assertRaisesRegex(ValueError, "exactly one GPU wire-version"):
            checker.check_apk(self.apk)

    def test_duplicate_component_is_rejected(self):
        self.write()
        with warnings.catch_warnings():
            warnings.simplefilter("ignore", UserWarning)
            with zipfile.ZipFile(self.apk, "a") as archive:
                archive.writestr("classes.dex", b"duplicate")
        with self.assertRaisesRegex(ValueError, "duplicate "):
            checker.check_apk(self.apk)

    def test_corrupted_component_is_rejected(self):
        self.write()
        with zipfile.ZipFile(self.apk) as archive:
            member = archive.getinfo("classes.dex")
        # ZIP_STORED payload, after the local header and its filename.
        data = bytearray(self.apk.read_bytes())
        position = member.header_offset + 30 + len(member.filename.encode())
        data[position] ^= 1
        self.apk.write_bytes(data)
        with self.assertRaisesRegex(ValueError, "CRC check failed"):
            checker.check_apk(self.apk)

    def test_invalid_archive_is_rejected(self):
        self.apk.write_bytes(b"not an APK")
        with self.assertRaises(zipfile.BadZipFile):
            checker.check_apk(self.apk)

    def test_ci_version_cannot_escape_output_directory(self):
        self.assertEqual(packager.version_name("ci-abc1234"), "ci-abc1234")
        self.assertEqual(packager.version_name("0.3-2+local"), "0.3-2+local")
        for value in ("", "../outside", "a/b", "a\\b", "has space", "a;command"):
            with self.subTest(value=value):
                with self.assertRaises(argparse.ArgumentTypeError):
                    packager.version_name(value)

    def test_dependency_free_compatibility_module_is_rejected(self):
        self.write()
        with zipfile.ZipFile(self.apk, "a") as archive:
            archive.writestr("assets/daemons/viewport-compat.dylib", guest_library(False, 6))
        with self.assertRaisesRegex(ValueError, "viewport-compat.dylib.*no dynamic library dependencies"):
            checker.check_apk(self.apk)

    def test_linked_compatibility_module_is_accepted(self):
        self.write()
        with zipfile.ZipFile(self.apk, "a") as archive:
            archive.writestr("assets/daemons/viewport-compat.dylib", guest_library(True, 6))
        checker.check_apk(self.apk)

    def test_malformed_dependency_is_rejected(self):
        data = bytearray(guest_library())
        struct.pack_into("<I", data, 40, len(data))
        with self.assertRaisesRegex(ValueError, "name offset"):
            checker.check_guest_library(data, "bundle")

    def test_unterminated_dependency_is_rejected(self):
        data = guest_library().replace(b"\0", b"x")
        original = guest_library()
        data = original[:56] + data[56:]
        with self.assertRaisesRegex(ValueError, "dependency name"):
            checker.check_guest_library(data, "bundle")

    def test_truncated_load_command_is_rejected(self):
        data = guest_library()[:-1]
        with self.assertRaisesRegex(ValueError, "bounds"):
            checker.check_guest_library(data, "bundle")

    def test_universal_bundle_requires_each_slice_to_load(self):
        for valid in (False, True):
            first, second = guest_library(), guest_library(valid)
            # A single bad architecture must not be accepted because another works.
            header = struct.pack(">12I", 0xcafebabe, 2,
                                 0x100000c, 0, 48, len(first), 0,
                                 0x1000007, 3, 48 + len(first), len(second), 0)
            with self.subTest(valid=valid):
                if valid:
                    checker.check_guest_library(header + first + second, "universal bundle")
                else:
                    with self.assertRaisesRegex(ValueError, "slice 1.*no dynamic library dependencies"):
                        checker.check_guest_library(header + first + second, "universal bundle")

    def test_missing_explicit_keystore_does_not_generate_a_new_identity(self):
        missing = Path(self.directory.name) / "missing.keystore"
        command = [sys.executable, str(ROOT / "scripts/build-local-test-apk.py")]
        for flag in ("--components-apk", "--android-jar", "--sysroot", "--builtins", "--aapt2",
                     "--d8-jar", "--fwprep", "--notices"):
            command.extend([flag, str(Path(self.directory.name))])
        result = subprocess.run(command + ["--keystore", str(missing)], capture_output=True, text=True)
        self.assertEqual(result.returncode, 2)
        self.assertIn("existing signing key", result.stderr)
        self.assertFalse(missing.exists())

    def test_account_diagnostics_is_opt_in_and_preserves_boot_options(self):
        for enabled in (False, True):
            with self.subTest(enabled=enabled):
                stage = Path(self.directory.name) / str(enabled)
                stage.mkdir()
                app = packager.stage_sources(stage, account_diagnostics=enabled)
                kernel = (app / "src/dev/idroid/panel/Kernel.java").read_text()
                self.assertEqual(kernel.count('cmd.add("--guest-errors");'), int(enabled))
                self.assertEqual(kernel.count('cmd.add("--panel-port");'), 1)
                self.assertEqual(kernel.count('cmd.add("--panel-socket");'), 1)
                self.assertEqual(kernel.count('cmd.add("--audio-socket");'), 1)
                self.assertNotIn("PanelLink.PORT", kernel)
                self.assertIn("BatteryLink.socketPath(c)", kernel)
                self.assertIn('cmd.add("--root");', kernel)
                settings = (app / "src/dev/idroid/panel/SettingsActivity.java").read_text()
                self.assertNotIn("UpdateCheck.setBeta(this", settings)


if __name__ == "__main__":
    unittest.main()
