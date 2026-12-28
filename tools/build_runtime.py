#!/usr/bin/env python3
"""Reproduce direct library checkouts and the native FEX build. No launcher code is fetched."""
import argparse
import json
from pathlib import Path
import subprocess

ROOT = Path(__file__).resolve().parents[1]
LOCK = json.loads((ROOT / "Dependencies.lock.json").read_text())
FEX_SUBMODULES = ["External/vixl", "External/fmt", "External/xxhash", "External/range-v3", "External/unordered_dense"]


def run(*arguments, cwd=ROOT):
    subprocess.run([str(arg) for arg in arguments], cwd=cwd, check=True)


def fetch():
    for name, info in LOCK.items():
        path = ROOT / "Dependencies" / name
        if not path.exists():
            run("git", "clone", "--no-checkout", "--filter=blob:none", info["url"], path)
        remote = subprocess.check_output(["git", "remote", "get-url", "origin"], cwd=path, text=True).strip()
        if remote != info["url"]:
            raise RuntimeError(f"{name}: origin does not match the lock file")
        dirty = subprocess.check_output(["git", "status", "--porcelain", "--untracked-files=no"], cwd=path, text=True)
        if dirty.strip():
            raise RuntimeError(f"{name}: local changes present; refusing to change revisions")
        run("git", "fetch", "--depth", "1", "origin", info["revision"], cwd=path)
        run("git", "checkout", "--detach", info["revision"], cwd=path)
    run("git", "submodule", "update", "--init", "--depth", "1", *FEX_SUBMODULES, cwd=ROOT / "Dependencies/FEX")


def fex(jobs, host=False, wine=False, x64=False, process=False, startup=False,sanitize=False):
    source = ROOT / "Dependencies/FEX"
    revision = subprocess.check_output(["git", "rev-parse", "HEAD"], cwd=source, text=True).strip()
    if revision != LOCK["FEX"]["revision"]:
        raise RuntimeError("FEX revision differs from Dependencies.lock.json")
    build = ROOT / ("build/FEX-Host" if host else "build/FEX-iOS")
    platform = "Darwin" if host else "iOS"
    deployment = "14.0" if host else "18.0"
    sdk = "macosx" if host else "iphoneos"
    run("cmake", "-S", source, "-B", build, "-G", "Ninja",
        f"-DCMAKE_SYSTEM_NAME={platform}", "-DCMAKE_SYSTEM_PROCESSOR=arm64", "-DCMAKE_OSX_ARCHITECTURES=arm64",
        f"-DCMAKE_OSX_SYSROOT={sdk}", f"-DCMAKE_OSX_DEPLOYMENT_TARGET={deployment}", "-DCMAKE_BUILD_TYPE=Release",
        "-DCMAKE_DISABLE_FIND_PACKAGE_fmt=ON", "-DCMAKE_DISABLE_FIND_PACKAGE_range-v3=ON",
        "-DCMAKE_DISABLE_FIND_PACKAGE_unordered_dense=ON", "-DBUILD_TESTING=OFF", "-DBUILD_THUNKS=OFF",
        "-DBUILD_FEXCONFIG=OFF", "-DBUILD_FEX_LINUX_TESTS=OFF", "-DENABLE_CCACHE=OFF",
        "-DENABLE_LTO=OFF", "-DTUNE_CPU=cortex-a78")
    run("cmake", "--build", build, "--parallel", jobs, "--target",
        "FEXCore", "FEXCore_Base", "JemallocLibs", "fmt", "cephes_128bit", "softfloat_3e", "xxhash")
    print("FEX libraries built. This does not build Wine or prove on-device execution.", flush=True)
    if host:
        include = [ROOT / path for path in [
            "Sources/Runtime", "Sources/WineHost", "Sources/Native/include", "Dependencies/FEX/FEXCore/include",
            "Dependencies/FEX/External/FEXHeaderUtils", "Dependencies/FEX/External/fmt/include",
            "Dependencies/FEX/External/unordered_dense/include", "build/FEX-Host/include"]]
        libraries = [build / path for path in [
            "FEXCore/Source/libFEXCore.a", "FEXCore/Source/libFEXCore_Base.a", "FEXCore/Source/libJemallocLibs.a",
            "External/fmt/libfmt.a", "External/cephes/libcephes_128bit.a", "External/SoftFloat-3e/libsoftfloat_3e.a",
            "External/xxhash/cmake_unofficial/libxxhash.a"]]
        binary = build / "wincarry-fex-host-smoke"
        run("xcrun", "--sdk", "macosx", "clang++", "-std=c++20", "-arch", "arm64", "-mmacosx-version-min=14.0",
            "-DWINCARRY_HOST_SMOKE=1", "-DARCHITECTURE_arm64=1", "-fobjc-arc",
            *(["-fsanitize=address,undefined","-fno-omit-frame-pointer","-g"] if sanitize else []),
            *[f"-I{path}" for path in include],
            ROOT / "tools/fex_host_smoke.cpp", ROOT / "Sources/Runtime/FEXProbe.cpp",
            ROOT / "Sources/Runtime/WineHost.cpp", ROOT / "Sources/Runtime/WineX64.cpp",
            ROOT / "Sources/Runtime/PEImage.cpp", ROOT / "Sources/Runtime/GuestMemory.cpp",
            ROOT / "Sources/Runtime/GuestNT.cpp", ROOT / "Sources/Runtime/GuestSynchronization.cpp", ROOT / "Sources/Runtime/GuestFiles.cpp", ROOT / "Sources/Runtime/GuestGraphics.cpp", ROOT / "Sources/Runtime/GuestWindows.cpp", ROOT / "Sources/Runtime/GuestWindowInput.cpp", ROOT / "Sources/Runtime/InputChannel.cpp", ROOT / "Sources/Runtime/MetalRaster.mm", ROOT / "Sources/Runtime/GuestProcess.cpp",
            ROOT / "build/WineServer-macos/libWinCarryWineServer.a", *libraries,"-framework","Metal","-framework","Foundation", "-o", binary)
        if startup:
            storage=ROOT / "build/WineServer-macos/storage"
            run(binary,ROOT / "build/WineStartupDiagnostic","startup.exe",ROOT / "Dependencies/Wine/nls",storage,"0","startup")
        elif process:
            storage = ROOT / "build/WineServer-macos/storage"
            storage.mkdir(exist_ok=True)
            run(binary, ROOT / "build/WineX64Diagnostic/ntdll.dll", ROOT / "build/WineX64Diagnostic/server-probe.exe",
                ROOT / "Dependencies/Wine/nls", storage)
        elif x64:
            run(binary, ROOT / "build/WineX64Diagnostic/ntdll.dll", ROOT / "build/WineX64Diagnostic/loader-probe.exe", "x64")
        elif wine:
            run(binary, ROOT / "build/WineDiagnostic/ntdll.dll", ROOT / "build/WineDiagnostic/loader-probe.exe")
        else:
            run(binary)


if __name__ == "__main__":
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("action", choices=["fetch", "fex", "host-smoke", "host-wine", "host-wine-x64", "host-wine-process", "host-wine-startup"])
    parser.add_argument("--jobs", type=int, default=6)
    parser.add_argument("--sanitize",action="store_true",help="Instrument the original host adapter; dependency libraries remain unchanged")
    args = parser.parse_args()
    if args.jobs < 1:
        parser.error("--jobs must be positive")
    if args.sanitize and not args.action.startswith("host-"):parser.error("--sanitize requires a host action")
    fetch() if args.action == "fetch" else fex(args.jobs, host=args.action.startswith("host-"), wine=args.action == "host-wine", x64=args.action == "host-wine-x64", process=args.action == "host-wine-process",startup=args.action=="host-wine-startup",sanitize=args.sanitize)
