#!/usr/bin/env python3
"""Real DXVK must stop at its missing host driver; this is not rendering proof."""
from pathlib import Path
import subprocess

root=Path(__file__).resolve().parents[1]
binary=root/'build/FEX-Host/wincarry-fex-host-smoke'
reason='Wine startup stopped at unsupported service: Wine Vulkan Unix driver unavailable'
cases=[('dxvk',root/'build/DXVKDiagnostic','wine-direct3d.exe',1,5,True),
       ('console',root/'build/WineNormalDiagnostic','wine-console.exe',1,0,False),
       ('bad-context',root/'build/DXVKDiagnostic','wine-direct3d.exe',4,5,False),
       ('missing-base',root/'build/WineStartupDiagnostic','startup.exe',1,5,False)]
for label,directory,exe,mode,expected,reached in cases:
    log=root/'build'/f'direct3d-{label}-boundary.log'
    with log.open('w') as out:
        result=subprocess.run([binary,directory,exe,root/'Dependencies/Wine/nls',
            root/'build/WineServer-macos/storage',str(mode),'startup'],stdout=out,stderr=subprocess.STDOUT,timeout=30)
    text=log.read_text()
    assert result.returncode==expected and (reason in text)==reached,f'{label}: see {log}'
    assert 'AddressSanitizer:' not in text and 'runtime error:' not in text,f'{label}: sanitizer error'
    if reached:assert 'DXVK: 3.2.1' in text and 'Game: wine-direct3d.exe' in text
    print(label,'boundary oracle passed',flush=True)
print('Actual D3D11/DXVK startup reaches the missing Windows Vulkan driver and stops cleanly; unrelated runs cannot satisfy its boundary oracle. Direct3D rendering remains unavailable.')
