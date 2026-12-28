#!/usr/bin/env python3
"""Run original Wine/FEX service regressions without rebuilding the harness."""
from pathlib import Path
import os,shutil,subprocess,tempfile

root=Path(__file__).resolve().parents[1]
binary=root/'build/FEX-Host/wincarry-fex-host-smoke'
def run(directory,exe,mode,label,expected,reason):
    log=root/'build'/f'process-services-{label}.log'
    with log.open('w') as out:
        result=subprocess.run([binary,directory,exe,root/'Dependencies/Wine/nls',
            root/'build/WineServer-macos/storage',str(mode),'startup'],
            stdout=out,stderr=subprocess.STDOUT,timeout=20)
    text=log.read_text()
    assert result.returncode==expected and reason in text,f'{label}: see {log}'
    assert 'ERROR: AddressSanitizer' not in text and 'runtime error:' not in text,label
    print(label,'passed',flush=True)

normal=root/'build/WineNormalDiagnostic'
startup=root/'build/WineStartupDiagnostic'
run(normal,'wine-console.exe',1,'console',0,'Win32 console exited 42')
assert not (normal/'wincarry-must-not-create.log').exists(),'read-only denial created a file'
run(startup,'startup.exe',0,'attributes',0,'PE startup, TLS, DLL lifecycle')
with tempfile.TemporaryDirectory(prefix='wincarry-process-services-') as temporary:
    directory=Path(temporary)/'runtime';shutil.copytree(startup,directory)
    for dll in (root/'build/WineBaseDLLs').glob('*.dll'):shutil.copyfile(dll,directory/dll.name)
    run(directory,'wine-console-zero.exe',1,'wrong-exit',5,'Wine process exited with code 0')
    run(directory,'wine-console.exe',3,'early-halt',5,'did not reach verified process exit')
    run(directory,'wine-console.exe',4,'bad-context',5,'NtContinue unsupported initial context flags')
    run(directory,'wine-console.exe',5,'bad-rip',5,'NtContinue initial context mismatch')
    outside=Path(temporary)/'outside';outside.write_text('private external fixture')
    os.mkfifo(directory/'fixture-pipe');(directory/'fixture-link').symlink_to(outside)
    run(directory,'startup-special.exe',0,'special-files',0,'PE startup, TLS, DLL lifecycle')
print('Seven process-service cases passed: atomic waits, real timeout, mutex/semaphore, attributes, no false startup success and special-file confinement')
