"""Check the actual static site directory before upload; standard library only."""
import json
import pathlib
import struct
import sys
from html.parser import HTMLParser
from urllib.parse import urlsplit
import xml.etree.ElementTree as ET

root = pathlib.Path(sys.argv[1]).resolve()
class Page(HTMLParser):
    def __init__(self):
        super().__init__()
        self.ids, self.links, self.meta = set(), [], {}
        self.canonical = None
    def handle_starttag(self, tag, attrs):
        attrs = dict(attrs)
        if 'id' in attrs:
            assert attrs['id'] not in self.ids, f'Duplicate ID: {attrs["id"]}'
            self.ids.add(attrs['id'])
        for key in ('src', 'href'):
            if key in attrs:
                self.links.append(attrs[key])
        if tag == 'meta':
            self.meta[attrs.get('property', attrs.get('name'))] = attrs.get('content')
        if tag == 'link' and attrs.get('rel') == 'canonical':
            self.canonical = attrs['href']
page = Page()
page.feed((root / 'index.html').read_text())
for target in page.links:
    url = urlsplit(target)
    if url.scheme or url.netloc:
        continue
    assert not url.path.startswith('/'), f'Project-path incompatible link: {target}'
    if url.path:
        path = (root / url.path).resolve()
        assert path.is_relative_to(root) and path.exists(), f'Missing local file: {target}'
    if url.fragment:
        assert url.fragment in page.ids, f'Missing anchor: {target}'
for name, expected in [('social.png', (1200, 630)), ('touch-icon.png', (180, 180))]:
    data = (root / 'assets' / name).read_bytes()
    assert data[:8] == b'\x89PNG\r\n\x1a\n', f'Invalid PNG: {name}'
    assert struct.unpack('>II', data[16:24]) == expected, f'Wrong dimensions: {name}'
ET.parse(root / 'assets/icon.svg')
manifest = json.loads((root / 'site.webmanifest').read_text())
assert manifest['start_url'] == './'
assert (root / '.nojekyll').exists()
if '--deployed' in sys.argv:
    assert page.canonical and page.canonical.startswith('https://')
    assert page.meta['og:url'] == page.canonical
    assert page.meta['og:image'] == page.canonical + 'assets/social.png'
    assert page.meta['og:image:alt']
    assert ET.parse(root / 'sitemap.xml').find('.//{*}loc').text == page.canonical
    assert 'Sitemap: ' + page.canonical.rstrip('/') + '/sitemap.xml' in (root / 'robots.txt').read_text()
    assert not (root / 'prepare.py').exists()
    assert not (root / 'README.md').exists()
    allowed = {'index.html', 'styles.css', '.nojekyll', 'site.webmanifest', 'robots.txt', 'sitemap.xml', 'assets/icon.svg', 'assets/social.png', 'assets/touch-icon.png'}
    actual = {str(p.relative_to(root)) for p in root.rglob('*') if p.is_file()}
    assert actual == allowed, f'Unexpected deployment files: {actual ^ allowed}'
print('Website checks passed' + (' (deployment output)' if '--deployed' in sys.argv else ' (source)'))
