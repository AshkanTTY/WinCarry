"""Finalize URL metadata in an isolated deployment checkout; no third-party packages."""
import html
import pathlib
import sys
from urllib.parse import urlparse

root = pathlib.Path(__file__).resolve().parent
origin = sys.argv[1].rstrip('/')
parsed = urlparse(origin)
if parsed.scheme != 'https' or not parsed.netloc or parsed.query or parsed.fragment:
    raise SystemExit('Provide the actual HTTPS site URL, including its project path.')
page = root / 'index.html'
content = page.read_text()
content = content.replace('content="assets/social.png"', f'content="{html.escape(origin, quote=True)}/assets/social.png"')
content = content.replace('</head>', f'  <link rel="canonical" href="{html.escape(origin, quote=True)}/">\n  <meta property="og:url" content="{html.escape(origin, quote=True)}/">\n</head>')
page.write_text(content)
(root / 'sitemap.xml').write_text(f'<?xml version="1.0" encoding="UTF-8"?>\n<urlset xmlns="http://www.sitemaps.org/schemas/sitemap/0.9"><url><loc>{html.escape(origin)}/</loc></url></urlset>\n')
(root / 'robots.txt').write_text(f'User-agent: *\nAllow: /\nSitemap: {origin}/sitemap.xml\n')
# Do not publish maintenance scripts or internal setup notes.
(root / 'README.md').unlink(missing_ok=True)
(root / 'prepare.py').unlink()
