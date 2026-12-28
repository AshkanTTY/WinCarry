#!/usr/bin/env python3
"""Wine/FEX child GUI, real Metal commands and input/capture acceptance oracles."""
from pathlib import Path
import os,subprocess
root=Path(__file__).resolve().parents[1]
subprocess.run(['python3',root/'tools/build_window_probe.py'],stdout=subprocess.DEVNULL,check=True,timeout=120)
cases=[('interactive','wine-interactive','interactive',0,'Windows child GUI, input and Metal GDI passed',False),
       ('keys','interactive-keys','interactive',0,'Windows child GUI, input and Metal GDI passed',False),
       ('wrong-exit','interactive-wrong-exit','interactive',5,'Wine process exited with code 0',False),
       ('cancel','wine-interactive','interactive-cancel',5,'Window input cancelled',False),
       ('bad-key','wine-interactive','interactive-bad-key',5,'Wine process exited with code 71',False),
       ('window-only','wine-window','interactive',5,'Interactive GUI/input/GPU proof incomplete',False),
       ('no-GPU','wine-interactive','interactive',5,'Interactive Metal/input backend unavailable',True)]
for label,exe,mode,expected,reason,no_gpu in cases:
    log=root/'build'/f'interactive-{label}-test.log';image=root/'build'/f'interactive-{label}.ppm';image.unlink(missing_ok=True)
    env=os.environ.copy()
    if no_gpu:env['WINCARRY_TEST_NO_METAL']='1'
    with log.open('w') as out:
        result=subprocess.run([root/'build/FEX-Host/wincarry-fex-host-smoke',root/'build/WineWindowDiagnostic',exe+'.exe',root/'Dependencies/Wine/nls',
            root/'build/WineServer-macos/storage','1',mode,image],stdout=out,stderr=subprocess.STDOUT,timeout=40,env=env)
    text=log.read_text();assert result.returncode==expected and reason in text,f'{label}: see {log}'
    if expected:assert not image.exists(),f'{label}: failed run published verified pixels'
    else:
        assert 'Interactive input=6 GPU=8 windows=2/2 frames=4' in text
        header=b'P6\n320 180\n255\n';data=image.read_bytes();assert data.startswith(header) and len(data)==len(header)+320*180*3
        pixels=data[len(header):]
        def rgb(x,y):return pixels[(y*320+x)*3:(y*320+x+1)*3]
        assert rgb(0,0)==bytes((16,32,48))
        assert rgb(16,16)==rgb(16,144)==bytes((240,144,64))
        assert rgb(32,64)==rgb(159,111)==bytes((176,240,64))
        assert rgb(160,112)==bytes((16,32,48))
    print(label,'passed',f'(exit {result.returncode})',flush=True)
print('Child geometry, focus/capture, Get/PeekMessage errors, input, 64-bit SendMessage, GPU fill/copy and failure publication checks passed')
