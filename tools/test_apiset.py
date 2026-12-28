#!/usr/bin/env python3
from pathlib import Path
import subprocess
root=Path(__file__).resolve().parents[1]
binary=root/'build/apiset-tests'
subprocess.run(['xcrun','clang++','-std=c++20','-g','-O1','-fsanitize=address,undefined',
    f'-I{root}/Sources/Runtime',root/'Sources/Runtime/PEImage.cpp',
    root/'Tests/Runtime/ApiSetTests.cpp','-o',binary],check=True)
subprocess.run([binary,root/'build/WineBaseDLLs/apisetschema.dll'],check=True)
