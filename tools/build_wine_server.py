#!/usr/bin/env python3
"""Compile the real Wine server as an embedded library with original host glue."""
import argparse
import concurrent.futures
import os
from pathlib import Path
import re
import subprocess
from prepare_wine_ios import prepare

ROOT = Path(__file__).resolve().parents[1]


def build(platform, jobs, sanitize=False):
    source = prepare(ROOT / "Dependencies/Wine", ROOT / "build/Wine-iOS-Source")
    output = ROOT / (f"build/WineServer-{platform}" + ("-asan" if sanitize else ""))
    output.mkdir(exist_ok=True)
    config = ROOT / ("build/Wine-iOS/include" if platform == "ios" else "build/Wine-Tools/include")
    if not (config / "config.h").exists():
        raise RuntimeError("Configure Wine tools and the iOS Unix build first")
    sdk = "iphoneos" if platform == "ios" else "macosx"
    sysroot = subprocess.check_output(["xcrun", "--sdk", sdk, "--show-sdk-path"], text=True).strip()
    target = "arm64-apple-ios18.0" if platform == "ios" else "arm64-apple-macos14.0"
    flags = ["xcrun", "--sdk", sdk, "clang", "-target", target, "-isysroot", sysroot,
             "-O1", "-g", "-fPIC", "-fvisibility=hidden", "-fno-strict-aliasing", "-ffixed-x18",
             "-D__WINESRC__", "-DWINE_UNIX_LIB", "-DWINCARRY_EMBEDDED_SERVER",
             '-DBINDIR="/unused"', '-DDATADIR="/unused"',
             f"-I{config}", f"-I{source / 'include'}", f"-I{source / 'server'}",
             f"-I{ROOT / 'Sources/WineHost'}"]
    if platform == "macos":
        flags.append("-DWINCARRY_SERVER_TESTS")
    instrumentation = ["-fsanitize=address,undefined", "-fno-omit-frame-pointer"] if sanitize else []
    flags += instrumentation
    names = re.findall(r"^\s*([a-z0-9_]+\.c)\s*\\?\s*$", (source / "server/Makefile.in").read_text(), re.M)
    files = [source / "server" / name for name in names if name != "main.c"]
    files += [ROOT / "Sources/WineHost/EmbeddedProcess.c", ROOT / "Sources/WineHost/EmbeddedServer.c"]
    objects = [output / (path.stem + ".o") for path in files]

    def compile_one(pair):
        file, obj = pair
        subprocess.run([*flags, "-c", file, "-o", obj], check=True)

    with concurrent.futures.ThreadPoolExecutor(max_workers=jobs) as pool:
        list(pool.map(compile_one, zip(files, objects)))
    library = output / "libWinCarryWineServer.a"
    subprocess.run(["xcrun", "libtool", "-static", "-o", library, *objects], check=True)
    print(library, flush=True)
    if platform == "macos":
        runner = output / "wineserver-host-probe"
        subprocess.run(["xcrun", "clang", "-g", *instrumentation, "-DWINCARRY_SERVER_TESTS", f"-I{ROOT / 'Sources/WineHost'}",
                        ROOT / "tools/wineserver_host_probe.c", library, "-o", runner], check=True)
        storage = output / "storage"
        storage.mkdir(exist_ok=True)
        subprocess.run([runner, ROOT / "Dependencies/Wine/nls", storage], check=True)
    else:
        import shutil
        assets = ROOT / "build/WineServerAssets"
        assets.mkdir(exist_ok=True)
        for name in ("l_intl.nls","locale.nls","c_1252.nls","c_437.nls","c_20127.nls","sortdefault.nls","normnfc.nls","normnfd.nls","normnfkc.nls","normnfkd.nls","normidna.nls"):
            shutil.copyfile(ROOT / "Dependencies/Wine/nls" / name, assets / name)


if __name__ == "__main__":
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("platform", choices=["macos", "ios"])
    parser.add_argument("--jobs", type=int, default=6)
    parser.add_argument("--sanitize", action="store_true")
    options = parser.parse_args()
    if options.jobs < 1:
        parser.error("jobs must be positive")
    if options.sanitize and options.platform != "macos":
        parser.error("sanitizer execution is a macOS host test")
    build(options.platform, options.jobs, options.sanitize)
