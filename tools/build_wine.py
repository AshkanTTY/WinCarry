#!/usr/bin/env python3
"""Build the pinned Wine library directly, without another launcher's build code."""
import argparse
import hashlib
import json
import os
import shutil
from pathlib import Path
import subprocess
from prepare_wine_ios import prepare

ROOT = Path(__file__).resolve().parents[1]
SOURCE = ROOT / "Dependencies/Wine"
BUILD = ROOT / "build"
TOOLCHAIN = BUILD / "llvm-mingw-20261215-ucrt-macos-universal"
COMMON = ["--disable-tests", "--without-x", "--without-freetype", "--without-fontconfig",
          "--without-gnutls", "--without-gstreamer", "--without-vulkan", "--without-opengl",
          "--without-sdl", "--without-cups", "--without-pcap", "--without-usb",
          "--without-unwind", "--disable-winemac.drv", "--disable-winecoreaudio.drv"]


def run(arguments, directory, env):
    print("Running:", " ".join(map(str, arguments)), flush=True)
    subprocess.run(list(map(str, arguments)), cwd=directory, env=env, check=True)


def build(action, jobs):
    lock = json.loads((ROOT / "Dependencies.lock.json").read_text())
    revision = subprocess.check_output(["git", "rev-parse", "HEAD"], cwd=SOURCE, text=True).strip()
    if revision != lock["Wine"]["revision"]:
        raise RuntimeError("Wine revision differs from Dependencies.lock.json")
    if not (TOOLCHAIN / "bin/clang").exists():
        raise RuntimeError("Unpack official llvm-mingw-20261215-ucrt-macos-universal.tar.xz in build/ first")
    env = os.environ.copy()
    env["PATH"] = f"/opt/homebrew/opt/bison/bin:{TOOLCHAIN / 'bin'}:{env['PATH']}"
    tools = BUILD / "Wine-Tools"
    tools.mkdir(parents=True, exist_ok=True)
    if not (tools / "Makefile").exists():
        run([SOURCE / "configure", "--enable-archs=none", *COMMON, "CC=/usr/bin/clang"], tools, env)
    run(["make", f"-j{jobs}", "__tooldeps__", "nls/all"], tools, env)
    if action == "tools":
        return
    output = BUILD / {"pe": "Wine-PE", "probe": "Wine-PE-ARM64", "x64": "Wine-PE-x64", "ios": "Wine-iOS"}[action]
    output.mkdir(parents=True, exist_ok=True)
    library_source = prepare(SOURCE, BUILD / "Wine-iOS-Source") if action == "ios" else SOURCE
    native_address = output / "native-address.obj"
    native_source = ROOT / "Sources/WineHost/NativeAddress.c"
    if action in ("pe", "probe", "x64"):
        if not native_address.exists() or native_source.stat().st_mtime_ns > native_address.stat().st_mtime_ns:
            run([TOOLCHAIN / "bin/clang", "-target", "x86_64-windows" if action == "x64" else "aarch64-windows", "-O2", "-c",
                 native_source, "-o", native_address], ROOT, env)
        dll_output = output / ("dlls/ntdll/x86_64-windows/ntdll.dll" if action == "x64" else "dlls/ntdll/aarch64-windows/ntdll.dll")
        # This host object enters through linker flags, outside makedep's source
        # graph. Force the generated DLL to relink if the adapter changed.
        if dll_output.exists() and native_address.stat().st_mtime_ns > dll_output.stat().st_mtime_ns:
            dll_output.unlink()
    configuration = output / ".wincarry-config"
    fingerprint = hashlib.sha256(Path(__file__).read_bytes()).hexdigest() + str(library_source) + revision
    if not (output / "Makefile").exists() or not configuration.exists() or configuration.read_text() != fingerprint:
        if action in ("pe", "probe", "x64"):
            architectures = "aarch64,arm64ec" if action == "pe" else ("x86_64" if action == "x64" else "aarch64")
            arguments = ["--host=aarch64-w64-mingw32", f"--enable-archs={architectures}",
                         "CC=aarch64-w64-mingw32-clang", f"--with-mingw={TOOLCHAIN / 'bin/clang'}",
                         f"aarch64_LDFLAGS={native_address}" if action != "x64" else f"x86_64_LDFLAGS={native_address}"]
            if action == "pe":
                arguments.append(f"arm64ec_LDFLAGS={native_address}")
        else:
            sdk = subprocess.check_output(["xcrun", "--sdk", "iphoneos", "--show-sdk-path"], text=True).strip()
            arguments = ["--host=aarch64-apple-darwin", "--build=aarch64-apple-darwin25",
                         "--enable-archs=aarch64,arm64ec,i386", f"--with-mingw={TOOLCHAIN / 'bin/clang'}",
                         f"CC=/usr/bin/clang -target arm64-apple-ios18.0 -isysroot {sdk}",
                         f"CFLAGS=-O2 -DWINE_IOS -ffixed-x18"]
        run([library_source / "configure", *arguments, f"--with-wine-tools={tools}", *COMMON], output, env)
        configuration.write_text(fingerprint)
    # ARM64 + ARM64EC are combined into the ARM64X DLL by Wine's linker.
    targets = ["dlls/ntdll/x86_64-windows/ntdll.dll", "dlls/ntdll/x86_64-windows/libntdll.a"] if action == "x64" else (["dlls/ntdll/aarch64-windows/ntdll.dll"] if action == "pe" else (
        ["dlls/ntdll/aarch64-windows/ntdll.dll", "dlls/ntdll/aarch64-windows/libntdll.a"] if action == "probe" else ["dlls/ntdll/ntdll.so"])
    )
    run(["make", f"-j{jobs}", *targets], output, env)
    if action in ("probe", "x64"):
        diagnostic = BUILD / ("WineX64Diagnostic" if action == "x64" else "WineDiagnostic")
        diagnostic.mkdir(exist_ok=True)
        architecture = "x86_64" if action == "x64" else "aarch64"
        run([TOOLCHAIN / "bin/clang", "-target", f"{architecture}-windows", "-fuse-ld=lld", "-O2",
             "-fno-stack-protector", "-nostdlib", "-Wl,-entry:wincarry_entry", "-Wl,-subsystem:console",
             ROOT / "tools/windows_loader_probe.c", output / f"dlls/ntdll/{architecture}-windows/libntdll.a",
             "-o", diagnostic / "loader-probe.exe"], ROOT, env)
        shutil.copyfile(output / f"dlls/ntdll/{architecture}-windows/ntdll.dll", diagnostic / "ntdll.dll")
        if action == "x64":
            run([TOOLCHAIN / "bin/clang", "-target", "x86_64-windows", "-fuse-ld=lld", "-O2",
                 "-fno-stack-protector", "-nostdlib", "-Wl,-entry:wincarry_entry", "-Wl,-subsystem:console",
                 ROOT / "tools/windows_server_probe.c", output / "dlls/ntdll/x86_64-windows/libntdll.a",
                 "-o", diagnostic / "server-probe.exe"], ROOT, env)


def build_base(jobs):
    build("x64",jobs)
    env=os.environ.copy()
    env["PATH"]=f"/opt/homebrew/opt/bison/bin:{TOOLCHAIN / 'bin'}:{env['PATH']}"
    output=BUILD/"Wine-PE-x64"
    names=("kernel32","kernelbase","apisetschema")
    run(["make",f"-j{jobs}",*[f"dlls/{name}/x86_64-windows/{name}.dll" for name in names],"dlls/kernel32/x86_64-windows/libkernel32.a"],output,env)
    stage=BUILD/"WineBaseDLLs";stage.mkdir(exist_ok=True)
    for name in names:
        shutil.copyfile(output/f"dlls/{name}/x86_64-windows/{name}.dll",stage/(name+".dll"))
    print("Base Wine DLLs compiled; Windows startup remains unverified:",stage,flush=True)


def build_graphics(jobs):
    build_base(jobs)
    env=os.environ.copy()
    env["PATH"]=f"/opt/homebrew/opt/bison/bin:{TOOLCHAIN / 'bin'}:{env['PATH']}"
    output=BUILD/"Wine-PE-x64"
    run(["make",f"-j{jobs}","dlls/win32u/x86_64-windows/win32u.dll",
         "dlls/win32u/x86_64-windows/libwin32u.a"],output,env)
    stage=BUILD/"WineGraphicsDLLs";stage.mkdir(exist_ok=True)
    shutil.copyfile(output/"dlls/win32u/x86_64-windows/win32u.dll",stage/"win32u.dll")
    print("Wine graphics DLL compiled; GUI and Steam remain unverified:",stage,flush=True)


if __name__ == "__main__":
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("action", choices=["tools", "pe", "probe", "x64", "ios", "base", "graphics"])
    parser.add_argument("--jobs", type=int, default=6)
    args = parser.parse_args()
    if args.jobs < 1:
        parser.error("--jobs must be positive")
    if args.action=="graphics": build_graphics(args.jobs)
    elif args.action=="base": build_base(args.jobs)
    else: build(args.action,args.jobs)
