# Copyright (c) 2026 TaskTask LLC
# SPDX-License-Identifier: MIT
# Builds docs/slab-7b/slab-7b-measure.html from docs/slab-7b-measure.md (then print it to PDF with headless Chrome).
import re, html, sys
root = sys.argv[1]
md = open(f'{root}/docs/slab-7b-measure.md').read().split('\n\n<sub>')[0]
rows = [l for l in md.splitlines() if re.match(r'^\| \d+ \|', l)]
def inline(t):
    t = html.escape(t, quote=False)
    t = re.sub(r'\*\*(.+?)\*\*', r'<b>\1</b>', t)
    t = re.sub(r'`(.+?)`', r'<code>\1</code>', t)
    t = re.sub(r'\[(.+?)\]\((.+?)\)', r'\1', t)
    return t
trs = []
for l in rows:
    c = [x.strip() for x in l.strip('|').split('|')]
    trs.append('<tr>' + ''.join(f'<td class="c{i}">{inline(v)}</td>' for i, v in enumerate(c[:5]))
               + '<td class="box"></td><td class="box fit"></td></tr>')
sec = lambda name: md.split(f'## {name}\n\n')[1].split('\n## ')[0].strip()
intro = md.split('\n\n')[1]
intro = intro.split('Printable copy')[0] + 'Write' + intro.split('\nWrite', 1)[1] if 'Printable copy' in intro else intro
def para(t): return '<p>' + inline(' '.join(t.split('\n'))) + '</p>'
def bullets(t):
    items = re.split(r'\n- ', '\n' + t)[1:]
    return '<ul>' + ''.join('<li>' + inline(' '.join(i.split('\n'))) + '</li>' for i in items) + '</ul>'
note = md.split('Row 1 is the one')[1].split('\n\n')[0]
page = f'''<!doctype html><html><head><meta charset="utf-8"><title>7B slab: measure the board</title>
<!-- generated from ../slab-7b-measure.md by measure_html.py; edit the .md, not this -->
<style>
@page {{ size: Letter; margin: 0.3in 0.36in; }}
body {{ font-family: Helvetica, Arial, sans-serif; font-size: 7.3pt; line-height: 1.22; color: #111; margin: 0; }}
h1 {{ font-size: 12pt; margin: 0 0 2pt; }} h2 {{ font-size: 8.3pt; margin: 3pt 0 1pt; }}
p {{ margin: 1.5pt 0; }} ul {{ margin: 1pt 0; padding-left: 11pt; }} li {{ margin: 0.5pt 0; }}
img {{ width: 100%; display: block; margin: 0 auto; }}
table {{ border-collapse: collapse; width: 100%; table-layout: fixed; }}
th, td {{ border: 0.6pt solid #888; padding: 1.2pt 3pt; vertical-align: middle; }}
th {{ background: #eee; text-align: left; font-size: 7pt; }}
col.c0 {{ width: 14pt; }} col.c1 {{ width: 32pt; }} col.c3 {{ width: 92pt; }} col.c4 {{ width: 118pt; }}
col.m {{ width: 60pt; }} col.f {{ width: 30pt; }}
td.c0 {{ text-align: center; }} td.c1 {{ font-weight: bold; color: #c0392b; }}
td.fit {{ background: #f4f4f4; }}
tr.hi td {{ background: #fff6dc; }} tr.hi td.fit {{ background: #efe6c8; }}
.cols {{ display: flex; gap: 14pt; }} .cols > div {{ flex: 1; }}
code {{ font-size: 6.9pt; }}
</style></head><body>
<h1>7B slab: measure the board</h1>
{para(intro)}
<img src="measure-sketch.svg">
<table><colgroup><col class="c0"><col class="c1"><col><col class="c3"><col class="c4"><col class="m"><col class="f"></colgroup>
<tr><th>#</th><th>Tag</th><th>What, and from where</th><th>Model</th><th>Fits if</th><th>Measured</th><th>Fits? (us)</th></tr>
{''.join(trs).replace('<tr>', '<tr class="hi">', 1)}</table>
{para('Row 1 is the one' + note)}
<div class="cols"><div><h2>Cables to make</h2>{bullets(sec('Cables to make'))}</div>
<div><h2>Parts to gather</h2>{para(sec('Parts to gather'))}</div></div>
<h2>Test print first?</h2>{para(sec('Test print first?'))}
</body></html>'''
open(f'{root}/docs/slab-7b/slab-7b-measure.html', 'w').write(page)
