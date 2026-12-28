#!/usr/bin/env python3
"""Pin official graphics libraries. No launcher or host-driver code is fetched."""
from pathlib import Path
import hashlib,json,shutil,tarfile,urllib.request

root=Path(__file__).resolve().parents[1]
lock=json.loads((root/'GraphicsDependencies.lock.json').read_text())
output=root/'build/Graphics';output.mkdir(exist_ok=True)
for name,item in lock.items():
    archive=root/'build'/item['archive']
    # The license was historically cached next to the extracted libraries.
    cached=output/item['archive']
    if not archive.exists() and cached.exists():shutil.copyfile(cached,archive)
    if not archive.exists():
        temporary=archive.with_suffix(archive.suffix+'.partial')
        with urllib.request.urlopen(item['url'],timeout=60) as response,temporary.open('wb') as stream:
            shutil.copyfileobj(response,stream)
        temporary.replace(archive)
    if hashlib.sha256(archive.read_bytes()).hexdigest()!=item['sha256']:
        raise RuntimeError(f'{name}: archive checksum mismatch')
    if 'folder' in item:
        destination=output/item['folder'];destination.mkdir(exist_ok=True)
        marker=destination/'.verified-archive'
        if not marker.exists() or marker.read_text()!=item['sha256']:
            with tarfile.open(archive) as packed:packed.extractall(destination,filter='data')
            marker.write_text(item['sha256'])
    if 'licenseTarget' in item:
        shutil.copyfile(archive,root/'Resources/Licenses'/item['licenseTarget'])
    print(name,'checksum verified',flush=True)
licenses=root/'Resources/Licenses'
shutil.copyfile(output/'ios/MoltenVK/LICENSE',licenses/'MoltenVK-Apache-2.0.txt')
shutil.copyfile(root/'build/DXVK-LICENSE.txt',licenses/'DXVK-zlib.txt')
dxvk=root/'build/DXVKRuntime';dxvk.mkdir(exist_ok=True)
for name in ('d3d11.dll','dxgi.dll'):
    shutil.copyfile(output/'dxvk/dxvk-3.2.1/x64'/name,dxvk/name)
(dxvk/'manifest.json').write_text(json.dumps({
    'version':'3.2.1','source':lock['DXVK']['url'],'archiveSHA256':lock['DXVK']['sha256'],
    'windowsVulkanBridgeAvailable':False,'direct3DAvailable':False,
    'files':{name:hashlib.sha256((dxvk/name).read_bytes()).hexdigest() for name in ('d3d11.dll','dxgi.dll')}
},indent=2)+'\n')
print('DXVK is staged for integration; library presence does not establish D3D execution')
