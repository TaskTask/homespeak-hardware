# Copyright (c) 2026 TaskTask LLC
# SPDX-License-Identifier: MIT
"""Parts-family pictures (docs/parts-family/img): the shared slab-to-plinth joint J1 and every display/plinth
combination, shaded pyvista renders of the real CadQuery parts (family.py) with feature edges and numbered callouts
(the style of render_flex.py), plus a dimensioned drawing of the joint cut from the same solids (matplotlib).
The small plinth is drawn with its optional access-hole base (nightstand_plinth_base_access.stl); the parts diagrams
are render_parts.py's.

    cd enclosure
    pip install pyvista pillow matplotlib          # on top of requirements.txt
    python render_family.py [OUT_DIR]
"""
import contextlib
import math
import os
import sys

import cadquery as cq
import numpy as np
import pyvista as pv
import vtk
from PIL import Image, ImageDraw, ImageFont

import board as b
import family as fam
import hardware as hw
import joint as j
import plinth as pl
import plinth_flex as f
import plinth_voice as v
import slab as s
import slab7 as s7

pv.OFF_SCREEN = True
HERE = os.path.dirname(os.path.abspath(__file__))
REPO = os.path.dirname(HERE)
OUT = sys.argv[1] if len(sys.argv) > 1 else os.path.join(REPO, "docs", "parts-family", "img")
RAW = os.path.join(HERE, "out", "family", "raw")
os.makedirs(OUT, exist_ok=True)
os.makedirs(RAW, exist_ok=True)
W, H = 1600, 1100

BLACK = "#3a3d42"; BACKC = "#55595f"; BODY = "#8a8f96"; BASE = "#6f8fae"; BRASS = "#d4a63a"; STEEL = "#9aa3ad"
GLASS = "#1b2430"; HILITE = "#c1121f"; DRIVER = "#2a9d8f"

SEAT_W = j.SEAT_W_MIN                # the 4.3-inch slab's flat bottom edge: the narrowest seat band in the family
ACCESS_D = j.ACCESS_D                # access hole through the base on each tongue-screw axis


# ---------------------------------------------------------------- geometry
def dp(pt):
    """plinth.to_desk_pt as a numpy array."""
    q = pl.to_desk_pt(pt)
    return np.array([q.x, q.y, q.z])


def screw_axes():
    """(tongue bottom-face point, counterbore-floor point, unit direction down the screw) for both screws."""
    out = []
    for st, d in pl._screw_axes():
        cb = st + d * (pl.SCREW_L - pl.BITE)
        out.append(tuple(np.array([q.x, q.y, q.z]) for q in (st, cb, d)))
    return out


def plinth_set(kind):
    """Context for one plinth: small (the printed one), medium (ReSpeaker Lite), full (Flex)."""
    return fam.plinth(kind)


def build_plinth(kind):
    pp = fam.build_plinth(kind, access=True) if kind == "small" else fam.build_plinth(kind)
    with plinth_set(kind):
        axes = screw_axes()
        top = pl.P_H
    return pp["plinth"], pp["base"], axes, top


def build_slab(kind, plinth_kind):
    sl = fam.build_display(kind)
    with plinth_set(plinth_kind):
        return {k: pl.to_desk(sl[k]) for k in ("bezel", "back")}


def glass_quad(kind, plinth_kind):
    """A thin dark plate over the bezel opening, so the slab reads as a screen."""
    with plinth_set(plinth_kind):
        if kind == "4.3":
            cx, cy, w, h = b.lit_rect()
            z = b.Z_GLASS + 0.2
            plate = s._box(cx - w / 2, cx + w / 2, cy - h / 2, cy + h / 2, z, z + 0.3)
        else:
            plate = s7.glass()
        return pl.to_desk(plate)


MESH_CACHE = {}


def stl(name, shape):
    if name in MESH_CACHE:
        return MESH_CACHE[name]
    path = os.path.join(RAW, name + ".stl")
    if not any(v.Volume() > 1e-6 for v in shape.solids().vals()):
        MESH_CACHE[name] = pv.PolyData()
        return MESH_CACHE[name]
    cq.exporters.export(shape, path, tolerance=0.05, angularTolerance=0.15)
    MESH_CACHE[name] = pv.read(path)
    return MESH_CACHE[name]


def cyl(c, dvec, r, h):
    dvec = np.array(dvec, float) / np.linalg.norm(dvec)
    return pv.Cylinder(center=np.array(c) + dvec * h / 2, direction=dvec, radius=r, height=h, resolution=40)


def insert_mesh(st, d):
    """A 5 x 6 heat-set insert, flush with the tongue's bottom face, running up into the tongue (-d)."""
    return cyl(np.array(st), -np.array(d), hw.INSERT_OD / 2, hw.INSERT_LEN)


def screw_mesh(cb, d, L=pl.SCREW_L, shift=0.0):
    """Button head on the counterbore floor (cb), shank up into the tongue (-d). shift moves it out along +d."""
    cb = np.array(cb) + np.array(d) * shift
    d = np.array(d)
    head = cyl(cb, d, hw.BH_HEAD_D / 2, hw.BH_HEAD_H)
    shank = cyl(cb, -d, 1.5, L)
    return head.merge(shank)


# ---------------------------------------------------------------- pyvista helpers (render_flex.py style)
def new():
    p = pv.Plotter(off_screen=True, window_size=(W, H), lighting="none")
    p.set_background("white")
    p.add_light(pv.Light(light_type="headlight", intensity=0.55))
    p.add_light(pv.Light(position=(1, 1, 2), focal_point=(0, 0, 0), light_type="camera light", intensity=0.55))
    p.add_light(pv.Light(position=(-1, 0.4, 0.6), focal_point=(0, 0, 0), light_type="camera light", intensity=0.25))
    return p


def part(p, m, color, edges=True, opacity=1.0):
    if not m.n_points:
        return
    p.add_mesh(m, color=color, smooth_shading=False, specular=0.25, specular_power=20, ambient=0.18, diffuse=0.8,
               opacity=opacity)
    if edges and opacity > 0.5:
        fe = m.extract_feature_edges(feature_angle=35, boundary_edges=False, non_manifold_edges=False,
                                     manifold_edges=False)
        if fe.n_points:
            p.add_mesh(fe, color="#15171a", line_width=1.2)


def clip(m, normal, origin):
    """Keep the side of the plane the normal points to, capped (closed meshes)."""
    bb = m.bounds
    n = np.array(normal, float)
    corners = np.array([[x, y, z] for x in bb[:2] for y in bb[2:4] for z in bb[4:]])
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


RED_RGB = (193, 18, 31)
FONT = ImageFont.truetype(os.path.join(REPO, "assets", "roboto_medium.ttf"), 28)
FONT_T = ImageFont.truetype(os.path.join(REPO, "assets", "roboto_medium.ttf"), 34)


def annotate(src, dst, marks, pts, title=None, title_xy=None):
    im = Image.open(os.path.join(RAW, src + ".png")).convert("RGB")
    d = ImageDraw.Draw(im)
    anchors = [pts[pid] for pid, _ in marks]
    labels = [[x + ox * 1.6, y + oy * 1.6] for (x, y), (_, (ox, oy)) in zip(anchors, marks)]
    for _ in range(300):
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
    for num, ((x, y), (lx, ly)) in enumerate(zip(anchors, labels), 1):
        d.line([(x, y), (lx, ly)], fill=RED_RGB, width=3)
        d.ellipse([x - 6, y - 6, x + 6, y + 6], fill=RED_RGB)
        d.ellipse([lx - 25, ly - 25, lx + 25, ly + 25], fill=RED_RGB)
        d.text((lx, ly), str(num), fill="white", font=FONT, anchor="mm")
    if title:
        d.text(title_xy or (40, H - 70), title, fill=(30, 30, 30), font=FONT_T)
    im.save(os.path.join(OUT, dst + ".png"), optimize=True)


# ---------------------------------------------------------------- build
print("building parts ...")
PL = {k: build_plinth(k) for k in ("small", "medium", "full")}
SL = {(sk, pk): build_slab(sk, pk) for sk in fam.DISPLAYS for pk in fam.PLINTHS}
M = {}
for k, (body, base, _, _) in PL.items():
    M[f"{k}_body"], M[f"{k}_base"] = stl(f"{k}_body", body), stl(f"{k}_base", base)
for (sk, pk), parts in SL.items():
    for n, sh in parts.items():
        M[f"{sk}_{pk}_{n}"] = stl(f"{sk}_{pk}_{n}", sh)
    M[f"{sk}_{pk}_glass"] = stl(f"{sk}_{pk}_glass", glass_quad(sk, pk))

res = {}

# ---------------------------------------------------------------- 1. the joint, exploded (small plinth, 4.3 back)
def tint(hexc, k=0.35):
    """A lighter shade, for the faces the section cuts."""
    r, g, bl = (int(hexc[i:i + 2], 16) for i in (1, 3, 5))
    return "#%02x%02x%02x" % tuple(int(c + (255 - c) * k) for c in (r, g, bl))


def cq_cyl(p0, d, r, h):
    return cq.Workplane(obj=cq.Solid.makeCylinder(r, h, cq.Vector(*p0), cq.Vector(*d)))


def cq_insert(st, d):
    return cq_cyl(st, -d, hw.INSERT_OD / 2, hw.INSERT_LEN).cut(cq_cyl(st - d, -d, 1.25, hw.INSERT_LEN + 2))


def cq_screw(cb, d, shift=0.0):
    c = cb + d * shift
    return cq_cyl(c, d, hw.BH_HEAD_D / 2, hw.BH_HEAD_H).union(cq_cyl(c + d * 0.01, -d, 1.5, pl.SCREW_L))


_, _, AX, TOP = PL["small"]
d0 = AX[0][2]
up = -d0                                     # up the slab
E = 75.0                                     # explode distance for the slab, up along it
p = new()
part(p, M["small_body"], BODY)
part(p, M["small_base"], BASE)
part(p, M["4.3_small_back"].translate(tuple(up * E), inplace=False), BACKC)
sb0, sb1 = dp((b.CX, s.OY0, s.Z_BO)), dp((b.CX, s.OY0, s.Z_F))         # the seat floor, back and front
tf = dp((b.CX, s.TONGUE_Y0 + 6, s.TONGUE_Z0 - pl.SLOT_CLR))            # the slot's front wall
pm = dp(((s.CHAN_X0 + s.CHAN_X1) / 2, s.TONGUE_Y0, (s.TONGUE_Z0 + s.TONGUE_Z1) / 2))
P = {"tongue": dp((b.CX - 20, s.TONGUE_Y0 + 4, s.TONGUE_Z1)) + up * E,
     "slot": np.array([15.0, tf[1], tf[2]]),
     "passage": np.array([pm[0], pm[1], pm[2]]),
     "seat": np.array([40.0, (sb0[1] + sb1[1]) / 2, (sb0[2] + sb1[2]) / 2])}
res["joint_exploded"] = finish(p, "joint_exploded", P, {"pos": [(-210, 290, 330), (0, 5, 45), (0, 0, 1)],
                                                         "zoom": 1.0})
annotate("joint_exploded", "joint_exploded",
         [("tongue", (45, -35)), ("slot", (40, 35)), ("passage", (45, 30)), ("seat", (-45, 25))],
         res["joint_exploded"])

# the tongue's end face from below and in front: inserts, open cable channel, seat band
p = new()
part(p, M["4.3_small_back"], "#80868e")
part(p, M["4.3_small_bezel"], "#5b6067")
for i, (st, cb, d) in enumerate(AX):
    part(p, stl(f"insf{i}", cq_insert(st + d * 0.3, d)), BRASS)
P = {"insert": AX[1][0], "chan": dp(((s.CHAN_X0 + s.CHAN_X1) / 2, s.TONGUE_Y0, -4.0)),
     "end": dp((b.CX + 12, s.TONGUE_Y0, -2.0)), "seatband": dp((b.CX - 52, s.OY0, 0.0))}
res["tongue_end"] = finish(p, "tongue_end", P, {"pos": [(-110, -260, -60), (0, -8, 22), (0, 0, 1)], "zoom": 1.45})
annotate("tongue_end", "joint_tongue", [("insert", (40, 40)), ("chan", (-40, 40)), ("end", (40, 45)),
                                        ("seatband", (-40, -40))], res["tongue_end"])


# ---------------------------------------------------------------- 2. sections through a screw, small and full plinth
def joint_section(kind, name, title):
    body, base, axes, top = PL[kind]
    sk = "4.3"
    slab = SL.get((sk, kind)) or build_slab(sk, kind)
    st, cb, d = axes[0]
    xs = st[0]
    keep = pl._box(-200, xs, -200, 200, -100, top + 40)        # x < xs, and the slab cut off 40 above the top
    p = new()
    for k, shape, c in (("body", body, BODY), ("base", base, BASE), ("back", slab["back"], BACKC),
                        ("bezel", slab["bezel"], BLACK), ("ins", cq_insert(st, d), BRASS),
                        ("scr", cq_screw(cb, d), STEEL)):
        part(p, stl(f"sec_{kind}_{k}", shape.intersect(keep)), c)
        cap = shape.intersect(pl._box(xs - 0.05, xs + 0.02, -200, 200, -100, top + 40))
        if cap.vals():
            part(p, stl(f"cap_{kind}_{k}", cap.translate((0.08, 0, 0))), tint(c), edges=False)
    key = cq_cyl(cb + d * hw.BH_HEAD_H, d, 1.0, 45.0)
    part(p, stl(f"sec_{kind}_key", key), DRIVER, edges=False)
    q = pl.desk_dir((0, 0, 1))
    n = np.array([q.x, q.y, q.z])                               # toward the slab's back face
    P = {"tongue": st - d * 7.5 + n * 4.2,
         "insert": st - d * 3.0 + n * 2.2,
         "screw": cb - d * 1.5,
         "cbore": cb + d * 0.3,
         "key": cb + d * ((cb[2] + 8.0) / d[2] * -1),
         "access": (xs, cb[1] - cb[2] * math.tan(math.radians(b.TILT)), 1.0),
         "seat": (xs, -15.0, top - 1.0)}
    zc = top * 0.55
    res[name] = finish(p, name, P, {"pos": [(320, -12, zc), (0.05 + xs, -12, zc), (0, 0, 1)], "parallel": 27})
    annotate(name, "joint_" + name,
             [("tongue", (-40, -45)), ("insert", (45, -40)), ("screw", (45, -20)), ("cbore", (45, 25)),
              ("key", (45, 30)), ("access", (-45, 35)), ("seat", (-40, -45))], res[name], title=title,
             title_xy=(40, 36))


joint_section("small", "section_small", "Small plinth (30 tall): section through the right-hand joint screw")
joint_section("full", "section_full", "Full plinth (40 tall): the same joint, 10 mm higher")


# ---------------------------------------------------------------- 3. underside: where the hex key goes in
for kind in ("small", "full"):
    body, base, axes, top = PL[kind]
    p = new()
    part(p, M[f"{kind}_body"], BODY)
    part(p, M[f"{kind}_base"], BASE)
    P = {}
    for i, (st, cb, d) in enumerate(axes):
        P[f"a{i}"] = (cb[0], cb[1] - cb[2] * math.tan(math.radians(b.TILT)), 0.0)
        part(p, cyl(np.array(cb) + np.array(d) * hw.BH_HEAD_H, d, 1.0, 60.0), DRIVER, edges=False)
    res[f"under_{kind}"] = finish(p, f"under_{kind}", P, {"pos": [(-150, -260, -230), (0, 10, 10), (0, 0, 1)],
                                                          "zoom": 1.3})
    annotate(f"under_{kind}", f"joint_underside_{kind}", [("a0", (45, 40)), ("a1", (-45, 40))], res[f"under_{kind}"])


# ---------------------------------------------------------------- 4. combinations
COMBOS = [("4.3", "small", "4.3 on the small plinth (as printed)"),
          ("4.3", "medium", "4.3 on the medium plinth (ReSpeaker Lite)"),
          ("4.3", "full", "4.3 on the full plinth (Flex)"),
          ("7b", "small", "7B on the small plinth"),
          ("7b", "medium", "7B on the medium plinth"),
          ("7b", "full", "7B on the full plinth (Flex)")]
tiles = []
for sk, pk, title in COMBOS:
    p = new()
    part(p, M[f"{sk}_{pk}_bezel"], BLACK)
    part(p, M[f"{sk}_{pk}_back"], BACKC)
    part(p, M[f"{sk}_{pk}_glass"], GLASS, edges=False)
    part(p, M[f"{pk}_body"], BODY)
    part(p, M[f"{pk}_base"], BASE)
    name = f"combo_{sk}_{pk}".replace(".", "")
    zoom = 1.25 if sk == "4.3" else 1.0
    finish(p, name, {}, {"pos": [(-260, -380, 200), (0, 10, 60 if sk == "7b" else 45), (0, 0, 1)], "zoom": zoom})
    im = Image.open(os.path.join(RAW, name + ".png")).convert("RGB")
    ImageDraw.Draw(im).text((40, 36), title, fill=(30, 30, 30), font=FONT_T)
    im.save(os.path.join(OUT, name + ".png"), optimize=True)
    tiles.append(im)
grid = Image.new("RGB", (3 * W // 2, H), "white")
for i, im in enumerate(tiles):
    grid.paste(im.resize((W // 2, H // 2), Image.LANCZOS), ((i % 3) * W // 2, (i // 3) * H // 2))
grid.save(os.path.join(OUT, "combos.png"), optimize=True)

# 7B on the full plinth from behind: the seat band and the joint's back face
p = new()
part(p, M["7b_full_bezel"], BLACK)
part(p, M["7b_full_back"], BACKC)
part(p, M["7b_full_glass"], GLASS, edges=False)
part(p, M["full_body"], BODY)
part(p, M["full_base"], BASE)
with f.flex():
    f0, f1 = dp((b.CX, s.OY0, s.Z_BO)), dp((b.CX, s.OY0, s.Z_F))
    P = {"foot": np.array([70.0, (f0[1] + f1[1]) / 2, (f0[2] + f1[2]) / 2 + 0.3]),
         "plinth": np.array([f.P_W / 2, -20.0, pl.P_H - 8])}
res["combo_back"] = finish(p, "combo_back", P, {"pos": [(300, -230, 80), (40, -5, 45), (0, 0, 1)], "zoom": 1.5})
annotate("combo_back", "combo_7b_seat", [("foot", (45, -40)), ("plinth", (45, 35))], res["combo_back"],
         title="7B on the full plinth (116): the foot runs the whole bottom edge")


# ---------------------------------------------------------------- 5. dimensioned drawing (matplotlib)
def section_faces(shape, x):
    """The faces a plane X = x cuts from a solid: (triangles as (y, z) arrays, edges as (y, z) polylines)."""
    sl = shape.intersect(cq.Workplane("XY").box(0.02, 400, 400).translate((x + 0.01, 0, 0)))
    tris, edges = [], []
    for face in sl.faces().vals():
        n = face.normalAt()
        if n.x < 0.99:
            continue
        vs, ts = face.tessellate(0.02, 0.1)
        pts = np.array([(q.y, q.z) for q in vs])
        tris += [pts[list(tr)] for tr in ts]
        for e in face.Edges():
            k = 24 if e.geomType() != "LINE" else 2
            edges.append(np.array([(q.y, q.z) for q in e.positions(np.linspace(0, 1, k))]))
    return tris, edges


print("drawing ...")
import matplotlib
matplotlib.use("Agg")
import matplotlib.pyplot as plt
from matplotlib.collections import PolyCollection
from matplotlib.patches import Polygon

body, base, axes, top = PL["small"]
st, cb, d = axes[0]
xs = st[0]
fig, ax = plt.subplots(figsize=(13, 9.5), dpi=130)
for shape, col in ((body, "#c9ccd1"), (base, "#b7c8da"), (SL[("4.3", "small")]["back"], "#9aa0a8"),
                   (SL[("4.3", "small")]["bezel"], "#6a6f76")):
    tris, edges = section_faces(shape, xs)
    ax.add_collection(PolyCollection(tris, facecolors=col, edgecolors=col, linewidths=0.3))
    for e in edges:
        ax.plot(e[:, 0], e[:, 1], color="#222", lw=0.8)
# insert, screw, key as outlines along the axis
t = math.radians(b.TILT)
dd = np.array([d[1], d[2]])
nn = np.array([-dd[1], dd[0]])


def axrect(p0, along, half, col, alpha=1.0, ls="-"):
    p0 = np.array(p0)
    p1 = p0 + dd * along
    poly = [p0 + nn * half, p1 + nn * half, p1 - nn * half, p0 - nn * half]
    ax.add_patch(Polygon(poly, closed=True, facecolor=col, edgecolor="#222", lw=0.8, alpha=alpha, ls=ls))


S0 = np.array([st[1], st[2]])
C0 = np.array([cb[1], cb[2]])
axrect(S0, -hw.INSERT_LEN, hw.INSERT_OD / 2, "#e2b84f")
axrect(C0, -pl.SCREW_L, 1.5, "#d9dde2")
axrect(C0, hw.BH_HEAD_H, hw.BH_HEAD_D / 2, "#d9dde2")
axrect(C0 + dd * hw.BH_HEAD_H, 40, 1.0, DRIVER, alpha=0.35, ls="--")


def dim(p0, p1, text, off=(0, 0), side=1, fs=9):
    p0, p1 = np.array(p0, float), np.array(p1, float)
    ax.annotate("", xy=p1, xytext=p0, arrowprops=dict(arrowstyle="<|-|>", lw=0.8, color="#c1121f",
                                                      shrinkA=0, shrinkB=0, mutation_scale=8))
    m = (p0 + p1) / 2 + np.array(off)
    ax.text(m[0], m[1], text, fontsize=fs, color="#c1121f", ha="center", va="center",
            bbox=dict(fc="white", ec="none", pad=0.6))


def note(xy, text, txy, fs=9):
    ax.annotate(text, xy=xy, xytext=txy, fontsize=fs, color="#111",
                arrowprops=dict(arrowstyle="-", lw=0.6, color="#555"), ha="left", va="center")


# key points (desk Y, Z), from the model
bf = pl.to_desk_pt((xs, s.OY0, s.Z_BO))           # slab back-bottom edge
ff = pl.to_desk_pt((xs, s.OY0, s.Z_F))            # slab front-bottom edge
tb0 = pl.to_desk_pt((xs, s.TONGUE_Y0, s.TONGUE_Z1))   # tongue bottom, back corner
tb1 = pl.to_desk_pt((xs, s.TONGUE_Y0, s.TONGUE_Z0))   # tongue bottom, front corner
ac = (cb[1] - cb[2] * math.tan(t), 0.0)
ax.plot([bf.y, bf.y + 30 * math.cos(t) * 0 + 30 * math.sin(t)], [bf.z, bf.z + 30 * math.cos(t)], ls="-.", lw=0.6,
        color="#555")
dim((tb0.y, tb0.z), (bf.y, bf.z), "tongue 10.0\n(below seat)", off=(9, -1))
dim((tb1.y, tb1.z), (tb0.y, tb0.z), "12.0", off=(1.5, -2.5))
dim((ff.y, ff.z), (bf.y, bf.z), "seat 14.9", off=(-1, 3.2))
dim((ff.y - 6, top), (ff.y - 6, ff.z), f"{top - ff.z:.1f}", off=(-3.5, 0))
ax.plot([ff.y - 9, -30], [top, top], lw=0.6, color="#555", ls=":")
dim((C0 + nn * 4.8)[:2], (S0 + nn * 4.8)[:2], "5.0", off=(3.2, 0))
dim((C0[0] - 9, C0[1]), (C0[0] - 9, top), f"{top - cb[2]:.1f}\nbelow\nthe top", off=(-4.5, 0))
dim((pl.P_D0, -4.5), (ac[0], -4.5), f"{ac[0] - pl.P_D0:.1f}", off=(0, -1.6))
ax.text(-48, 47, "Joint J1: section through a tongue screw (X = 27), small plinth\n"
        "dimensions in mm; tilt 20 deg; every plinth: the same joint, measured down from its top face",
        fontsize=11, va="top")
note((tb0.y - 2, tb0.z + 3), "slot: tongue + 0.2 a side, floor 0.2 under the tongue", (8, 40))
note((S0[0] - 1.5, S0[1] + 3.5), "M3 insert 5 OD x 6: hole 4.6 x 6.5, tip relief 3.2 x 2.5", (8, 36))
note((C0[0] + 1, C0[1] + 0.5), "M3 x 12 button head (ISO 7380); counterbore 6.5, flat floor", (8, 32))
note((ac[0] + 2.0, 2.0), f"{ACCESS_D:.0f} mm access hole in the base on the screw axis (new bases)", (8, 3))
note((C0[0] + dd[0] * 16, C0[1] + dd[1] * 16), "2 mm hex key along the axis (driver line, kept 6.4 clear)", (8, 12))
note((ff.y + 2, top - 1.5), "seat: slab bottom edge sinks into a cut across the full plinth width", (-48, 38))
ax.set_xlim(-50, 45)
ax.set_ylim(-8, 48)
ax.set_aspect("equal")
ax.set_xlabel("Y (back from the plinth's centre), mm")
ax.set_ylabel("Z (up from the desk), mm")
ax.grid(alpha=0.2)
fig.tight_layout()
fig.savefig(os.path.join(OUT, "joint_drawing_section.png"))
plt.close(fig)

# front view of the tongue (seen from behind the slab, looking down the slab), with the plinth's slot and passage
fig, ax = plt.subplots(figsize=(13, 5.2), dpi=130)
cx = b.CX
X = lambda bx: -(bx - cx)                       # board x -> desk X
tw = s.TONGUE_X1 - s.TONGUE_X0
ax.add_patch(Polygon([(-tw / 2, 0), (tw / 2, 0), (tw / 2, 12), (-tw / 2, 12)], closed=True, fc="#9aa0a8",
                     ec="#222", lw=0.8))
c0, c1 = sorted((X(s.CHAN_X0), X(s.CHAN_X1)))
cz0, cz1 = s.Z_BO - s.CHAN_Z1, s.Z_BO - s.TONGUE_Z0     # from the back face: 5.8 .. 12 (open to the front)
ax.add_patch(Polygon([(c0, cz0), (c1, cz0), (c1, 12), (c0, 12)], closed=True, fc="white", ec="#222", lw=0.8))
for ix in s.INSERT_X:
    ax.add_patch(plt.Circle((X(ix), s.Z_BO - s.INSERT_Z), hw.INSERT_HOLE_D / 2, fc="#e2b84f", ec="#222", lw=0.8))
sw = tw + 2 * pl.SLOT_CLR
ax.add_patch(Polygon([(-sw / 2, -pl.SLOT_CLR), (sw / 2, -pl.SLOT_CLR), (sw / 2, 12 + pl.SLOT_CLR),
                      (-sw / 2, 12 + pl.SLOT_CLR)], closed=True, fill=False, ec="#c1121f", lw=0.8, ls="--"))
p0, p1 = c0 - pl.PASS_CLR, c1 + pl.PASS_CLR
ax.add_patch(Polygon([(p0, -pl.SLOT_CLR), (p1, -pl.SLOT_CLR), (p1, 12 + pl.SLOT_CLR), (p0, 12 + pl.SLOT_CLR)],
                     closed=True, fill=False, ec="#2a9d8f", lw=1.0, ls=":"))
dim((-tw / 2, -4), (tw / 2, -4), f"tongue {tw:.2f} (slot {sw:.2f})", off=(0, -1.8))
dim((-27, 16), (27, 16), "inserts 54.0 apart (X = -27 / +27, centred)", off=(0, 1.8))
dim((c0, 20), (c1, 20), f"channel {c1 - c0:.1f} (passage {p1 - p0:.1f})", off=(0, 1.8))
dim((tw / 2 + 4, 0), (tw / 2 + 4, 12), "12.0", off=(3.5, 0))
dim((tw / 2 + 10, 0), (tw / 2 + 10, s.Z_BO - s.INSERT_Z), "6.0", off=(3.5, 0))
dim((c1 + 2, cz0), (c1 + 2, 12), f"{12 - cz0:.1f}", off=(3, 0))
ax.text(-56, 30, "Joint J1: the tongue's end face, seen up the slab from below (X as seen from the front)\n"
        "back face of the slab at the bottom of this view; channel open to the front face; "
        "red dashes: plinth slot; green dots: cable passage", fontsize=10.5, va="top")
ax.set_xlim(-60, 68)
ax.set_ylim(-10, 32)
ax.set_aspect("equal")
ax.set_xlabel("X (desk, seen from the front), mm")
ax.set_ylabel("from the slab's back face, mm")
ax.grid(alpha=0.2)
fig.tight_layout()
fig.savefig(os.path.join(OUT, "joint_drawing_end.png"))
plt.close(fig)
print("wrote", OUT)
