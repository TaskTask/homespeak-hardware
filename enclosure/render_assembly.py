# Copyright (c) 2026 TaskTask LLC
# SPDX-License-Identifier: MIT
"""Render the assembly guide's images (docs/assembly/img) from the enclosure STLs.

Shaded pyvista renders of the printed parts with inserts, screws and boards placed where they go; each step's
numbered callouts are projected from 3D points and drawn onto a copy of its render.

    cd enclosure
    python enclosure.py out                      # build the STLs into enclosure/out
    pip install pyvista pillow                   # on top of requirements.txt
    python render_assembly.py                    # or: render_assembly.py [STL_DIR] [OUT_DIR]

Callout numbers match the keys in docs/assembly/README.md: keep STEPS below in step with it.
"""
import json, math, os, sys
import numpy as np, pyvista as pv, vtk
from PIL import Image, ImageDraw, ImageFont

import board as b
from slab import BOSSES

pv.OFF_SCREEN = True
HERE = os.path.dirname(os.path.abspath(__file__))
REPO = os.path.dirname(HERE)
SRC = sys.argv[1] if len(sys.argv) > 1 else os.path.join(HERE, 'out')
OUT = sys.argv[2] if len(sys.argv) > 2 else os.path.join(REPO, 'docs', 'assembly', 'img')
RAW = os.path.join(HERE, 'out', 'assembly')        # un-annotated renders and points.json (not committed)
os.makedirs(OUT, exist_ok=True); os.makedirs(RAW, exist_ok=True)
W, H = 1600, 1100
T = math.radians(20)

def load(n): return pv.read(os.path.join(SRC, n))
BLACK = '#3a3d42'; BODY = '#8a8f96'; BASE = '#6f8fae'; BRASS = '#d4a63a'; STEEL = '#c9ced4'; PCB = '#2f7d4f'; GLASS = '#22262c'

def cyl(c, d, r, h):
    return pv.Cylinder(center=c, direction=d, radius=r, height=h, resolution=48, capping=True)

def insert(top, axis):  # top centre of insert face, axis pointing INTO the hole
    a = np.array(axis, float); a /= np.linalg.norm(a)
    c = np.array(top) + a * 3.0
    outer = cyl(c, a, 2.5, 6.0)
    return outer

def screw(head_bottom, axis, L, hd=5.7, hh=1.65, sd=3.0):
    """head_bottom: point where head meets the part; axis: direction the shaft points (into the part)."""
    a = np.array(axis, float); a /= np.linalg.norm(a)
    p = np.array(head_bottom, float)
    head = cyl(p - a * hh / 2, a, hd / 2, hh)
    dome = pv.Sphere(radius=hd / 2, center=p - a * hh * 0.4, theta_resolution=40, phi_resolution=20)
    dome = dome.clip(normal=-a, origin=p - a * hh, invert=True).clip(normal=a, origin=p - a * hh * 0.4, invert=False)
    shaft = cyl(p + a * L / 2, a, sd / 2, L)
    return head.merge(shaft)

def box(x0, x1, y0, y1, z0, z1):
    return pv.Box(bounds=(x0, x1, y0, y1, z0, z1))

def new():
    p = pv.Plotter(off_screen=True, window_size=(W, H), lighting='none')
    p.set_background('white')
    p.add_light(pv.Light(light_type='headlight', intensity=0.55))
    p.add_light(pv.Light(position=(1, 1, 2), focal_point=(0, 0, 0), light_type='camera light', intensity=0.55))
    p.add_light(pv.Light(position=(-1, 0.4, 0.6), focal_point=(0, 0, 0), light_type='camera light', intensity=0.25))
    return p

def part(p, m, color, edges=True, opacity=1.0):
    p.add_mesh(m, color=color, smooth_shading=False, specular=0.25, specular_power=20, ambient=0.18, diffuse=0.8, opacity=opacity)
    if edges:
        fe = m.extract_feature_edges(feature_angle=35, boundary_edges=False, non_manifold_edges=False, manifold_edges=False)
        if fe.n_points:
            p.add_mesh(fe, color='#15171a', line_width=1.6)

def finish(p, name, pts, cam):
    p.camera_position = cam['pos']
    if 'zoom' in cam: p.camera.zoom(cam['zoom'])
    try: p.enable_anti_aliasing('ssaa')
    except Exception: pass
    p.render()
    out = {}
    for k, xyz in pts.items():
        c = vtk.vtkCoordinate(); c.SetCoordinateSystemToWorld(); c.SetValue(*map(float, xyz))
        d = c.GetComputedDoubleDisplayValue(p.renderer)
        out[k] = [round(d[0], 1), round(H - d[1], 1)]
    p.screenshot(os.path.join(RAW, f'{name}.png'))
    p.close()
    return out

res = {}

# ---------------- slab part 1: bezel + board (bezel STL frame; z_b = z_slab + 7.9) ----------------
EXP = 26.0
p = new()
bez = load('nightstand_bezel.stl'); part(p, bez, BLACK)
part(p, box(0, 123.25, 0, 74, 6.3 + EXP, 7.9 + EXP), PCB)
cx, cy = 61.625, 37.0
part(p, box(cx - 52.75, cx + 52.75, cy - 33.6, cy + 33.6, 0.8 + EXP, 6.3 + EXP), GLASS)
part(p, box(103.75, 110.75, 0.5, 5.5, 7.9 + EXP, 11.9 + EXP), '#f0f0f0')
part(p, box(b.PCB_W - b.P1_HOUSING_D, b.PCB_W, b.P1_HOUSING_Y[0], b.P1_HOUSING_Y[1], 7.9 + EXP, 7.9 + b.P1_H + EXP), '#f0f0f0')  # P1
part(p, box(4.5, 8.0, 17, 23, 7.9 + EXP, 12.4 + EXP), '#222222'); part(p, box(4.5, 8.0, 27.25, 33.25, 7.9 + EXP, 12.4 + EXP), '#222222')
bosses = BOSSES
P = {'b1': (bosses[0][0], bosses[0][1], 9.9), 'b2': (bosses[1][0], bosses[1][1], 9.9), 'b3': (bosses[2][0], bosses[2][1], 9.9), 'b4': (bosses[3][0], bosses[3][1], 9.9),
     'usb': (123.6, 40.3, 11.2 + EXP), 'p1': (b.PCB_W - b.P1_HOUSING_D / 2, b.P1_POS, 7.9 + b.P1_H + EXP), 'p4': (107.25, 3.0, 11.9 + EXP), 'sw': (6.25, 25, 12.4 + EXP),
     'chan': (100.75, -12.5, 9.9), 'pocket': (20, 60, 1.0), 'pcb': (60, 70, 7.9 + EXP)}
cam = {'pos': [(61.6, -230, 260), (61.6, 30, 15), (0, 0.6, 1)], 'zoom': 1.2}
res['slab1'] = finish(p, 'slab1', P, cam)

# ---------------- slab part 2: back cover, seen from outside (back STL frame flipped so its back face is up) ----------------
p = new()
bk = load('nightstand_back.stl')
pts = bk.points.copy(); bk.points = np.c_[pts[:, 0], -pts[:, 1], 14.9 - pts[:, 2]]
bk.flip_faces(inplace=True)
part(p, bk, '#55595f')
EXS = 22
for x, y in bosses:
    part(p, screw((x, y, 12.9 + EXS + 2), (0, 0, -1), 10), STEEL)
ins = []
for x in (34.625, 88.625):
    top = (x, -23.7 - 12, 8.9)
    part(p, insert(top, (0, 1, 0)), BRASS); ins.append(top)
P = {'s1': (bosses[0][0], bosses[0][1], 12.9 + EXS + 2.4), 's2': (bosses[1][0], bosses[1][1], 12.9 + EXS + 2.4),
     's3': (bosses[2][0], bosses[2][1], 12.9 + EXS + 2.4), 's4': (bosses[3][0], bosses[3][1], 12.9 + EXS + 2.4),
     'i1': (34.625, -23.7 - 12 - 3, 8.9), 'i2': (88.625, -23.7 - 12 - 3, 8.9),
     'tongue': (61.6, -18.7, 3.0), 'tabs': (6.25, 25, 14.9), 'chan': (100.75, -23.7, 7.0)}
cam = {'pos': [(61.6 + 40, -200, 200), (61.6, 15, 5), (0, 0.6, 1)], 'zoom': 1.2}
res['slab2'] = finish(p, 'slab2', P, cam)

# ---------------- plinth body, upside down (STL frame: desk (x,y,z) -> (x,-y,30-z)) ----------------
def d2s(x, y, z): return (x, -y, 30 - z)
p = new()
body = load('nightstand_plinth.stl'); part(p, body, BODY)
BS = [(48.2, -27.0), (48.2, 48.0), (-48.3, 2.0), (-48.3, 30.0), (0.0, -14.0), (-8.0, 48.0)]
EXI = 14
for x, y in BS:
    sx, sy, sz = d2s(x, y, 4)
    part(p, insert((sx, sy, sz + EXI), (0, 0, -1)), BRASS)
# tongue screws (head in counterbore inside the cavity), shaft goes desk-up along u
u_desk = np.array([0, math.sin(T), math.cos(T)])
u = np.array([0, -u_desk[1], -u_desk[2]])
heads = []
for x in (27.0, -27.0):
    hb = np.array(d2s(x, -14.93, 10.65)) - u * 16
    part(p, screw(hb, u, 12), STEEL); heads.append(hb)
# sensor board above its pocket, parts side toward the front wall (STL -y? desk front -Y -> STL +y)
ES = 22
part(p, box(-8.25, 8.25, 28.8, 30.4, 9.4 + ES, 26 + ES), PCB)
part(p, box(-1.9, 4.9, 30.4, 31.0 if False else 32.8, 15.0 + ES, 17.5 + ES), '#e8e8e8')  # chip (on front face)
# USB-C receptacle out the back (STL -y side)
ER = 22
px, pz = -37.0, 30 - 7.8
part(p, box(px - 10.05, px + 10.05, -57.8 - ER, -56.3 - ER, pz - 3.35, pz + 3.35), '#2b2b2b')
part(p, box(px - 5.25, px + 5.25, -56.3 - ER, -56.3 - ER + 13, pz - 2.25, pz + 2.25), PCB)
for dx in (-7.65, 7.65):
    part(p, screw((px + dx, -57.8 - ER - 8, pz), (0, 1, 0), 8, hd=3.8, hh=1.3, sd=2.0), STEEL)
P = {
 'bins': d2s(48.2, 48.0, 4 - EXI - 6), 'bins2': d2s(-48.3, 2.0, 4 - EXI - 6), 'bins3': d2s(0, -14, 4 - EXI - 6),
 'tscr': tuple(heads[0] - u * 1.5), 'tscr2': tuple(heads[1] - u * 1.5),
 'cbore': d2s(27, -14.93, 10.65),
 'sens': (0, 29.6, 26 + ES), 'pocket': d2s(0, -29, 4),
 'rec': (px, -57.8 - ER, pz + 3.35), 'm2': (px + 7.65, -57.8 - ER - 9.3, pz),
 'ball': d2s(11.2, 21, 4), 'ballf': d2s(38, -18, 4),
 'pass': d2s(-39, -9, 4), 'slack': d2s(-37, 18, 4), 'lead': d2s(-18, -25.5, 4),
 'front': d2s(0, -35, 12), 'back': d2s(0, 58, 12),
}
cam = {'pos': [(150, 150, 230), (0, -5, 15), (0, 0, 1)], 'zoom': 1.15}
res['body'] = finish(p, 'body', P, cam)

# ---------------- base, from below (desk frame) ----------------
p = new()
base = load('nightstand_plinth_base.stl'); part(p, base, BASE)
EXD = 16
for x, y in BS:
    part(p, screw((x, y, 2.0 - EXD - 2), (0, 0, 1), 10), STEEL)
FEET = [(-38, -24), (38, -24), (-38, 47), (38, 47)]
for x, y in FEET:
    part(p, cyl((x, y, -EXD - 14), (0, 0, 1), 5, 2.5), '#1d1f22')
P = {'bscr': (48.2, 48.0, 2 - EXD - 2 - 1.6), 'bscr2': (-48.3, 2, 2 - EXD - 2 - 1.6), 'bscr3': (0, -14, 2 - EXD - 2 - 1.6),
     'feet': (38, 47, -EXD - 15.25), 'feet2': (-38, -24, -EXD - 15.25), 'frec': (38, -24, 0), 'tab': (0, -33.0, 0),
     'lug': (-50.6, 30, 0), 'front': (0, -33, 4), 'cbo': (-8, 48, 0)}
cam = {'pos': [(-120, -170, -230), (0, 10, -10), (0, 0, 1)], 'zoom': 1.2}
res['base'] = finish(p, 'base', P, cam)

# ---------------- assembled (desk frame) ----------------
def slab_to_desk(pts):
    xs, ys, zs = pts[:, 0], pts[:, 1], pts[:, 2]
    X = -xs + 61.625
    Y = math.sin(T) * ys + math.cos(T) * zs - 6.052
    Z = math.cos(T) * ys - math.sin(T) * zs + 37.958
    return np.c_[X, Y, Z]
p = new()
bz = load('nightstand_bezel.stl'); q = bz.points.copy(); q[:, 2] -= 7.9; bz.points = slab_to_desk(q); bz.flip_faces(inplace=True)
part(p, bz, BLACK)
bk = load('nightstand_back.stl'); q = bk.points.copy(); q = np.c_[q[:, 0], -q[:, 1], 7.0 - q[:, 2]]; bk.points = slab_to_desk(q)
part(p, bk, '#55595f')
gl = box(61.625 - 51.55, 61.625 + 51.55, 37 - 32.4, 37 + 32.4, -7.6, -7.2)
gl = gl.triangulate(); gl.points = slab_to_desk(gl.points); part(p, gl, '#101418', edges=False)
bd = load('nightstand_plinth.stl'); q = bd.points.copy(); bd.points = np.c_[q[:, 0], -q[:, 1], 30 - q[:, 2]]; bd.flip_faces(inplace=True)
part(p, bd, BODY)
bs = load('nightstand_plinth_base.stl'); part(p, bs, BASE)
P = {'slab': tuple(slab_to_desk(np.array([[20.0, 74.0, -7.9]]))[0]), 'plinth': (40, -35, 18), 'cover': (1.5, -35, 11.3)}
cam = {'pos': [(-200, -300, 170), (0, 10, 50), (0, 0, 1)], 'zoom': 1.0}
res['hero'] = finish(p, 'hero', P, cam)

json.dump(res, open(os.path.join(RAW, 'points.json'), 'w'), indent=1)

# ---------------- annotated step images ----------------
# (render, [(point id, label offset, starts a new number)]): an entry that doesn't start a new number repeats the last
# one (several holes taking the same part). Numbers follow the keys in docs/assembly/README.md.
STEPS = [
 ('body', [('bins', (30, -40), 1), ('bins2', (30, -40), 0), ('bins3', (30, -40), 0)]),
 ('slab1', [('pcb', (0, -46), 1), ('usb', (25, -75), 1), ('p1', (55, 5), 1), ('sw', (-50, -30), 1),
            ('p4', (40, 30), 1), ('b3', (-46, 30), 1), ('b4', (46, 30), 0), ('b1', (-46, -30), 0),
            ('b2', (46, -30), 0), ('chan', (46, 34), 1)]),
 ('slab2', [('s1', (-40, 30), 1), ('s2', (40, 30), 0), ('s3', (-44, -30), 0), ('s4', (44, -30), 0),
            ('i1', (-44, 20), 1), ('i2', (44, 20), 0), ('tongue', (0, 60), 1), ('tabs', (-40, 40), 1),
            ('chan', (50, 20), 1)]),
 ('body', [('pass', (44, -30), 1), ('tscr', (-50, 30), 1), ('tscr2', (40, -40), 0)]),
 ('body', [('rec', (0, -40), 1), ('m2', (-50, 0), 1), ('slack', (0, -46), 1)]),
 ('body', [('sens', (50, -30), 1), ('pocket', (50, 30), 1), ('lead', (50, 0), 1)]),
 ('body', [('ball', (0, -46), 1), ('ballf', (-50, 20), 1)]),
 ('base', [('bscr', (44, 0), 1), ('bscr2', (-46, 0), 0), ('bscr3', (46, 0), 0), ('lug', (-46, -30), 1),
           ('tab', (50, -24), 1), ('frec', (46, 20), 1), ('feet', (46, 20), 0)]),
]
RED = (193, 18, 31)
FONT = ImageFont.truetype(os.path.join(REPO, 'assets', 'roboto_medium.ttf'), 28)

def annotate(src, dst, marks, pts):
    im = Image.open(os.path.join(RAW, src + '.png')).convert('RGB')
    d = ImageDraw.Draw(im)
    num = 0
    for pid, (ox, oy), new_num in marks:
        num += new_num
        x, y = pts[pid]
        lx, ly = x + ox * 1.6, y + oy * 1.6
        d.line([(x, y), (lx, ly)], fill=RED, width=3)
        d.ellipse([x - 6, y - 6, x + 6, y + 6], fill=RED)
        d.ellipse([lx - 25, ly - 25, lx + 25, ly + 25], fill=RED)
        d.text((lx, ly), str(num), fill='white', font=FONT, anchor='mm')
    im.save(os.path.join(OUT, dst + '.png'), optimize=True)

for i, (src, marks) in enumerate(STEPS, 1):
    annotate(src, f'step{i}', marks, res[src])
Image.open(os.path.join(RAW, 'hero.png')).convert('RGB').save(os.path.join(OUT, 'hero.png'), optimize=True)
print('wrote', OUT)
