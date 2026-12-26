#!/usr/bin/env python3
"""Exercise the real PE loader under memory/undefined-behavior sanitizers."""
from pathlib import Path
import subprocess

root = Path(__file__).resolve().parents[1]
output = root / "build/pe-loader-tests"
output.parent.mkdir(exist_ok=True)
subprocess.run(["xcrun", "clang++", "-std=c++20", "-g", "-O1", "-fsanitize=address,undefined",
                f"-I{root / 'Sources/Runtime'}", root / "Sources/Runtime/PEImage.cpp",
                root / "Tests/Runtime/PEImageTests.cpp", "-o", output], check=True)
subprocess.run([output], check=True)
