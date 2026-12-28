#!/usr/bin/env python3
"""Direct pinned Wine GUI DLL closure and an original Win32 window test."""
from pathlib import Path
import os,re,shutil,subprocess
root=Path(__file__).resolve().parents[1]
toolchain=root/'build/llvm-mingw-20261215-ucrt-macos-universal/bin'
build=root/'build/Wine-PE-x64'
output=root/'build/WineWindowDiagnostic';output.mkdir(exist_ok=True)
env=os.environ.copy();env['PATH']=f'/opt/homebrew/opt/bison/bin:{toolchain}:'+env['PATH']
pending=['kernel32','kernelbase','user32','gdi32','win32u','imm32','apisetschema']
seen=set()
while pending:
    name=pending.pop(0)
    if name in seen:continue
    if not re.fullmatch(r'[a-z0-9_]+',name):raise RuntimeError(f'Unsupported Wine module: {name}')
    if name=='ntdll':dll=root/'build/WineX64Diagnostic/ntdll.dll'
    else:
        target=f'dlls/{name}/x86_64-windows/{name}.dll'
        subprocess.run(['make','-j6',target],cwd=build,env=env,check=True)
        dll=build/target
    shutil.copyfile(dll,output/(name+'.dll'));seen.add(name)
    imports=subprocess.check_output([toolchain/'llvm-readobj','--coff-imports',dll],text=True)
    # Delayed imports are demand-loaded, not part of startup; imm32 is seeded above.
    imports=imports.split('DelayImport {')[0]
    for dependency in re.findall(r'^\s+Name: ([\w.-]+)\.dll$',imports,re.M):
        if not dependency.startswith(('api-','ext-')):pending.append(dependency.lower())
    if len(seen)>24:raise RuntimeError('GUI DLL closure exceeds current diagnostic module limit')
command=[toolchain/'clang','-target','x86_64-windows','-fuse-ld=lld','-O1','-fno-stack-protector','-nostdlib',
    f'-I{root}/Dependencies/Wine/include',f'-I{root}/Dependencies/Wine/include/msvcrt',
    '-Wl,-entry:wincarry_entry','-Wl,-subsystem:windows',root/'tools/windows_window_probe.c',
    build/'dlls/kernel32/x86_64-windows/libkernel32.a',build/'dlls/user32/x86_64-windows/libuser32.a',
    build/'dlls/win32u/x86_64-windows/libwin32u.a']
for name,define in [('wine-window',None),('window-hidden','WC_WINDOW_HIDDEN'),('window-wrong-exit','WC_WINDOW_WRONG_EXIT'),
                    ('window-bad-pointer','WC_WINDOW_BAD_POINTER'),('window-empty-queue','WC_WINDOW_EMPTY_QUEUE'),
                    ('window-queue-limit','WC_WINDOW_QUEUE_LIMIT')]:
    subprocess.run([*command,*(['-D'+define] if define else []),'-o',output/(name+'.exe')],check=True)
interactive=[root/'tools/windows_interactive_probe.c' if part==root/'tools/windows_window_probe.c' else part for part in command]
for name,define in [('wine-interactive',None),('interactive-keys','WC_EXPECT_KEYS'),('interactive-wrong-exit','WC_INTERACTIVE_WRONG_EXIT')]:
    subprocess.run([*interactive,*(['-D'+define] if define else []),'-o',output/(name+'.exe')],check=True)
print('Original GUI fixture and direct Wine DLL closure:',', '.join(sorted(seen)))
