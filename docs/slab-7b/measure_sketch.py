# Copyright (c) 2026 TaskTask LLC
# SPDX-License-Identifier: MIT
# Generates docs/slab-7b/measure-sketch.svg (back view of the 7B, glass down, plus a side sketch). Numbers from
# enclosure/board7b.py and Waveshare's outline drawing, converted to distances from the glass edges.
import sys
GW, GH = 192.96, 110.76
out = []
A = out.append
def rect(x, y, w, h, fill, stroke="#333", sw=0.3, rx=0, extra=""):
    A(f'<rect x="{x:.2f}" y="{y:.2f}" width="{w:.2f}" height="{h:.2f}" rx="{rx}" fill="{fill}" stroke="{stroke}" stroke-width="{sw}" {extra}/>')
def text(x, y, s, size=3.2, anchor="middle", fill="#222", weight="normal"):
    A(f'<text x="{x:.2f}" y="{y:.2f}" font-size="{size}" text-anchor="{anchor}" fill="{fill}" font-weight="{weight}">{s}</text>')
def tag(x, y, s):
    A(f'<circle cx="{x:.2f}" cy="{y:.2f}" r="{2.9 if len(s) == 1 else 3.3}" fill="#c0392b"/>')
    text(x, y + 1.1, s, size=3.3 if len(s) == 1 else 2.8, fill="#fff", weight="bold")
def dim(x1, y1, x2, y2, col="#c0392b"):
    A(f'<line x1="{x1:.2f}" y1="{y1:.2f}" x2="{x2:.2f}" y2="{y2:.2f}" stroke="{col}" stroke-width="0.35" '
      f'marker-start="url(#a)" marker-end="url(#a)"/>')
def line(x1, y1, x2, y2, col="#999", sw=0.25, dash="1,1"):
    A(f'<line x1="{x1:.2f}" y1="{y1:.2f}" x2="{x2:.2f}" y2="{y2:.2f}" stroke="{col}" stroke-width="{sw}" stroke-dasharray="{dash}"/>')

A('<svg xmlns="http://www.w3.org/2000/svg" viewBox="-24 -20 330 145" font-family="Helvetica, Arial, sans-serif">')
A('<defs><marker id="a" viewBox="0 0 6 6" refX="3" refY="3" markerWidth="4" markerHeight="4" orient="auto-start-reverse">'
  '<path d="M0,0 L6,3 L0,6 z" fill="#c0392b"/></marker></defs>')
text(GW / 2, -15.5, "BACK VIEW: board glass-down on the bench, antenna corner top right", size=3.6, weight="bold")
# glass, bracket, flex, PCB
rect(0, 0, GW, GH, "#e6eef5", rx=7.88)
rect(12.13, 7.94, 165.40, 97.60, "#d3d8dd")
rect(83.18, 81.2, 25.5, 26.1, "#e9d9a6", sw=0.2)
text(95.9, 100, "flex", size=2.8, fill="#7a6020")
rect(45.55, 8.14, 106.02, 73.0, "#cfe8d5", stroke="#2f7d4f")
text(98.5, 55, "PCB", size=4, fill="#2f7d4f", weight="bold")
# M3 bosses on the panel back, PCB M2.5 holes
for (x, y) in [(31.85, 21.58), (158.05, 21.58), (31.85, 87.23), (158.05, 87.23)]:
    rect(x - 4, y - 4, 8, 8, "#b8c0c8", sw=0.25)
    A(f'<circle cx="{x}" cy="{y}" r="1.5" fill="#fff" stroke="#333" stroke-width="0.3"/>')
for (x, y) in [(60.95, 27.43), (118.95, 27.43), (60.95, 76.43), (118.95, 76.48)]:
    A(f'<circle cx="{x}" cy="{y}" r="1.25" fill="#fff" stroke="#2f7d4f" stroke-width="0.35"/>')
# headers
hdr = [("J9", 31.41, 37.41), ("J7", 37.67, 43.67), ("J6", 43.91, 49.91), ("J8", 49.97, 57.97), ("H1", 58.04, 68.04),
       ("H3", 68.27, 78.27)]
for n, y0, y1 in hdr:
    hot = n in ("J9", "H1")
    rect(46.06, y0, 5.02, y1 - y0 - 0.3, "#f4c542" if hot else "#fff", sw=0.25)
    text(53, (y0 + y1) / 2 + 1, n, size=2.6 if hot else 2.2, anchor="start", weight="bold" if hot else "normal",
         fill="#222" if hot else "#777")
# module + antenna, USB-C
rect(131.18, 8.08, 18.0, 25.5, "#eee", sw=0.25)
rect(131.18, 8.08, 18.0, 6.85, "#f7b267", sw=0.25)
text(140.2, 12.6, "antenna", size=2.3)
text(140.2, 24, "ESP32", size=2.4, fill="#666")
rect(143.91, 39.38, 7.6, 8.93, "#fff", sw=0.25)
text(141.5, 44.6, "USB", size=2.3, anchor="end", fill="#777")
rect(143.91, 54.47, 7.6, 8.94, "#f4c542", sw=0.3)
text(141.5, 59.8, "UART1", size=2.6, anchor="end", weight="bold")
# picture area, as seen through from the front (dashed)
rect(19.04, 11.00, 154.88, 86.72, "none", stroke="#2c5d8a", sw=0.35, extra='stroke-dasharray="2,1.2"')
# edge names
A(f'<text x="6" y="{GH/2}" font-size="3" text-anchor="middle" font-weight="bold" transform="rotate(-90 6 {GH/2})">L (header edge)</text>')
A(f'<text x="{GW-6}" y="{GH/2}" font-size="3" text-anchor="middle" font-weight="bold" transform="rotate(90 {GW-6} {GH/2})">R (USB-C edge)</text>')
text(GW / 2 - 30, -3.6, "T (antenna edge)", size=3, weight="bold")
text(GW / 2 - 30, GH + 5, "B (flex edge)", size=3, weight="bold")
# D: glass outline
dim(0, -8, GW, -8); tag(GW / 2 + 22, -8, "D")
dim(-6, 0, -6, GH); tag(-6, GH / 2, "D")
# C: overhangs
dim(0, 96, 12.13, 96); tag(6, 91.5, "C")
dim(177.53, 96, GW, 96); tag(185.2, 91.5, "C")
dim(170, 0, 170, 7.94); tag(174.5, 4.2, "C")
dim(60, 105.54, 60, GH); tag(55.5, 108, "C")
# E: border (dashed = visible area on the front)
tag(24, 102.5, "E"); text(28.5, 103.6, "dashed = picture area: measure E from the FRONT", size=2.3, anchor="start", fill="#556")
# G: UART1 centre from B, PCB right edge from R
line(151.5, 58.94, 166, 58.94)
dim(164, 58.94, 164, GH); tag(168.5, 80, "G1")
dim(151.57, 69, GW, 69); tag(176, 69, "G2")
# H: J9 / H1 centres from T
line(38, 34.41, 46, 34.41); line(42, 63.04, 46, 63.04)
dim(38, 0, 38, 34.41); tag(38, 13, "P")
dim(42, 0, 42, 63.04); tag(42, 50, "S")
# I: antenna module right edge from R, top from T
dim(149.18, 11, GW, 11); tag(184, 15.5, "I1")
dim(126, 0, 126, 8.08); tag(121.5, 4.5, "I2")
line(31.85, 21.58, 22, 13); tag(20, 11.5, "K3")
# K: panel M3 holes; L: PCB M2.5 holes
dim(31.85, 30, 158.05, 30); tag(80, 30, "K1")
dim(24, 21.58, 24, 87.23); tag(24, 60, "K2")
dim(60.95, 72.5, 118.95, 72.5); tag(90, 72.5, "L1")
dim(68, 27.43, 68, 76.43); tag(68, 40, "L2")

# --- side sketch (not to scale): glass down on the bench ---
ox = 222
text(ox + 38, -15.5, "SIDE (not to scale)", size=3.6, weight="bold")
by = 112
A(f'<line x1="{ox - 6}" y1="{by}" x2="{ox + 76}" y2="{by}" stroke="#333" stroke-width="0.8"/>')
text(ox + 66, by + 5, "bench", size=2.6, fill="#555")
rect(ox, by - 4, 70, 4, "#e6eef5")                    # glass (exaggerated)
text(ox + 2, by - 1.2, "glass", size=2.2, anchor="start")
rect(ox + 8, by - 30, 56, 26, "#d3d8dd")              # LCD + bracket
text(ox + 36, by - 16, "LCD + bracket", size=2.4)
rect(ox + 18, by - 35, 40, 5, "#cfe8d5", stroke="#2f7d4f")  # PCB
rect(ox + 20, by - 58, 6, 23, "#f4c542", sw=0.3)     # header
rect(ox + 19, by - 66, 8, 8, "#fff", sw=0.3)          # plug
A(f'<path d="M{ox+23},{by-66} C{ox+23},{by-74} {ox+28},{by-75} {ox+48},{by-75}" fill="none" stroke="#c0392b" stroke-width="1.6"/>')
text(ox + 50, by - 74, "wires bent over", size=2.4, anchor="start")
text(ox + 28, by - 61, "plug", size=2.2, anchor="start")
text(ox + 28, by - 46, "PH2.0 header", size=2.2, anchor="start")
dim(ox - 3, by, ox - 3, by - 76.2); tag(ox - 3, by - 66, "A")
dim(ox + 14, by, ox + 14, by - 58); tag(ox + 14, by - 50, "A2")
dim(ox + 67, by, ox + 67, by - 30); tag(ox + 71.5, by - 20, "M")
dim(ox + 74, by, ox + 74, by - 4); tag(ox + 78.5, by - 8, "B")
text(ox + 36, by + 10.5, "B: glass alone, on the overhang past the bracket", size=2.3)
A('</svg>')
open(sys.argv[1], "w").write("\n".join(out))
