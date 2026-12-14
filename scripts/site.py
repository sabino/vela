"""Generate static GitHub Pages documents and the catalog from the pinned release."""
from html import escape
from pathlib import Path
import json
import shutil

root = Path(__file__).resolve().parents[1]
src = root / 'site'
out = root / 'docs'
entries = json.loads((out/'apps/index.json').read_text())
repo = 'https://github.com/sabino/vela'
shutil.copyfile(src/'style.css', out/'style.css')
(out/"version.json").write_text(json.dumps({"version": "1.3.1", "installerRevision": 1})+"\n")
pages = dict(index='Overview', store='App Store', guide='Guide', sdk='SDK', install='Install')


def page(key, section):
    label = pages[key]
    nav = ''.join(f'<a href="{i}.html"'+(' aria-current="page"' if i == key else '')+f'>{title}</a>' for i,title in pages.items() if i != 'install')
    install = ' aria-current="page"' if key == 'install' else ''
    html = f"""<!doctype html>
<html lang="en"><head><meta charset="utf-8">
<meta name="viewport" content="width=device-width,initial-scale=1">
<title>Vela · {label} for iPad mini</title>
<meta name="description" content="A native ARMv7 desktop, touch apps, games and a Codex workspace for the first iPad mini running Cascadia Linux.">
<link rel="icon" href="vela.svg"><link rel="stylesheet" href="style.css"></head>
<body><header><nav aria-label="Main"><a class="brand" href="index.html"><img src="vela.svg" alt="">Vela</a>
<div>{nav}</div><a class="btn small" href="install.html"{install}>Install Vela</a></nav></header>
<main>{section}</main>
<footer><a href="{repo}">Source on GitHub ↗</a><a href="{repo}/releases/tag/v1.3.1-r1">Releases</a><a href="{repo}/blob/main/UPSTREAM.md">Cascadia changes</a><a href="guide.html#checks">Test results</a><a href="apps/index.json">Catalog JSON</a>
<p>Vela 1.3.1 · Hardware preview for P105. Independent Linux project built on Project Cascadia. Illustrations use sample data from ARMv7 emulation and the native motion preview.</p></footer></body></html>"""
    (out/f'{key}.html').write_text(html+'\n')


def card(row):
    name, key = row['name'], row['id']
    return f"""<article id="{key}" data-kind="{row['kind']}">
<a class="art" style="--accent:{row['color']}" href="images/{key}.png"><img loading="lazy" src="images/{key}.png" width="1024" height="728" alt="Open full screenshot of {name}"></a>
<div class="content"><div class="row"><h2 class="name">{name}</h2><span class="meta">{row['kind']} · {row['bytes']:,} bytes</span></div>
<p>{escape(row['about'])}</p><div class="row"><a class="btn small soft" href="{row['file']}" download="{key}.pkg" aria-label="Download {name} package">Get .pkg</a>
<a class="fine" href="#on-ipad">Install on iPad</a></div>
<details><summary>How to use {name}</summary><p>{escape(row['tip'])}</p><p>Version {row['version']} · ARMv7 · ABI 1</p><small>SHA-256<br>{row['sha256']}</small></details></div></article>"""


for key in pages:
    content = (src/f'{key}.html').read_text()
    content = content.replace('<!--cards-->', '\n'.join(map(card, entries)))
    content = content.replace('<!--hash-->', (out/'SHA256SUMS').read_text().split()[0])
    page(key, content)
