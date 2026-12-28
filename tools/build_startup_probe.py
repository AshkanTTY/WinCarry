#!/usr/bin/env python3
"""Build original DLL/TLS/process fixtures; Wine supplies the real heap code."""
from pathlib import Path
import shutil
import subprocess
root=Path(__file__).resolve().parents[1]
output=root/'build/WineStartupDiagnostic'
output.mkdir(exist_ok=True)
clang=root/'build/llvm-mingw-20261215-ucrt-macos-universal/bin/clang'
common=[str(clang),'-target','x86_64-windows','-fuse-ld=lld','-O1','-fno-stack-protector','-nostdlib',
        f'-I{root / "Dependencies/Wine/include"}',f'-I{root / "Dependencies/Wine/include/msvcrt"}']
def run(args):subprocess.run([*common,*map(str,args)],check=True)
run(['-shared','-Wl,-entry:DllMain',f'-Wl,-implib:{output / "base.lib"}',root/'tools/windows_tls_base.c','-o',output/'wc_base.dll'])
for name,extra in [('wc_leaf',[]),('wc_fail',['-DWC_FAIL_ATTACH'])]:
    run([*extra,'-shared','-Wl,-entry:DllMain',f'-Wl,-implib:{output / (name+".lib")}',root/'tools/windows_tls_leaf.c',output/'base.lib','-o',output/(name+'.dll')])
for name,library in [('startup','wc_leaf'),('startup-fail','wc_fail')]:
    run(['-Wl,-entry:wincarry_entry','-Wl,-subsystem:console',root/'tools/windows_startup_probe.c',output/(library+'.lib'),root/'build/Wine-PE-x64/dlls/ntdll/x86_64-windows/libntdll.a','-o',output/(name+'.exe')])
run(['-DWC_TEST_SPECIAL_FILES','-Wl,-entry:wincarry_entry','-Wl,-subsystem:console',root/'tools/windows_startup_probe.c',output/'wc_leaf.lib',root/'build/Wine-PE-x64/dlls/ntdll/x86_64-windows/libntdll.a','-o',output/'startup-special.exe'])
shutil.copyfile(root/'build/WineX64Diagnostic/ntdll.dll',output/'ntdll.dll')
run(['-Wl,-entry:wincarry_entry','-Wl,-subsystem:console',root/'tools/windows_startup_stop.c',root/'build/Wine-PE-x64/dlls/ntdll/x86_64-windows/libntdll.a','-o',output/'startup-stop.exe'])
run(['-shared','-Wl,-entry:DllMain',root/'tools/windows_image_probe.c','-o',output/'wc_image.dll'])
run(['-DWC_IMAGE_VALUE=77','-shared','-Wl,-entry:DllMain',root/'tools/windows_image_probe.c','-o',output/'wc_image_second.dll'])
print(output)

definition=output/'unix-gateway.def'
definition.write_text('LIBRARY ntdll.dll\nEXPORTS\n  __wine_unix_call_dispatcher DATA\n')
subprocess.run([clang.parent/'llvm-dlltool','-m','i386:x86-64','-d',definition,'-l',output/'unix-gateway.lib'],check=True)
for name,define in [('startup-unix-stop','WC_STOP_UNIX'),('startup-system-stop','WC_STOP_SYSTEM_CLASS')]:
    run(['-D'+define,output/'unix-gateway.lib','-Wl,-entry:wincarry_entry','-Wl,-subsystem:console',root/'tools/windows_startup_stop.c',root/'build/Wine-PE-x64/dlls/ntdll/x86_64-windows/libntdll.a','-o',output/(name+'.exe')])

run(['-DWC_TEST_BASE_DLLS','-Wl,-entry:wincarry_entry','-Wl,-subsystem:console',root/'tools/windows_startup_probe.c',output/'wc_leaf.lib',root/'build/Wine-PE-x64/dlls/ntdll/x86_64-windows/libntdll.a','-o',output/'startup-quota.exe'])

kernel32=root/'build/Wine-PE-x64/dlls/kernel32/x86_64-windows/libkernel32.a'
if kernel32.exists():
    run(['-Wl,-entry:wincarry_entry','-Wl,-subsystem:console',root/'tools/windows_console_probe.c',kernel32,root/'build/Wine-PE-x64/dlls/ntdll/x86_64-windows/libntdll.a','-o',output/'wine-console.exe'])

    run(['-DWC_CONSOLE_EXIT=0','-Wl,-entry:wincarry_entry','-Wl,-subsystem:console',root/'tools/windows_console_probe.c',kernel32,root/'build/Wine-PE-x64/dlls/ntdll/x86_64-windows/libntdll.a','-o',output/'wine-console-zero.exe'])
    base=root/'build/WineBaseDLLs'
    if all((base/name).exists() for name in ('kernel32.dll','kernelbase.dll','apisetschema.dll')):
        normal=root/'build/WineNormalDiagnostic';normal.mkdir(exist_ok=True)
        for name in ('ntdll.dll','wine-console.exe'):shutil.copyfile(output/name,normal/name)
        for name in ('kernel32.dll','kernelbase.dll','apisetschema.dll'):shutil.copyfile(base/name,normal/name)
