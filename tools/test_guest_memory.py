#!/usr/bin/env python3
from pathlib import Path
import subprocess
root=Path(__file__).resolve().parents[1]
output=root/'build/guest-memory-tests'
subprocess.run(['xcrun','clang++','-std=c++20','-g','-O1','-DWINCARRY_GUEST_MEMORY_TESTS','-fsanitize=address,undefined',
                f'-I{root / "Sources/Runtime"}',root/'Sources/Runtime/GuestMemory.cpp',
                root/'Tests/Runtime/GuestMemoryTests.cpp','-o',output],check=True)
subprocess.run([output],check=True)
