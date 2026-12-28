#!/usr/bin/env python3
"""Stage direct pinned Wine D3D11 libraries and an original rendering workload.

This is an integration probe, not an assertion that the host supplies D3D.
Never copies another launcher's runtime or substitutes a fake D3D DLL.
"""
from pathlib import Path
import argparse,os,re,shutil,subprocess

parser=argparse.ArgumentParser(description=__doc__)
parser.add_argument('--backend',choices=['wine','dxvk'],default='wine')
options=parser.parse_args()

root=Path(__file__).resolve().parents[1]
tools=root/'build/llvm-mingw-20261215-ucrt-macos-universal/bin'
build=root/'build/Wine-PE-x64'
output=root/('build/DXVKDiagnostic' if options.backend=='dxvk' else 'build/WineDirect3DDiagnostic')
output.mkdir(exist_ok=True)
env=os.environ.copy()
env['PATH']=f'/opt/homebrew/opt/bison/bin:{tools}:'+env['PATH']
pending=['d3d11','dxgi','kernel32','apisetschema','imm32']
if options.backend=='wine':pending.append('wined3d')
else:pending.extend(['cryptbase','vulkan-1','winevulkan']) # Forwarded/dynamic dependencies absent from the static import graph.
seen=set()
while pending:
    name=pending.pop(0)
    if name in seen:continue
    if not re.fullmatch(r'[a-z0-9_]+(?:-[a-z0-9_]+)*',name):raise RuntimeError(f'Invalid module {name}')
    if options.backend=='dxvk' and name in ('d3d11','dxgi'):dll=root/'build/DXVKRuntime'/(name+'.dll')
    elif name=='ntdll':dll=root/'build/WineX64Diagnostic/ntdll.dll'
    else:
        target=f'dlls/{name}/x86_64-windows/{name}.dll'
        subprocess.run(['make','-j6',target],cwd=build,env=env,check=True)
        dll=build/target
    shutil.copyfile(dll,output/(name+'.dll'))
    seen.add(name)
    imports=subprocess.check_output([tools/'llvm-readobj','--coff-imports',dll],text=True).split('DelayImport {')[0]
    for dependency in re.findall(r'^\s+Name: ([\w.-]+)\.dll$',imports,re.M):
        if not dependency.startswith(('api-','ext-')):pending.append(dependency.lower())
    if len(seen)>24:raise RuntimeError('D3D closure exceeds current host module budget')
command=[tools/'clang','-target','x86_64-windows','-fuse-ld=lld','-O1','-fno-stack-protector','-nostdlib',
    f'-I{build}/include',
    f'-I{root}/Dependencies/Wine/include',f'-I{root}/Dependencies/Wine/include/msvcrt',
    '-Wl,-entry:wincarry_entry','-Wl,-subsystem:console',root/'tools/windows_direct3d_probe.c',
    build/'dlls/kernel32/x86_64-windows/libkernel32.a',
    build/'dlls/d3d11/x86_64-windows/libd3d11.a',
    build/'dlls/dxgi/x86_64-windows/libdxgi.a']
subprocess.run(['make','-j6','dlls/d3d11/x86_64-windows/libd3d11.a',
                'dlls/dxgi/x86_64-windows/libdxgi.a'],cwd=build,env=env,check=True)
subprocess.run([*command,'-o',output/'wine-direct3d.exe'],check=True)
print(options.backend,'D3D DLL closure:',', '.join(sorted(seen)))
