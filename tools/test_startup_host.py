#!/usr/bin/env python3
"""Run bounded startup/rollback/unsupported-service regressions on the Mac."""
from pathlib import Path
import subprocess
import os
import shutil
import tempfile
root=Path(__file__).resolve().parents[1]
subprocess.run(['python3',root/'tools/build_startup_probe.py'],cwd=root,check=True,timeout=120)
subprocess.run(['python3',root/'tools/build_runtime.py','host-wine-startup'],cwd=root,check=True,timeout=120)
base=[str(root/'build/FEX-Host/wincarry-fex-host-smoke'),str(root/'build/WineStartupDiagnostic')]
for exe,mode,label,expected in [('startup.exe',0,'startup-final',0),('startup-fail.exe',2,'startup-rollback',0),
                                ('startup-stop.exe',0,'startup-protected-stop',5),('startup-unix-stop.exe',0,'startup-unix-stop',5),
                                ('startup-system-stop.exe',0,'startup-system-stop',5),('startup.exe',1,'wine-loader-full',5)]:
    path=root/'build'/f'{label}.log'
    with path.open('w') as out:
        result=subprocess.run(base+[exe,str(root/'Dependencies/Wine/nls'),str(root/'build/WineServer-macos/storage'),str(mode),'startup'],stdout=out,stderr=subprocess.STDOUT,timeout=20)
    output=path.read_text()
    print(label,result.returncode,output.splitlines()[-1],flush=True)
    if result.returncode!=expected:raise RuntimeError(f'{label} failed: see {path}')
    if expected:
        service={'startup-protected-stop':'NtDeleteKey','startup-unix-stop':'WineUnixCall(code=61166)',
                 'startup-system-stop':'NtQuerySystemInformation(class=4294967295)','wine-loader-full':'process exit'}[label]
        if label!='wine-loader-full' and f'unsupported service: {service}' not in output:raise RuntimeError(f'{label} did not stop at the recorded unsupported service {service}')
        if label=='wine-loader-full' and 'could not load kernel32.dll, status c0000135' not in output:
            raise RuntimeError('full loader stopped for a reason other than the recorded missing kernel32')

# Stage base DLLs only in a private host fixture; no phone/user prefix is modified.
if (root/'build/WineBaseDLLs/kernel32.dll').exists():
    with tempfile.TemporaryDirectory(prefix='wincarry-base-loader-') as temporary:
        directory=Path(temporary)/'runtime';shutil.copytree(root/'build/WineStartupDiagnostic',directory)
        for dll in (root/'build/WineBaseDLLs').glob('*.dll'):shutil.copyfile(dll,directory/dll.name)
        path=root/'build/wine-loader-base.log'
        with path.open('w') as out:
            result=subprocess.run([base[0],str(directory),'wine-console.exe',str(root/'Dependencies/Wine/nls'),
                str(root/'build/WineServer-macos/storage'),'1','startup'],stdout=out,stderr=subprocess.STDOUT,timeout=20)
        output=path.read_text()
        if result.returncode!=0 or 'Win32 console exited 42' not in output:
            raise RuntimeError(f'base loader boundary changed: see {path}')
        print('wine-loader-base',result.returncode,output.splitlines()[-1],flush=True)
        for exe,mode,label,reason in [('wine-console.exe',3,'wine-console-early-halt','did not reach verified process exit'),
            ('wine-console.exe',4,'wine-console-bad-context','NtContinue unsupported initial context flags'),
            ('wine-console.exe',5,'wine-console-bad-rip','NtContinue initial context mismatch'),
            ('wine-console-zero.exe',1,'wine-console-zero-exit','Wine process exited with code 0')]:
            path=root/'build'/f'{label}.log'
            with path.open('w') as out:
                result=subprocess.run([base[0],str(directory),exe,str(root/'Dependencies/Wine/nls'),
                    str(root/'build/WineServer-macos/storage'),str(mode),'startup'],stdout=out,stderr=subprocess.STDOUT,timeout=20)
            output=path.read_text()
            if result.returncode!=5 or reason not in output:raise RuntimeError(f'{label} false acceptance or wrong failure: see {path}')
            print(label,result.returncode,output.splitlines()[-1],flush=True)
        path=root/'build/startup-section-quota.log'
        with path.open('w') as out:
            result=subprocess.run([base[0],str(directory),'startup-quota.exe',str(root/'Dependencies/Wine/nls'),
                str(root/'build/WineServer-macos/storage'),'0','startup'],stdout=out,stderr=subprocess.STDOUT,timeout=20)
        if result.returncode:raise RuntimeError(f'section quota reuse failed: see {path}')
        print('startup-section-quota',result.returncode,path.read_text().splitlines()[-1],flush=True)

# Never place special files in the bundle or touch user files.
with tempfile.TemporaryDirectory(prefix='wincarry-startup-') as temporary:
    directory=Path(temporary)/'runtime'
    shutil.copytree(root/'build/WineStartupDiagnostic',directory)
    outside=Path(temporary)/'outside.txt';outside.write_text('private fixture')
    os.mkfifo(directory/'fixture-pipe')
    (directory/'fixture-link').symlink_to(outside)
    path=root/'build/startup-special-files.log'
    with path.open('w') as out:
        result=subprocess.run([base[0],str(directory),'startup-special.exe',str(root/'Dependencies/Wine/nls'),
            str(root/'build/WineServer-macos/storage'),'0','startup'],stdout=out,stderr=subprocess.STDOUT,timeout=20)
    if result.returncode:raise RuntimeError(f'special-file rejection failed: see {path}')
    print('startup-special-files',result.returncode,path.read_text().splitlines()[-1],flush=True)
