#!/usr/bin/env python3
"""Real Wine user32 window/message/display tests and false-success regressions."""
from pathlib import Path
import subprocess
root=Path(__file__).resolve().parents[1]
subprocess.run(['python3',root/'tools/build_window_probe.py'],stdout=subprocess.DEVNULL,check=True,timeout=120)
cases=[('wine-window','WineWindowDiagnostic',0,'Wine window, messages and software display passed'),
       ('window-queue-limit','WineWindowDiagnostic',0,'Wine window, messages and software display passed'),
       ('window-hidden','WineWindowDiagnostic',5,'window lifecycle/display proof incomplete'),
       ('window-wrong-exit','WineWindowDiagnostic',5,'Wine process exited with code 0'),
       ('window-bad-pointer','WineWindowDiagnostic',5,'NtUserGetMessage invalid output'),
       ('window-empty-queue','WineWindowDiagnostic',5,'NtUserGetMessage external-input wait unsupported'),
       ('wine-graphics','WineGraphicsDiagnostic',5,'window lifecycle/display proof incomplete')]
for name,folder,expected,reason in cases:
    log=root/'build'/f'{name}-window-test.log';image=root/'build'/f'{name}-window.ppm';image.unlink(missing_ok=True)
    with log.open('w') as out:
        result=subprocess.run([root/'build/FEX-Host/wincarry-fex-host-smoke',root/'build'/folder,name+'.exe',
            root/'Dependencies/Wine/nls',root/'build/WineServer-macos/storage','1','window',image],
            stdout=out,stderr=subprocess.STDOUT,timeout=40)
    output=log.read_text();assert result.returncode==expected and reason in output,f'{name}: see {log}'
    if expected:assert not image.exists(),f'{name}: failed run published a verified capture'
    else:
        assert 'Native live window frames: 1' in output
        data=image.read_bytes();header=b'P6\n320 180\n255\n';assert data.startswith(header) and len(data)==len(header)+320*180*3
        pixels=data[len(header):]
        def rgb(x,y):return pixels[(y*320+x)*3:(y*320+x+1)*3]
        assert rgb(0,0)==bytes((16,32,48)) and rgb(16,16)==bytes((176,240,64))
        assert rgb(303,31)==bytes((176,240,64)) and rgb(304,32)==bytes((16,32,48))
        assert rgb(207,71)==bytes((176,240,64)) and rgb(208,71)==bytes((16,32,48))
        assert rgb(16,159)==bytes((176,240,64)) and rgb(16,160)==bytes((16,32,48))
    print(name,'passed',f'(exit {result.returncode})',flush=True)
print('Window lifecycle, failed creation, invalid procedure/pointers, bounded/coalesced messages, self-destruction, live display and capture oracles passed')
