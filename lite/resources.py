#!/usr/bin/env python3
"""Generate a self-contained light and dark start page. No network on launch."""
from pathlib import Path
from base64 import b64encode
from html import escape
import shutil
import sys

def symbol(background, body):
    corner = "M20 1 H44 C57 1 63 7 63 20 V44 C63 57 57 63 44 63 H20 C7 63 1 57 1 44 V20 C1 7 7 1 20 1 Z"
    svg = ('<svg xmlns="http://www.w3.org/2000/svg" width="64" height="64">'
           f'<path d="{corner}" fill="{background}"/>{body}</svg>')
    return "data:image/svg+xml;base64," + b64encode(svg.encode()).decode()


art = [
    symbol("#52729e", '<circle cx="32" cy="32" r="18" stroke="#ffffff" stroke-width="3" fill="none"/>'
           '<path fill="none" stroke="#ffffff" stroke-width="2.5" d="M14 32 H50 M17 23 H47 M17 41 H47 '
           'M32 14 C19 22 19 42 32 50 C45 42 45 22 32 14 Z"/>'),
    symbol("#ed752b", '<path fill="#ffffff" d="M15 17 H44 V45 C44 48 46 50 48 50 H19 C16 50 15 48 15 45 Z"/>'
           '<path fill="none" stroke="#ed752b" stroke-width="3" d="M20 24 H39 M20 30 H39 M20 36 H30 M20 42 H36"/>'
           '<path fill="none" stroke="#ffffff" stroke-width="4" d="M49 23 V43 Q49 48 45 48"/>'),
    symbol("#915be1", '<path fill="#ffffff" d="M12 18 Q22 15 30 21 V48 Q22 42 12 45 Z '
           'M52 18 Q42 15 34 21 V48 Q42 42 52 45 Z"/>'),
    symbol("#078e87", '<path fill="#cdf9ee" d="M11 40 L27 18 L27 40 Z"/>'
           '<path fill="#ffffff" d="M31 9 Q46 22 50 40 H31 Z M10 44 H54 Q48 54 32 54 Q16 54 10 44 Z"/>')
]

target = Path(sys.argv[1])
target.mkdir(exist_ok=True, parents=True)
shutil.copyfile(Path(__file__).with_name("SearchEngines"), target / "SearchEngines")
for dark in [False, True]:
    theme = 'night' if dark else 'light'
    tint = '#64d6cc' if dark else '#00786e'
    accent = '#79baff' if dark else '#0064cc'
    text = '#f3f5fa' if dark else '#172038'
    muted = '#adb3c1' if dark else '#576178'
    bg = '#121319' if dark else '#f2f4f9'
    surface = '#24252e' if dark else '#ffffff'
    stroke = '#404350' if dark else '#dce0ea'
    (target / (theme + '.css')).write_text(f"""* {{font-family: Inter, sans-serif; font-size: 16px;}}
toolbar {{
  background: {bg}; border: none; border-bottom: 1px solid {stroke};
  padding: 6px 8px; color: {text};
}}
toolbar button {{
  min-width: 45px; min-height: 45px; background: transparent; border: none;
  border-radius: 24px; box-shadow: none; padding: 2px; margin: 0 2px;
  color: {accent}; -gtk-icon-shadow: none;
}}
#lite-new-tab {{font-size: 26px; font-weight: 500; color: {accent};}}\ntoolbar button:disabled {{color: {muted}; opacity: .45;}}
toolbar button:active {{background: {stroke};}}
toolbar entry {{
  min-height: 44px; padding: 0 14px; margin: 1px 6px;
  background: {surface}; border: 1px solid {stroke}; border-radius: 28px;
  color: {text}; font-size: 17px; box-shadow: none; caret-color: {accent};
}}
toolbar entry:focus {{border-color: {accent};}}
toolbar entry image {{color: {muted}; margin-right: 7px;}}
scrollbar {{background: transparent; min-width: 5px;}}
scrollbar trough {{min-width: 5px; background: transparent;}}
scrollbar slider {{min-width: 5px; border: 0; background: {muted}; opacity: .65;}}
notebook,notebook header {{border: none; background: {bg};}}
notebook header tab {{min-height: 43px; padding: 1px 12px; color: {text};}}
menu,menuitem {{background: {surface};color: {text};}}
menuitem {{min-height: 39px; padding: 3px 16px;}}
menuitem:hover {{background: {stroke};}}
""")
    links = [
        ("Wikipedia", "Encyclopedia", "https://en.wikipedia.org/wiki/Main_Page"),
        ("Hacker News", "Technology", "https://news.ycombinator.com/"),
        ("Project Gutenberg", "Free books", "https://www.gutenberg.org/"),
        ("Vela", "iPad guide", "https://sabino.pro/vela/guide.html"),
    ]
    rows = ''.join(f'<a class="row" href="{escape(url)}"><span class="hint">{detail}</span>'
                   f'<img class="badge" src="{icon}" width="42" height="42" alt=""><b>{label}</b></a>'
                   for icon, (label, detail, url) in zip(art, links))
    corners = []
    for position, shape in [
        ("left:0;top:0", "M0 0 H24 C7 0 0 7 0 24 Z"),
        ("left:0;bottom:0", "M0 24 H24 C7 24 0 17 0 0 Z"),
        ("right:0;top:0", "M24 0 H0 C17 0 24 7 24 24 Z"),
        ("right:0;bottom:0", "M24 24 H0 C17 24 24 17 24 0 Z")
    ]:
        svg = ('<svg xmlns="http://www.w3.org/2000/svg" width="24" height="24">'
               f'<path d="{shape}" fill="{bg}"/></svg>')
        data = b64encode(svg.encode()).decode()
        corners.append(f'<img style="position:absolute;{position}" width="24" height="24" alt="" '
                       f'src="data:image/svg+xml;base64,{data}">')
    html = f"""<!doctype html><html lang="en"><head>
<meta charset="utf-8"><title>Web Lite</title>
<style>
html, body {{background:{bg};color:{text};margin:0;font:18px Inter,sans-serif}}
main {{display:block;width:74%;max-width:632px;margin:0 auto;padding:55px 0 38px}}
h1 {{font-size:39px;letter-spacing:-1px;margin:0 0 13px}}
h1 span {{color:{tint}}}
a {{text-decoration:none;color:{accent}}}
.row {{display:block;background:{surface};padding:14px 20px;line-height:40px;
border-bottom:1px solid {stroke};color:{text}}}
.badge {{display:inline-block;vertical-align:middle;width:42px;height:42px;margin-right:16px}}
.hint {{float:right;color:{muted};font-size:16px}}
p {{color:{muted};font-size:16px;line-height:1.5;margin:8px 0 28px}}
footer {{display:block;color:{muted};font-size:15px;line-height:1.7;margin:26px 0 0}}
</style></head>
<body><main><h1>Web <span>Lite</span></h1>
<p>Enter an address or search with DuckDuckGo in the bar above.</p>
<div style="position:relative">{rows}{''.join(corners)}</div>
<footer>Use Browser for sites that need JavaScript or video.<br>
<a href="about:credits">NetSurf credits</a> &nbsp; · &nbsp; <a href="about:licence">Licences</a></footer>
</main></body></html>"""
    (target / ('night.html' if dark else 'start.html')).write_text(html)
