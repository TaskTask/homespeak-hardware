# Copyright (c) 2026 TaskTask LLC
# SPDX-License-Identifier: MIT
"""Render the Flex fit study's images (docs/flex/img) from plinth_flex.py: shaded pyvista renders with feature edges,
capped sections, numbered callouts (render_voice.py's style and helpers, copied here so the voice renders stay as
they are).

    cd enclosure
    pip install pyvista pillow                     # on top of requirements.txt
    python render_flex.py [OUT_DIR]

If FLEX_STEP_DIR names a folder holding Seeed's reSpeaker_xvf3800_flex_linear.step and
reSpeaker_xvf3800_flex_Separate.step (wiki Resources; not committed, 39 MB), the boards are drawn from them, with
the parts Seeed's model leaves out (FPC connector, terminal block, XIAO) as boxes. Otherwise all boxes.
"""
import math
import os
import sys

import cadquery as cq
import numpy as np
import pyvista as pv
import vtk
from PIL import Image, ImageDraw, ImageFont

import plinth as pl
import plinth_flex as f
import plinth_voice as v
import respeaker_flex as fx

pv.OFF_SCREEN = True
HERE = os.path.dirname(os.path.abspath(__file__))
REPO = os.path.dirname(HERE)
OUT = sys.argv[1] if len(sys.argv) > 1 else os.path.join(REPO, "docs", "flex", "img")
SRC = os.path.join(HERE, "out", "flex")
RAW = os.path.join(SRC, "raw")
os.makedirs(OUT, exist_ok=True)
os.makedirs(RAW, exist_ok=True)
W, H = 1600, 1100
STEP_DIR = os.environ.get("FLEX_STEP_DIR")

BLACK = "#3a3d42"; BODY = "#8a8f96"; BASE = "#6f8fae"; BRASS = "#d4a63a"; STEEL = "#c9ced4"; PCB = "#2b2f33"
RSPK = "#1f2328"; FOAM = "#34373c"; XIAO = "#3b6fb6"; SENSOR = "#2f8f5f"; PORT = "#9a9a9a"; FPC = "#e0a43a"
COLORS = {"strip_pcb": "#202326", "strip_mics": STEEL, "strip_ic": "#111111", "strip_fpc": "#f2f2f2",
          "core_pcb": PCB, "core_cap1": "#c43c3c", "core_cap2": "#c43c3c", "core_jack": "#d8b23a",
          "core_usb": STEEL, "core_ph_usb": "#f2f2f2", "core_spk_jst": "#f2f2f2", "core_buttons": "#f2f2f2",
          "core_inductor": "#6b6f75", "core_ics": "#111111", "core_smd": "#3c4146", "core_fpc": "#f2f2f2",
          "core_terminal": "#2f9a4f", "core_terminal_tails": STEEL, "core_xiao": XIAO, "core_xiao_usb": STEEL,
          "spk_speaker": RSPK, "spk_cone": "#555a60", "gasket": FOAM, "fpc": FPC, "mute_switch": "#b9bec4",
          "sensor": SENSOR, "port": PORT, "feet": FOAM, "inserts": BRASS, "screws": STEEL}


def stl(name, shape):
    path = os.path.join(RAW, name + ".stl")
    cq.exporters.export(shape, path, tolerance=0.05, angularTolerance=0.15)
    return pv.read(path)


print("building ...")
with f.flex():
    BODY_CQ, BASE_CQ = f.body(), f.base()
    SLAB = f.slab_desk()
ST = f.standins()
MESH = {"body": stl("body", BODY_CQ), "base": stl("base", BASE_CQ), "bezel": stl("bezel", SLAB["bezel"]),
        "back": stl("back", SLAB["back"])}
for k, s_ in ST.items():
    MESH[k] = stl(k, s_)

STRIP = [k for k in ST if k.startswith("strip_")]
CORE = [k for k in ST if k.startswith("core_")]
if STEP_DIR:
    print("boards from Seeed's STEP ...")
    sp = cq.importers.importStep(os.path.join(STEP_DIR, "reSpeaker_xvf3800_flex_linear.step")).translate(
        (-112.02, 147.65, 0))
    cp = cq.importers.importStep(os.path.join(STEP_DIR, "reSpeaker_xvf3800_flex_Separate.step")).translate(
        (-80.25, 68.61, 0))
    MESH["strip_step"] = stl("strip_step", f.strip_to_desk(sp))
    # J6 (the 4-pin XIAO GPIO header) is in Seeed's model but not fitted on the board in their photos: leave it out
    j6 = f.core_to_desk(cq.Workplane("XY").box(3.6, 11.2, 14.0).translate((12.23, 0.71, 4.8)))
    MESH["core_step"] = stl("core_step", f.core_to_desk(cp).cut(j6))
    COLORS["strip_step"], COLORS["core_step"] = "#24282c", "#2c3136"
    STRIP = ["strip_step", "strip_fpc"]
    CORE = ["core_step", "core_fpc", "core_terminal", "core_xiao", "core_xiao_usb"]


def new():
    p = pv.Plotter(off_screen=True, window_size=(W, H), lighting="none")
    p.set_background("white")
    p.add_light(pv.Light(light_type="headlight", intensity=0.55))
    p.add_light(pv.Light(position=(1, 1, 2), focal_point=(0, 0, 0), light_type="camera light", intensity=0.55))
    p.add_light(pv.Light(position=(-1, 0.4, 0.6), focal_point=(0, 0, 0), light_type="camera light", intensity=0.25))
    return p


def part(p, m, color, edges=True, opacity=1.0):
    p.add_mesh(m, color=color, smooth_shading=False, specular=0.25, specular_power=20, ambient=0.18, diffuse=0.8,
               opacity=opacity)
    if edges and opacity > 0.5:
        fe = m.extract_feature_edges(feature_angle=35, boundary_edges=False, non_manifold_edges=False,
                                     manifold_edges=False)
        if fe.n_points:
            p.add_mesh(fe, color="#15171a", line_width=1.2)


def parts(p, names, keep=None):
    for n in names:
        m = MESH[n]
        if keep is not None:
            m = keep(m)
            if not m.n_points:
                continue
        part(p, m, COLORS[n], edges=n not in ("strip_step", "core_step", "fpc", "gasket"))


def clip(m, normal, origin):
    """Keep the side of the plane the normal points to, capped (closed meshes)."""
    b = m.bounds
    n = np.array(normal, float)
    corners = np.array([[x, y, z] for x in b[:2] for y in b[2:4] for z in b[4:]])
    side = (corners - np.array(origin)) @ n
    if side.min() >= 0:
        return m
    if side.max() <= 0:
        return pv.PolyData()
    try:
        c = m.clip_closed_surface(normal=normal, origin=origin)
        if c.n_points:
            return c
    except Exception:
        pass
    return m.clip(normal=[-x for x in normal], origin=origin)


def finish(p, name, pts, cam):
    p.camera_position = cam["pos"]
    if "zoom" in cam:
        p.camera.zoom(cam["zoom"])
    if cam.get("parallel"):
        p.enable_parallel_projection()
        p.camera.parallel_scale = cam["parallel"]
    try:
        p.enable_anti_aliasing("ssaa")
    except Exception:
        pass
    p.render()
    out = {}
    for k, xyz in pts.items():
        c = vtk.vtkCoordinate()
        c.SetCoordinateSystemToWorld()
        c.SetValue(*map(float, xyz))
        d = c.GetComputedDoubleDisplayValue(p.renderer)
        out[k] = [round(d[0], 1), round(H - d[1], 1)]
    p.screenshot(os.path.join(RAW, f"{name}.png"))
    p.close()
    return out


res = {}
INSIDE = STRIP + CORE + ["spk_speaker", "spk_cone", "gasket", "fpc", "mute_switch", "sensor", "port", "screws",
                         "inserts"]
mics = f.mic_xz()
_, yu, _ = f.xiao_mouth()
(cx0, cx1), (cy0, cy1) = f.core_xy()
zc_top = f.CORE_Z0 + fx.CORE_T

# 1. outside, front 3/4, with the slab
p = new()
part(p, MESH["bezel"], BLACK)
part(p, MESH["back"], "#55595f")
part(p, MESH["body"], BODY)
part(p, MESH["base"], BASE)
part(p, MESH["mute_switch"], COLORS["mute_switch"])
part(p, MESH["feet"], FOAM)
res["outside_front"] = finish(p, "outside_front", {}, {"pos": [(-230, -340, 190), (0, 10, 45), (0, 0, 1)],
                                                       "zoom": 1.05})

# 2. front face
p = new()
part(p, MESH["bezel"], BLACK)
part(p, MESH["back"], "#55595f")
part(p, MESH["body"], BODY)
part(p, MESH["base"], BASE)
P = {f"mic{i}": (x, pl.P_D0, z) for i, (x, z) in enumerate(mics)}
with f.flex():
    P["sens"] = (pl.SENS_WIN_X, pl.P_D0, pl.SENS_WIN_Z)
res["front"] = finish(p, "front", P, {"pos": [(-170, -300, 110), (0, -10, 25), (0, 0, 1)], "zoom": 1.45})

# 3. cut-away from behind: the top off down to just over the board, the back wall cut down past the switch
with f.flex():
    cut = (BODY_CQ.cut(pl._box(-70, 70, -70, 70, 36.0, 60)).cut(pl._box(-70, 70, 50.0, 70, 22.0, 60))
           .cut(pl._box(-70, 70, f.BAND_Y1 - 0.01, -1.0, 20.0, 60)))
MESH["body_cut"] = stl("body_cut", cut)
p = new()
part(p, MESH["body_cut"], BODY)
part(p, MESH["base"], BASE)
parts(p, INSIDE)
P = {"strip": (30.0, f.Y_STRIP + fx.STRIP_T, f.STRIP_ZC + 5.5), "core": (-5.0, 30.0, zc_top),
     "xiao": (cx0 + 10.0, yu, zc_top + 3.0),
     "spk": (40.0, 30.0, v.Z_SPK_TOP), "fpc": (f.CORE_XC + 4, -0.5, 22.0),
     "term": f.core_pt(18.0, 22.0, fx.CORE_T + 8.5), "jack": f.core_pt(22.5, -27.0, 6.0),
     "sw": (f.SW_X, v.CAV_Y1 - 4, v.SW_Z + 6), "rear": (pl.PORT_X, pl.P_D1, pl.PORT_ZC)}
res["fit_cut"] = finish(p, "fit_cut", P, {"pos": [(200, 260, 260), (0, 5, 15), (0, 0, 1)], "zoom": 1.3})

# 4. x-ray from the front: the body ghosted
p = new()
part(p, MESH["body"], BODY, opacity=0.2)
part(p, MESH["base"], BASE)
parts(p, INSIDE)
P = {"mic0": (mics[0][0], f.Y_STRIP, mics[0][1]), "mic3": (mics[3][0], f.Y_STRIP, mics[3][1]),
     "fpc": (0.0, -29.5, 19.0), "chan": (0.0, -15.0, 15.75), "core": (-30.0, cy0, zc_top),
     "spk": (f.SPK_X, f.SPK_Y - 24.8, 14.0), "sens": (f.SENS_X, -28.0, 14.0)}
res["fit_xray"] = finish(p, "fit_xray", P, {"pos": [(-200, -290, 200), (0, 5, 16), (0, 0, 1)], "zoom": 1.3})


# 5. sections seen from the right
def section(name, xs, pts, zoom=62):
    p = new()
    keep = lambda m: clip(m, (-1, 0, 0), (xs, 0, 0))          # keep x < xs, seen from +x
    for k, c in (("body", BODY), ("base", BASE), ("back", "#55595f"), ("bezel", BLACK)):
        m = keep(MESH[k])
        if m.n_points:
            part(p, m, c)
    parts(p, INSIDE, keep)
    res[name] = finish(p, name, pts, {"pos": [(320, 5, 30), (0, 5, 30), (0, 0, 1)], "parallel": zoom})


xs = 1.0
section("section_fpc", xs, {"mic": (xs, f.Y_STRIP, f.STRIP_ZC + 4), "fpc": (xs, -29.9, 20.0),
                            "chan": (xs, -15.0, (f.FPC_CHAN[4] + f.FPC_CHAN[5]) / 2), "riser": (xs, 0.0, 22.0),
                            "core": (xs, 20.0, zc_top), "slot": (xs, -10.0, 33.0), "jack": (xs, 54.0, 30.0)})
xs = 12.0
section("section_stack", xs, {"core": (xs, 30.0, zc_top), "spk": (xs, 25.0, 14.0), "boss": (xs, 6.4, 33.0),
                              "grille": (xs, 22.0, 0.8), "gap": (xs, 40.0, v.Z_SPK_TOP + 1.2),
                              "ceil": (xs, 45.0, f.Z_CEIL)})

# 6. plan x-ray from above, with the Lite plinth's 108 outline
p = new()
part(p, MESH["body"], BODY, opacity=0.18)
parts(p, INSIDE)
o = pv.Rectangle([[-54, -35, 40.5], [54, -35, 40.5], [54, 58, 40.5]])
p.add_mesh(o.extract_feature_edges(boundary_edges=True), color="#c1121f", line_width=3)
P = {"strip": (40.0, f.Y_STRIP, 45), "core": (-30.0, 30.0, 45), "spk": (f.SPK_X, 40.0, 30),
     "fpc": (f.CORE_XC, 0.0, 45), "xiao": (cx0 + 8, yu, 45), "sw": (f.SW_X, 50.0, 30), "old": (54.0, 10.0, 40.5)}
res["plan"] = finish(p, "plan", P, {"pos": [(0, 11, 400), (0, 11, 0), (0, 1, 0)], "parallel": 66})

# ---------------- callouts ----------------
CALLOUTS = [
    ("front", "flex_front", [("mic0", (-30, 50), 1), ("mic1", (0, 50), 0), ("mic2", (0, 50), 0),
                             ("mic3", (30, 50), 0), ("sens", (-40, 45), 1)]),
    ("fit_cut", "flex_fit_cut", [("strip", (40, -45), 1), ("core", (-40, -45), 1), ("xiao", (-45, -35), 1),
                                 ("spk", (45, -30), 1), ("fpc", (-45, -40), 1),
                                 ("term", (30, -50), 1), ("jack", (45, 35), 1), ("sw", (45, 35), 1),
                                 ("rear", (-40, 40), 1)]),
    ("fit_xray", "flex_fit_xray", [("mic0", (-35, -45), 1), ("mic3", (40, -45), 0), ("fpc", (-45, 40), 1),
                                   ("chan", (40, 40), 1), ("core", (-45, -40), 1), ("spk", (45, -35), 1),
                                   ("sens", (-45, 40), 1)]),
    ("section_fpc", "flex_section_fpc", [("mic", (-45, -30), 1), ("fpc", (-45, 35), 1), ("chan", (-40, 40), 1),
                                         ("riser", (35, 45), 1), ("core", (40, -45), 1), ("slot", (-30, -50), 1),
                                         ("jack", (45, 20), 1)]),
    ("section_stack", "flex_section_stack", [("core", (-40, -45), 1), ("spk", (40, 30), 1), ("boss", (-40, -40), 1),
                                             ("grille", (40, 40), 1), ("gap", (45, -35), 1),
                                             ("ceil", (40, -40), 1)]),
    ("plan", "flex_plan", [("strip", (40, 45), 1), ("core", (-45, -40), 1), ("xiao", (-45, 40), 1),
                           ("fpc", (40, 40), 1), ("spk", (45, -40), 1), ("sw", (-40, -40), 1),
                           ("old", (50, 30), 1)]),
]
RED_RGB = (193, 18, 31)
FONT = ImageFont.truetype(os.path.join(REPO, "assets", "roboto_medium.ttf"), 28)


def annotate(src, dst, marks, pts):
    im = Image.open(os.path.join(RAW, src + ".png")).convert("RGB")
    d = ImageDraw.Draw(im)
    num = 0
    anchors = [pts[pid] for pid, _, _ in marks]
    labels = [[x + ox * 1.6, y + oy * 1.6] for (x, y), (_, (ox, oy), _) in zip(anchors, marks)]
    for _ in range(300):                       # push labels off each other and off every anchor
        moved = False
        for i, li in enumerate(labels):
            for j, q in enumerate(labels + anchors):
                if j == i:
                    continue
                need = 58.0 if j < len(labels) else 34.0
                dx, dy = li[0] - q[0], li[1] - q[1]
                dist = math.hypot(dx, dy)
                if dist < need:
                    if dist < 1e-6:
                        dx, dy, dist = 1.0, 0.3, 1.04
                    k = (need - dist) / dist * (0.5 if j < len(labels) else 1.0)
                    li[0] += dx * k
                    li[1] += dy * k
                    moved = True
            li[0] = min(max(li[0], 30), W - 30)
            li[1] = min(max(li[1], 30), H - 30)
        if not moved:
            break
    for (pid, _, new_num), (x, y), (lx, ly) in zip(marks, anchors, labels):
        num += new_num
        d.line([(x, y), (lx, ly)], fill=RED_RGB, width=3)
        d.ellipse([x - 6, y - 6, x + 6, y + 6], fill=RED_RGB)
        d.ellipse([lx - 25, ly - 25, lx + 25, ly + 25], fill=RED_RGB)
        d.text((lx, ly), str(num), fill="white", font=FONT, anchor="mm")
    im.save(os.path.join(OUT, dst + ".png"), optimize=True)


for src, dst, marks in CALLOUTS:
    annotate(src, dst, marks, res[src])
Image.open(os.path.join(RAW, "outside_front.png")).convert("RGB").save(os.path.join(OUT, "flex_outside_front.png"),
                                                                     optimize=True)
print("wrote", OUT)
