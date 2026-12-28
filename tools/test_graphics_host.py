#!/usr/bin/env python3
"""Real Wine loader + FEX graphics execution, pixels, and failure oracles."""
from pathlib import Path
import subprocess
root=Path(__file__).resolve().parents[1]
subprocess.run(['python3',root/'tools/build_graphics_probe.py'],check=True)
image=root/'build/wine-graphics.ppm'
image.unlink(missing_ok=True)
for exe,reason in [('wine-graphics','Wine software bitmap rendered'),
                   ('graphics-no-flush','did not capture a flushed DIB'),
                   ('graphics-wrong-exit','Wine process exited with code 0'),
                   ('graphics-unknown','unsupported service: NtGdiGetDeviceCaps')]:
    log=root/'build'/f'{exe}-host.log'
    output_image=image if exe=='wine-graphics' else root/'build'/f'{exe}.ppm'
    output_image.unlink(missing_ok=True)
    with log.open('w') as out:
        result=subprocess.run([root/'build/FEX-Host/wincarry-fex-host-smoke',root/'build/WineGraphicsDiagnostic',exe+'.exe',
            root/'Dependencies/Wine/nls',root/'build/WineServer-macos/storage','1','graphics',output_image],
            stdout=out,stderr=subprocess.STDOUT,timeout=30)
    output=log.read_text()
    expected=0 if exe=='wine-graphics' else 5
    assert result.returncode==expected and reason in output, f'{exe}: see {log}'
    if expected:assert not output_image.exists(),f'{exe}: failed diagnostic published a frame'
    print(exe,result.returncode,output.splitlines()[-1],flush=True)
header=b'P6\n320 180\n255\n'
data=image.read_bytes();assert data.startswith(header)
pixels=data[len(header):];assert len(pixels)==320*180*3
def rgb(x,y):return pixels[(y*320+x)*3:(y*320+x+1)*3]
assert rgb(0,0)==bytes((16,32,48))
assert rgb(0,16)==bytes((176,240,64))
assert rgb(300,4)==bytes((255,0,0)) and rgb(300,5)==bytes((0,0,255))
assert rgb(301,8)==bytes((255,0,0)) and rgb(301,9)==bytes((0,0,255))
assert rgb(304,160)==bytes((16,32,48))
print('Captured pixels: dimensions, clipping, orientation, stride, colors and copy verified')
