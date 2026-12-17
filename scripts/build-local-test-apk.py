#!/usr/bin/env python3
# SPDX-License-Identifier: GPL-3.0-or-later

"""Package a separate local test app from current sources and matching prebuilt components.

Requires a built arm64 ikernel, Android API 37 jar, NDK sysroot/libraries, Clang/LLD,
aapt2, D8, zipalign and apksigner. --components-apk supplies matching GPU libraries,
audio and guest daemons; --fwprep supplies a freshly built firmware preparer.
The upstream Android sources and branding are staged; they are not renamed in place.
"""
import argparse
import hashlib
import json
import os
from pathlib import Path
import re
import shutil
import subprocess
import sys
import zipfile

ROOT = Path(__file__).resolve().parent.parent
PACKAGE = "dev.orchid.runtime"
VERSION = "0.3-ace6t-test5"
ACCOUNT_ERROR_PROGRAMS = "Preferences,akd,adid,appleaccountd,appleidsetupd,accountsd,amsaccountsd,appstored,itunesstored,securityd"


def version_name(value):
    if not re.fullmatch(r"[A-Za-z0-9][A-Za-z0-9._+-]{0,99}", value):
        raise argparse.ArgumentTypeError("Use a version without path separators or whitespace")
    return value


def run(*args):
    subprocess.run([str(a) for a in args], check=True, cwd=ROOT)


def sha256(path):
    return hashlib.sha256(path.read_bytes()).hexdigest()


def stage_sources(stage, account_diagnostics=False):
    app = stage / "app"
    shutil.copytree(ROOT / "app", app)
    for path in app.rglob("*"):
        if path.suffix in (".java", ".xml", ".c"):
            text = path.read_text().replace("dev.idroid.panel", PACKAGE)
            text = text.replace("dev_idroid_panel", "dev_orchid_runtime")
            path.write_text(text)
    manifest = app / "AndroidManifest.xml"
    label = "Orchid 诊断版" if account_diagnostics else "Orchid 测试版"
    manifest.write_text(manifest.read_text().replace('android:label="iDroid"', 'android:label="' + label + '"'))
    sources = app / "src/dev/idroid/panel"
    main = sources / "MainActivity.java"
    main.write_text(main.read_text().replace("UpdateCheck.onLaunch(this);", "// Local builds have their own signing key and update channel."))
    setup = sources / "SetupActivity.java"
    setup.write_text(setup.read_text().replace("UpdateCheck.onLaunch(this);", "// Local build: updates use this package and signing key."))
    kernel = sources / "Kernel.java"
    text = kernel.read_text()
    anchor = '        cmd.add("--root");'
    if text.count(anchor) != 1:
        raise RuntimeError("Kernel boot options changed: review test-app port isolation")
    if account_diagnostics:
        text = text.replace(anchor, '        cmd.add("--guest-errors");\n        cmd.add("' + ACCOUNT_ERROR_PROGRAMS + '");\n' + anchor)
    kernel.write_text(text)
    settings = sources / "SettingsActivity.java"
    text = settings.read_text().replace('label(head, "iDroid",', 'label(head, "Orchid Runtime",')
    text = text.replace("getString(R.string.settings_version, version()), v -> checkUpdate()", '"本地测试构建 " + version(), null')
    text = text.replace('        row(g, getString(R.string.settings_feedback), getString(R.string.settings_feedback_detail), v -> feedback());\n', "")
    # The upstream beta feed publishes APKs under a different identity and signing key.
    text = re.sub(r'        ui\.switchRow\(g, getString\(R\.string\.settings_beta\).*?'
                  r'        ui\.footer\(g, getString\(R\.string\.settings_beta_note\)\);\n',
                  "", text, flags=re.S)
    settings.write_text(text)
    # Keep explicit upstream attribution and license text; change the app's own visible name.
    for path in (app / "res").glob("values*/strings.xml"):
        text = path.read_text()
        for name in ("welcome_title", "welcome_body", "battery_off", "vendor_hint", "firmware_body",
                     "first_boot_body", "ipa_no_ios", "feedback_template", "about_body", "about_firmware"):
            pattern = r'(<string name="' + name + r'">)(.*?)(</string>)'
            text = re.sub(pattern, lambda m: m[1] + m[2].replace("iDroid", "Orchid Runtime") + m[3], text, flags=re.S)
        chinese = path.parent.name == "values-zh"
        attribution = "基于 iDroid 的本地修复测试构建。" if chinese else "A local test build based on iDroid."
        limitations = ("测试版：包含上游网络、电池和 WebKit 更新，具体设备表现仍需验证。Apple 账号及 iCloud 登录暂不支持。"
                       if chinese else "Test build: includes upstream networking, battery and WebKit updates; device behavior still needs verification. Apple Account and iCloud sign-in are not supported.")
        if account_diagnostics:
            limitations = (("账号问题诊断构建：收集错误码诊断信息，不记录登录输入原文。" if chinese else
                            "Account diagnostic build: collects error-code diagnostics without recording login input. ") + limitations)
        text = text.replace('name="about_body">', 'name="about_body">' + attribution + '\\n\\n')
        text = text.replace('name="welcome_body">', 'name="welcome_body">' + limitations + '\\n\\n')
        trademark = ("iDroid 的名称和图标属于原项目。本测试版使用独立名称和图标，未获原项目背书。"
                     if chinese else "The iDroid name and artwork belong to the upstream project. This build uses its own name and artwork and is not endorsed by that project.")
        text = re.sub(r'(<string name="about_trademark">).*?(</string>)',
                      lambda m: m[1] + trademark + m[2], text, flags=re.S)
        path.write_text(text)
    # A distinct icon and boot picture for this changed build (TRADEMARKS.md).
    foreground = '''<?xml version="1.0" encoding="utf-8"?>
<vector xmlns:android="http://schemas.android.com/apk/res/android" android:width="108dp" android:height="108dp" android:viewportWidth="108" android:viewportHeight="108">
  <path android:fillColor="#81F6C7" android:fillType="evenOdd" android:pathData="M54,19 A35,35 0,1 1,54,89 A35,35 0,1 1,54,19 M54,30 A24,24 0,1 0,54,78 A24,24 0,1 0,54,30"/>
  <path android:fillColor="#F5F5F7" android:pathData="M54,43 L65,54 L54,65 L43,54 Z"/>
</vector>
'''
    (app / "res/drawable/ic_launcher_foreground.xml").write_text(foreground)
    (app / "res/drawable/ic_launcher_monochrome.xml").write_text(foreground.replace("#81F6C7", "#FFFFFF"))
    (sources / "BootAnimation.java").write_text('''// SPDX-License-Identifier: GPL-3.0-or-later
package dev.orchid.runtime;
import android.graphics.Canvas;
import android.graphics.Paint;
final class BootAnimation {
    static final float INTRO = 1.2f, WIDTH = 110, TOP = -55, BOTTOM = 55;
    private final Paint paint = new Paint(Paint.ANTI_ALIAS_FLAG);
    void draw(Canvas canvas, float cx, float cy, float unit, float time) {
        int saved = canvas.save();
        canvas.translate(cx, cy);
        canvas.scale(unit, unit);
        paint.setColor(0xFF81F6C7);
        paint.setAlpha((int)(255 * Math.min(1f, time / INTRO)));
        paint.setStyle(Paint.Style.STROKE);
        paint.setStrokeWidth(10);
        canvas.drawCircle(0, 0, 42, paint);
        paint.setStyle(Paint.Style.FILL);
        paint.setColor(0xFFF5F5F7);
        canvas.rotate(45);
        canvas.drawRect(-10, -10, 10, 10, paint);
        canvas.restoreToCount(saved);
    }
}
''')
    (stage / "kernel").mkdir()
    for header in (ROOT / "kernel").glob("*.h"):
        name = header.name
        text = header.read_text().replace('"idroid-display"', '"orchid-runtime-display"')
        (stage / "kernel" / name).write_text(text)
    (stage / "tools").mkdir()
    shutil.copyfile(ROOT / "tools/display-relay.c", stage / "tools/display-relay.c")
    return app


def native_display(args, stage):
    libs = stage / "lib/arm64-v8a"
    libs.mkdir(parents=True)
    sysroot = args.sysroot.resolve()
    stubs = sysroot / "usr/lib/aarch64-linux-android/29"
    flags = ["--target=aarch64-linux-android29", "--sysroot=" + str(sysroot), "--ld-path=" + args.linker,
             "-O2", "-Wall", "-Wextra", "-Werror", "-nostdlib", "-Wl,-z,noexecstack",
             "-Wl,-z,max-page-size=16384", "-Wl,--build-id=sha1"]
    run(args.cc, *flags, "-shared", "-fPIC", stubs / "crtbegin_so.o", stage / "app/jni/display.c",
        "-L" + str(stubs), "-landroid", "-lnativewindow", "-llog", "-ldl", "-lc", "-lm",
        args.builtins, stubs / "crtend_so.o", "-o", libs / "libidroidpanel.so")
    run(args.cc, *flags, "-fPIE", "-pie", stubs / "crtbegin_dynamic.o", stage / "tools/display-relay.c",
        "-L" + str(stubs), "-lc", "-ldl", "-lm", args.builtins, stubs / "crtend_android.o",
        "-o", libs / "libidroidrelay.so")
    shutil.copyfile(args.kernel, libs / "libikernel.so")
    return libs


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("--components-apk", type=Path, required=True)
    parser.add_argument("--android-jar", type=Path, required=True)
    parser.add_argument("--sysroot", type=Path, required=True)
    parser.add_argument("--builtins", type=Path, required=True)
    parser.add_argument("--aapt2", required=True, help="Executable or wrapper for current Android aapt2")
    parser.add_argument("--d8-jar", type=Path, required=True)
    parser.add_argument("--cc", default="clang-19")
    parser.add_argument("--linker", default="/usr/bin/ld.lld-19")
    parser.add_argument("--kernel", type=Path, default=ROOT / "build/android/ikernel")
    parser.add_argument("--fwprep", type=Path, required=True, help="Fresh preparer with local IPSW descriptor support")
    parser.add_argument("--notices", type=Path, required=True, help="Go and module license notices for the fresh preparer")
    parser.add_argument("--dns", type=Path, help="Current iOS idroid-dns binary, if not in the component APK")
    parser.add_argument("--version-name", type=version_name, default=VERSION)
    parser.add_argument("--version-code", type=int, default=7)
    parser.add_argument("--keystore", type=Path,
                        help="Existing signing key; defaults to the persistent local Orchid test key")
    parser.add_argument("--account-diagnostics", action="store_true",
                        help="Enable scoped, redacted guest error-code collection at boot")
    args = parser.parse_args()
    if args.version_code < 1:
        parser.error("--version-code must be positive")
    if args.keystore is None:
        args.keystore = ROOT / "build/orchid-debug.keystore"
    elif not args.keystore.is_file():
        parser.error("--keystore must name an existing signing key")
    os.chdir(ROOT)
    for name in ("components_apk", "android_jar", "sysroot", "builtins", "d8_jar", "kernel", "fwprep", "notices", "keystore"):
        setattr(args, name, getattr(args, name).resolve())
    if args.dns:
        args.dns = args.dns.resolve()
    with zipfile.ZipFile(args.components_apk) as source:
        if args.dns:
            dns = args.dns.read_bytes()
        elif "assets/daemons/idroid-dns" in source.namelist():
            dns = source.read("assets/daemons/idroid-dns")
        else:
            parser.error("DNS component missing: use scripts/build-dns.sh and --dns build/guest-dns/idroid-dns, or supply a matching component APK")
    stage = ROOT / "build/local-test-apk"
    if stage.exists():
        shutil.rmtree(stage)
    stage.mkdir(parents=True)
    app = stage_sources(stage, args.account_diagnostics)
    libs = native_display(args, stage)
    for name in ("gen", "classes", "hidden-classes", "dex"):
        (stage / name).mkdir()
    run(args.aapt2, "compile", "--dir", app / "res", "-o", stage / "res.zip")
    run(args.aapt2, "link", "--debug-mode", "-o", stage / "base.apk", "-I", args.android_jar,
        "--manifest", app / "AndroidManifest.xml", "--java", stage / "gen", "--version-code", args.version_code,
        "--version-name", args.version_name, stage / "res.zip")
    # Hidden API stubs are for compilation only; runtime jars go into the DEX.
    run("javac", "--release", "8", "-Xlint:-options", "-cp", args.android_jar,
        "-d", stage / "hidden-classes", *sorted((app / "hidden-api").rglob("*.java")))
    runtime_jars = sorted((app / "libs/runtime").glob("*.jar"))
    classpath = os.pathsep.join(map(str, [args.android_jar, stage / "hidden-classes", *runtime_jars]))
    run("javac", "--release", "8", "-Xlint:-options", "-cp", classpath, "-d", stage / "classes",
        *sorted((app / "src").rglob("*.java")), *sorted((stage / "gen").rglob("*.java")))
    dex_args = stage / "dex-args.txt"
    dex_args.write_text("\n".join(map(str, [*sorted((stage / "classes").rglob("*.class")), *runtime_jars])) + "\n")
    run("java", "-cp", args.d8_jar, "com.android.tools.r8.D8", "--lib", args.android_jar,
        "--min-api", "26", "--output", stage / "dex", "@" + str(dex_args))
    retained = ["lib/arm64-v8a/" + name for name in
                ("libgpuhost.so", "libreims_vgpu.so", "libreims_vgpu_compile.so")]
    with zipfile.ZipFile(args.components_apk) as source, zipfile.ZipFile(stage / "base.apk", "a", zipfile.ZIP_DEFLATED) as out:
        for name in retained:
            out.writestr(name, source.read(name))
        for name in source.namelist():
            if name.endswith("/"):
                continue
            if name.startswith("assets/") and name not in (
                    "assets/LICENSE", "assets/NOTICES.txt", "assets/LOCAL-BUILD.txt", "assets/daemons/idroid-dns"):
                # Keep every device's Metal/audio bundles, camera provider, daemons and share helper.
                out.writestr(name, source.read(name))
            elif name.startswith("lib/arm64-v8a/") and name not in retained and name.rsplit("/", 1)[-1] not in (
                    "libikernel.so", "libfwprep.so", "libidroidpanel.so", "libidroidrelay.so"):
                out.writestr(name, source.read(name))
        out.writestr("assets/daemons/idroid-dns", dns)
        for path in sorted(libs.iterdir()):
            out.write(path, "lib/arm64-v8a/" + path.name)
        out.write(args.fwprep, "lib/arm64-v8a/libfwprep.so")
        for path in sorted((stage / "dex").glob("*.dex")):
            out.write(path, path.name)
        out.write(ROOT / "LICENSE", "assets/LICENSE")
        notices = source.read("assets/NOTICES.txt") if "assets/NOTICES.txt" in source.namelist() else b""
        out.writestr("assets/NOTICES.txt", notices + b"\n\n" + args.notices.read_bytes())
        out.writestr("assets/LOCAL-BUILD.txt", "Orchid Runtime: local test build based on iDroid.\n"
                     "Modified source: https://github.com/caoyanyi/iDroid\n"
                     "Upstream: https://github.com/tiann/iDroid\n"
                     "GPL-3.0-or-later; this workspace contains the modified source and packaging script.\n"
                     "GPU host/library, audio driver and guest installer are retained from the supplied component APK.\n"
                     "The firmware preparer is rebuilt from the current workspace with local IPSW support.\n"
                     "Upstream network, battery and WebKit updates require matching components and device validation.\n")
    # Check components and guest library load declarations before signing a release file.
    run(sys.executable, ROOT / "scripts/check-apk.py", stage / "base.apk")
    keystore = args.keystore
    if not keystore.exists():
        keystore.parent.mkdir(parents=True, exist_ok=True)
        run("keytool", "-genkeypair", "-keystore", keystore, "-storepass", "android", "-keypass", "android",
            "-alias", "orchid", "-keyalg", "RSA", "-keysize", "2048", "-validity", "10000",
            "-dname", "CN=Orchid Runtime local tests")
    releases = ROOT / "build/releases"
    releases.mkdir(exist_ok=True)
    apk = releases / ("orchid-runtime-" + args.version_name + ".apk")
    run("zipalign", "-f", "4", stage / "base.apk", stage / "aligned.apk")
    # apksigner selects the sole key entry, so CI's debug alias and the local Orchid alias work.
    run("apksigner", "sign", "--ks", keystore, "--ks-pass", "pass:android",
        "--key-pass", "pass:android", "--out", apk, stage / "aligned.apk")
    run("apksigner", "verify", "--verbose", "--print-certs", apk)
    run("zipalign", "-c", "4", apk)
    info = {"package": PACKAGE, "version": args.version_name, "version_code": args.version_code,
            "apk_sha256": sha256(apk),
            "kernel_sha256": sha256(args.kernel), "components_apk_sha256": sha256(args.components_apk),
            "fwprep_sha256": sha256(args.fwprep),
            "apk_bytes": apk.stat().st_size, "source_commit": subprocess.check_output(["git", "rev-parse", "HEAD"], text=True).strip(),
            "workspace_modified": bool(subprocess.check_output(
                ["git", "status", "--porcelain", "--untracked-files=normal"], text=True).strip()),
            "retained_release_libraries": retained,
            "firmware_included": False, "known_limitations": ["Device validation pending", "GPU fixes depend on the supplied prebuilt components", "Apple Account/iCloud sign-in unsupported"]}
    info["account_diagnostics"] = args.account_diagnostics
    apk.with_suffix(".build-info.json").write_text(json.dumps(info, ensure_ascii=False, indent=2) + "\n")
    apk.with_suffix(".apk.sha256").write_text(info["apk_sha256"] + "  " + apk.name + "\n")
    print("APK:", apk, "bytes:", apk.stat().st_size, flush=True)


if __name__ == "__main__":
    main()
