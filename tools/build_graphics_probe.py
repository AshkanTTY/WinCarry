#!/usr/bin/env python3
"""Stage original graphics fixtures with directly compiled Wine PE libraries."""
from pathlib import Path
import shutil
import subprocess
root=Path(__file__).resolve().parents[1]
out=root/'build/WineGraphicsDiagnostic';out.mkdir(exist_ok=True)
compiler=root/'build/llvm-mingw-20261215-ucrt-macos-universal/bin/clang'
for name in ('kernel32.dll','kernelbase.dll','apisetschema.dll'):
    shutil.copyfile(root/'build/WineBaseDLLs'/name,out/name)
shutil.copyfile(root/'build/WineX64Diagnostic/ntdll.dll',out/'ntdll.dll')
shutil.copyfile(root/'build/WineGraphicsDLLs/win32u.dll',out/'win32u.dll')
for name,define in [('wine-graphics',None),('graphics-no-flush','WC_GRAPHICS_NO_FLUSH'),
                    ('graphics-wrong-exit','WC_GRAPHICS_WRONG_EXIT'),('graphics-unknown','WC_GRAPHICS_UNKNOWN')]:
    command=[compiler,'-target','x86_64-windows','-fuse-ld=lld','-O1','-fno-stack-protector','-nostdlib',
             f'-I{root}/Dependencies/Wine/include',f'-I{root}/Dependencies/Wine/include/msvcrt',
             '-Wl,-entry:wincarry_entry','-Wl,-subsystem:console']
    if define:command.append('-D'+define)
    command += [root/'tools/windows_graphics_probe.c',
                root/'build/Wine-PE-x64/dlls/kernel32/x86_64-windows/libkernel32.a',
                root/'build/Wine-PE-x64/dlls/win32u/x86_64-windows/libwin32u.a','-o',out/(name+'.exe')]
    subprocess.run(list(map(str,command)),check=True)
print(out)
