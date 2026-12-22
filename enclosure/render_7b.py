# Copyright (c) 2026 TaskTask LLC
# SPDX-License-Identifier: MIT
"""Render the 7-inch slab's images (docs/slab-7b/img) from its STLs.

Shaded pyvista renders of the print STLs (moved back from print orientation into place), with the board, tape, leads,
screws and inserts placed where they go; numbered callouts are projected from 3D points and drawn onto a copy of each
render. Section views are capped (closed meshes clipped by a plane).

    cd enclosure
    python enclosure.py out                       # every STL, the 7-inch slab's included, into out/
    python enclosure.py --7b                      # the 7-inch slab's STLs again, plus stand-ins into out/7b/
    pip install pyvista pillow                    # on top of requirements.txt
    # optional, for the real board instead of boxes: Waveshare's STEP model (25 MB) split into glass / LCD / bracket / PCB
    curl -LO https://raw.githubusercontent.com/waveshareteam/ESP32-S3-Touch-LCD-7B/master/hardware/dimensions/ESP32-S3-Touch-LCD-7B.stp
    python render_7b.py --import-step ESP32-S3-Touch-LCD-7B.stp
    python render_7b.py                           # or: render_7b.py [STL_DIR] [OUT_DIR]

Callout numbers match the keys in docs/slab-7b.md: keep CALLOUTS below in step with it.
"""
import math
import os
import sys

import numpy as np

import board7b as d
import hardware as hw
import plinth as pl
import slab as s
import slab7 as s7

HERE = os.path.dirname(os.path.abspath(__file__))
REPO = os.path.dirname(HERE)


def import_step(path, out_dir):
    """Split Waveshare's STEP into glass / lcd / bracket / pcb STLs in the slab's (old board) frame."""
    import cadquery as cq
    sh = cq.importers.importStep(path)
    solids = sh.solids().vals()
    groups = {"glass": [solids[0]], "lcd": [solids[1]], "bracket": [solids[2]], "pcb": solids[3:]}
    # STEP -> board7b: x = -x_s, y = 1.02 - z_s, z = 0.8 - y_s; then board7b -> slab: + (GX, GCY, Z_GLASS)
    m = cq.Matrix([[-1, 0, 0, s7.GX], [0, 0, -1, s7.GCY + 1.02], [0, -1, 0, s7.Z_GLASS + 0.8], [0, 0, 0, 1]])
    os.makedirs(out_dir, exist_ok=True)
    for name, sol in groups.items():
        c = cq.Compound.makeCompound(sol).transformGeometry(m)
        cq.exporters.export(cq.Workplane(obj=c), os.path.join(out_dir, name + ".stl"), tolerance=0.08,
                            angularTolerance=0.3)
    print("wrote", out_dir)


if "--import-step" in sys.argv:
    import_step(sys.argv[sys.argv.index("--import-step") + 1], os.path.join(HERE, "out", "7b", "step"))
    sys.exit(0)

import pyvista as pv  # noqa: E402
import vtk  # noqa: E402
from PIL import Image, ImageDraw, ImageFont  # noqa: E402

pv.OFF_SCREEN = True
args = [a for a in sys.argv[1:] if not a.startswith("--")]
SRC = args[0] if args else os.path.join(HERE, "out")
OUT = args[1] if len(args) > 1 else os.path.join(REPO, "docs", "slab-7b", "img")
WORK = os.path.join(SRC, "7b")
RAW = os.path.join(WORK, "raw")                    # un-annotated renders (not committed)
STEPD = os.path.join(WORK, "step")
os.makedirs(OUT, exist_ok=True)
os.makedirs(RAW, exist_ok=True)
W, H = 1600, 1100

BLACK = "#3a3d42"; BACKC = "#55595f"; BODY = "#8a8f96"; BASE = "#6f8fae"; BRASS = "#d4a63a"; STEEL = "#c9ced4"
PCBC = "#2a5fa8"; GLASS = "#15181c"; METAL = "#b8bcc2"; TAPE = "#e9e3d0"; RED = "#c1121f"; YEL = "#e8c547"
WHITE = "#f0f0f0"


def load(path):
    return pv.read(path)


def bezel_mesh():
    """The bezel's print STL back in place (printed face down, its front face on the bed: (x, y, z) -> (x, y, z + Z_F))."""
    m = load(os.path.join(SRC, "nightstand_7b_bezel.stl"))
    q = m.points.copy()
    m.points = np.c_[q[:, 0], q[:, 1], q[:, 2] + s7.Z_F]
    return m


def back_mesh():
    """The back cover's print STL back in place (printed back face down: (x, y, z) -> (x, -y, Z_BO - z))."""
    m = load(os.path.join(SRC, "nightstand_7b_back.stl"))
    q = m.points.copy()
    m.points = np.c_[q[:, 0], -q[:, 1], s7.Z_BO - q[:, 2]]        # a rotation (180 about X): normals stay outward
    return m


def stand(name, frame="board"):
    return load(os.path.join(WORK, "standins", frame, name + ".stl"))


def to_desk_mesh(m):
    """Board frame -> desk frame (plinth.to_desk)."""
    R = np.array(pl._R)
    t = np.array(pl._t)
    m = m.copy()
    m.points = m.points @ R.T + t
    return m


def to_desk_pt(p):
    return tuple(pl.to_desk_pt(p))


def board_parts():
    """[(mesh, colour)] for the 7B: the STEP's parts if imported, else the stand-in boxes."""
    if os.path.isdir(STEPD):
        cols = {"glass": GLASS, "lcd": "#2b2f35", "bracket": METAL, "pcb": PCBC}
        return [(load(os.path.join(STEPD, n + ".stl")), c) for n, c in cols.items()]
    return [(stand("glass"), GLASS), (stand("panel"), METAL), (stand("pcb"), PCBC)]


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
    if edges:
        fe = m.extract_feature_edges(feature_angle=35, boundary_edges=False, non_manifold_edges=False,
                                     manifold_edges=False)
        if fe.n_points:
            p.add_mesh(fe, color="#15171a", line_width=1.4)


def clip(m, normal, origin):
    """Keep the side of the plane the normal points to, capped (closed meshes)."""
    try:
        c = m.triangulate().clean().clip_closed_surface(normal=normal, origin=origin)
        if c.n_points:
            return c
    except Exception:
        pass
    return m.clip(normal=[-n for n in normal], origin=origin)


def cyl(c, dvec, r, h):
    return pv.Cylinder(center=c, direction=dvec, radius=r, height=h, resolution=48, capping=True)


def insert(top, axis):
    """M3 x 5 mm OD x 6 heat-set insert; top: its top face centre, axis pointing into the hole."""
    a = np.array(axis, float); a /= np.linalg.norm(a)
    return cyl(np.array(top) + a * hw.INSERT_LEN / 2, a, hw.INSERT_OD / 2, hw.INSERT_LEN)


def screw(head_bottom, axis, L, hd=hw.BH_HEAD_D, hh=hw.BH_HEAD_H, sd=3.0):
    """Button-head screw: head_bottom where the head meets the part, axis the way the shaft points."""
    a = np.array(axis, float); a /= np.linalg.norm(a)
    p = np.array(head_bottom, float)
    head = cyl(p - a * hh / 2, a, hd / 2, hh)
    shaft = cyl(p + a * L / 2, a, sd / 2, L)
    return head.merge(shaft)


def finish(p, name, pts, cam):
    p.camera_position = cam["pos"]
    if cam.get("parallel"):
        p.enable_parallel_projection()
        p.camera.parallel_scale = cam["parallel"]
    elif "zoom" in cam:
        p.camera.zoom(cam["zoom"])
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
        q = c.GetComputedDoubleDisplayValue(p.renderer)
        out[k] = [round(q[0], 1), round(H - q[1], 1)]
    p.screenshot(os.path.join(RAW, f"{name}.png"))
    p.close()
    return out


GX, GCY = s7.GX, s7.GCY
BACK_CAM = [(GX + 170, GCY - 210, 330), (GX, GCY - 5, 0), (0, 1, 0)]       # behind, below-right
res = {}


def lead_meshes(frame="board"):
    return [(stand("lead_power", frame), RED), (stand("lead_i2c", frame), YEL)]


def hdr_pt(name):
    x = s7.to_board((d.HDR_X[0] + d.HDR_X[1]) / 2, 0)[0]
    y = s7.to_board(0, sum(d.HDR_Y[name]) / 2)[1]
    return (x, y, s7.Z_GLASS + d.HDR_Z + d.PLUG_PROUD)


# ---------------- parts diagram: everything in the slab, exploded backward ----------------
EX = {"display": 45.0, "tape": 25.0, "leads": 45.0, "back": 135.0, "screws": 190.0, "inserts": 22.0}
p = new()
part(p, bezel_mesh(), BLACK)
for m, c in board_parts():
    m = m.copy(); m.points = m.points + np.array([0, 0, EX["display"]]); part(p, m, c, edges=c != GLASS)
for m, c in lead_meshes():
    m = m.copy(); m.points = m.points + np.array([0, 0, EX["leads"]]); part(p, m, c, edges=False)
tp = stand("tape"); tp.points = tp.points + np.array([0, 0, EX["tape"]]); part(p, tp, TAPE)
bk = back_mesh(); bk.points = bk.points + np.array([0, 0, EX["back"]]); part(p, bk, BACKC)
for x, y in s7.SCREWS:
    part(p, insert((x, y, s7.Z_SPLIT + EX["inserts"]), (0, 0, -1)), BRASS)
    part(p, screw((x, y, s7.HEAD_SEAT + EX["screws"]), (0, 0, -1), s7.SCREW_L), STEEL)
for x, y in s7.backups():
    part(p, screw((x, y, s7.BACKUP_SEAT + EX["screws"]), (0, 0, -1), s7.BACKUP_L), "#8fa0b3")
ti = []
for x in s.INSERT_X:
    top = (x, s.TONGUE_Y0 - 14.0, s.INSERT_Z + EX["back"])
    part(p, insert(top, (0, 1, 0)), BRASS); ti.append(top)
pd = s7.pads()[3]
bu = s7.backups()[2]
P = {"bezel": (s7.OX0 + 4, GCY - 30, s7.Z_SPLIT), "ins": (s7.SCREWS[3][0], s7.SCREWS[3][1], s7.Z_SPLIT + EX["inserts"] + 1),
     "tape": ((pd[0] + pd[1]) / 2, (pd[2] + pd[3]) / 2, s7.Z_LEDGE + EX["tape"]),
     "disp": (GX - 96, GCY - 40, s7.Z_GLASS + EX["display"]),
     "pwr": tuple(np.array(hdr_pt("J9 POWER")) + [0, 0, EX["leads"]]),
     "i2c": tuple(np.array(hdr_pt("H1 I2C")) + [0, 0, EX["leads"]]),
     "back": (GX + 40, s7.OY1, s7.Z_BO + EX["back"]),
     "tins": (ti[1][0], ti[1][1] - 3, ti[1][2]),
     "scr": (s7.SCREWS[3][0], s7.SCREWS[3][1], s7.Z_BO + EX["screws"]),
     "bscr": (bu[0], bu[1], s7.Z_BO + EX["screws"])}
res["parts"] = finish(p, "parts", P, {"pos": [(GX + 300, GCY - 470, 190), (GX, GCY - 10, 95), (0, 0, 1)],
                                      "zoom": 1.15})

# ---------------- step 1: bezel from behind, inserts over their holes ----------------
p = new()
part(p, bezel_mesh(), BLACK)
for x, y in s7.SCREWS:
    part(p, insert((x, y, s7.Z_SPLIT + 12), (0, 0, -1)), BRASS)
xc = (s.CHAN_X0 + s.CHAN_X1) / 2
fnx = s7.to_board(sum(d.FLEX_X) / 2, 0)[0]
fny = s7.to_board(0, d.FLEX_Y[0])[1]
P = {"i1": (s7.SCREWS[0][0], s7.SCREWS[0][1], s7.Z_SPLIT + 13), "i2": (s7.SCREWS[3][0], s7.SCREWS[3][1], s7.Z_SPLIT + 13),
     "i3": (s7.SCREWS[4][0], s7.SCREWS[4][1], s7.Z_SPLIT + 13), "i4": (s7.SCREWS[5][0], s7.SCREWS[5][1], s7.Z_SPLIT + 13),
     "ledge": (s7.GX - 90, GCY + 10, s7.Z_LEDGE), "fnotch": (fnx, fny, s7.Z_LEDGE + 2),
     "notch": (xc, s7.PY0 - 3, s7.Z_SPLIT), "foot": (GX - 40, s.OY0 + 1, s7.Z_SPLIT)}
res["step1"] = finish(p, "step1", P, {"pos": BACK_CAM, "zoom": 1.25})

# ---------------- step 2: from the front: tape on the ledge, the 7B going in glass up ----------------
DROP = -110.0
LIFT = 95.0
FRONT_CAM = [(GX - 120, GCY - 260, -420), (GX, GCY + 30, s7.Z_F - 40), (0, 1, 0)]
p = new()
part(p, bezel_mesh(), BLACK)
part(p, stand("tape"), TAPE)
for m, c in board_parts():
    m = m.copy(); m.points = m.points + np.array([0, LIFT, DROP]); part(p, m, c, edges=c != GLASS)
pl_ = s7.pads()
P = {"tape": ((pl_[2][0] + pl_[2][1]) / 2, (pl_[2][2] + pl_[2][3]) / 2, s7.Z_LEDGE),
     "tape2": ((pl_[3][0] + pl_[3][1]) / 2, (pl_[3][2] + pl_[3][3]) / 2, s7.Z_LEDGE),
     "ledge": (s7.PX0 + 4, GCY + 10, s7.Z_LEDGE), "pocket": (s7.PX0 + 0.3, GCY - 52, s7.Z_F),
     "fnotch": (fnx, fny + 1, s7.Z_LEDGE), "board": (GX + 40, GCY + 20 + LIFT, s7.Z_GLASS + DROP)}
res["step2"] = finish(p, "step2", P, {"pos": FRONT_CAM, "zoom": 0.85})

# ---------------- step 3: from behind, the 7B in the bezel, leads plugged in and laid to the notch ----------------
p = new()
part(p, bezel_mesh(), BLACK)
for m, c in board_parts():
    part(p, m, c, edges=c != GLASS)
for m, c in lead_meshes():
    part(p, m, c, edges=False)
m3 = [(x, y, s7.Z_PANEL) for x, y in s7.backups()]
P = {"glass": (GX - 92, GCY + 20, s7.Z_GLASS_BACK), "pwr": hdr_pt("J9 POWER"), "i2c": hdr_pt("H1 I2C"),
     "run": (GX - 10, s7.to_board(0, d.PCB_Y0)[1] - 5, s.CHAN_Z1), "notch": (xc, s7.PY0 - 3, s7.Z_SPLIT),
     "ant": (s7.to_board(sum(d.ANT_X) / 2, 0)[0], s7.to_board(0, sum(d.ANT_Y) / 2)[1], s7.Z_GLASS + d.PARTS_Z),
     "m3a": m3[1], "m3b": m3[3]}
res["step3"] = finish(p, "step3", P, {"pos": BACK_CAM, "zoom": 1.25})

# ---------------- step 4: back cover, outside, screws and tongue inserts ----------------
p = new()
part(p, back_mesh(), BACKC)
for x, y in s7.SCREWS:
    part(p, screw((x, y, s7.HEAD_SEAT + 22), (0, 0, -1), s7.SCREW_L), STEEL)
ti = []
for x in s.INSERT_X:
    top = (x, s.TONGUE_Y0 - 12.0, s.INSERT_Z)
    part(p, insert(top, (0, 1, 0)), BRASS); ti.append(top)
ax = s7.to_board(sum(d.ANT_X) / 2, 0)[0]; ay = s7.to_board(0, sum(d.ANT_Y) / 2)[1]
bus = s7.backups()
P = {"s1": (s7.SCREWS[1][0], s7.SCREWS[1][1], s7.Z_BO + 22), "s2": (s7.SCREWS[3][0], s7.SCREWS[3][1], s7.Z_BO + 22),
     "s3": (s7.SCREWS[4][0], s7.SCREWS[4][1], s7.Z_BO + 22), "s4": (s7.SCREWS[5][0], s7.SCREWS[5][1], s7.Z_BO + 22),
     "t1": (ti[0][0], ti[0][1] - 3, ti[0][2]), "t2": (ti[1][0], ti[1][1] - 3, ti[1][2]),
     "tongue": (GX - 20, s.TONGUE_Y0 + 2, s.TONGUE_Z1),
     "b1": (bus[0][0], bus[0][1], s7.Z_BO), "b2": (bus[3][0], bus[3][1], s7.Z_BO)}
res["step4"] = finish(p, "step4", P, {"pos": BACK_CAM, "zoom": 1.1})

# ---------------- back cover, inside: the backup standoffs ----------------
p = new()
part(p, back_mesh(), BACKC)
P = {"sd": (bus[1][0], bus[1][1], s7.Z_BACKUP_TIP), "sd2": (bus[3][0], bus[3][1], s7.Z_BACKUP_TIP),
     "chan": (xc, s7.PY0 - 2, s.CHAN_Z0), "antin": (ax, ay, s7.Z_BI)}
res["inside"] = finish(p, "inside", P, {"pos": [(GX - 150, GCY - 230, -300), (GX, GCY - 5, 0), (0, 1, 0)],
                                        "zoom": 1.25})

# ---------------- the finished slab on the plinth ----------------
plinth_m = stand("plinth", "desk"); base_m = stand("base", "desk")
for name, cam in (("hero", {"pos": [(-260, -380, 230), (0, 0, 70), (0, 0, 1)], "zoom": 1.05}),
                  ("back_view", {"pos": [(300, 360, 260), (0, 0, 60), (0, 0, 1)], "zoom": 1.05})):
    p = new()
    part(p, to_desk_mesh(bezel_mesh()), BLACK)
    part(p, to_desk_mesh(back_mesh()), BACKC)
    if name == "hero":
        for m, c in board_parts():
            if c == GLASS:
                part(p, to_desk_mesh(m), GLASS, edges=False)
    part(p, plinth_m, BODY)
    part(p, base_m, BASE)
    res[name] = finish(p, name, {}, cam)

# ---------------- side section at the slab's centre line, on the plinth: the joint ----------------
p = new()
cut_n, cut_o = (-1, 0, 0), (0.5, 0, 0)
for m, c in ((to_desk_mesh(bezel_mesh()), BLACK), (to_desk_mesh(back_mesh()), BACKC), (plinth_m, BODY), (base_m, BASE)):
    part(p, clip(m, cut_n, cut_o), c)
for m, c in board_parts():
    part(p, clip(to_desk_mesh(m), cut_n, cut_o), c, edges=False)
foot = to_desk_pt((GX, s.OY0 + 1.0, (s.Z_F + s.Z_BO) / 2))
step = to_desk_pt((GX, s7.OYB, s7.Z_F + 2))
P = {"foot": foot, "step": step, "tongue": to_desk_pt((GX, s.TONGUE_Y0 + 2, s.INSERT_Z)),
     "glass": to_desk_pt((GX, s7.GCY + 30, s7.Z_GLASS)), "pcb": to_desk_pt((GX, s7.GCY + 20, s7.Z_GLASS + d.PARTS_Z))}
res["joint"] = finish(p, "joint", P, {"pos": [(400, 0, 75), (0, 0, 75), (0, 0, 1)], "parallel": 95})

# ---------------- section through the right-hand top tape pad and backup standoff ----------------
bx, by = s7.backups()[2]
pd = s7.pads()[3]
p = new()
cut_n, cut_o = (0, 1, 0), (0, by, 0)
for m, c in ((bezel_mesh(), BLACK), (back_mesh(), BACKC), (stand("tape"), TAPE)):
    part(p, clip(m, cut_n, cut_o), c)
for m, c in board_parts():
    part(p, clip(m, cut_n, cut_o), c, edges=False)
part(p, clip(screw((bx, by, s7.BACKUP_SEAT), (0, 0, -1), s7.BACKUP_L), cut_n, cut_o), STEEL)
P = {"frame": (s7.OX1 - 3, by, s7.Z_F + 6), "glass": (GX + 80, by, s7.Z_GLASS), "tape": ((pd[0] + pd[1]) / 2, by,
     s7.Z_GLASS_BACK + 0.25), "ledge": (s7.PX1 - 6, by, s7.Z_LEDGE + 4), "brk": (GX + 78, by, s7.Z_GLASS + 5.8),
     "sd": (bx - s7.BACKUP_D / 2, by, (s7.Z_BACKUP_TIP + s7.Z_BI) / 2), "back": (GX + 95, by, s7.Z_BO)}
res["ledge"] = finish(p, "ledge", P, {"pos": [(GX + 78, by - 400, -6), (GX + 78, by, -6), (0, 0, 1)],
                                      "parallel": 24})

# ---------------- the fit-check frame, front up (it prints front down, as the bezel) ----------------
p = new()
ztop = s7.Z_LEDGE + s7.FIT_BASE
m = load(os.path.join(SRC, "nightstand_7b_fitcheck.stl"))
q = m.points.copy()
m.points = np.c_[q[:, 0], -q[:, 1], ztop - (q[:, 2] + s7.Z_F)]       # 180 about X: normals stay outward
part(p, m, BLACK)
fy = -s7.to_board(0, d.FLEX_Y[0])[1]
P = {"pocket": (s7.PX1, -s7.GCY + 20, ztop - s7.Z_F), "ledge": (s7.GX + 92, -s7.GCY, ztop - s7.Z_LEDGE),
     "tab": (s7.GX, -(s7.PY1 + s7.FIT_WALL + 3), ztop - s7.Z_F), "fnotch": (s7.to_board(sum(d.FLEX_X) / 2, 0)[0], fy, 0.5)}
res["fitcheck"] = finish(p, "fitcheck", P, {"pos": [(GX - 60, -GCY + 300, 260), (GX, -GCY, 0), (0, 0, 1)],
                                            "zoom": 1.3})

# ---------------- section through the lap joint at the left-hand top cover screw ----------------
sx, sy = s7.SCREWS[1]
p = new()
cut_n, cut_o = (0, 1, 0), (0, sy, 0)
for m, c in ((bezel_mesh(), BLACK), (back_mesh(), BACKC)):
    part(p, clip(m, cut_n, cut_o), c)
part(p, clip(insert((sx, sy, s7.Z_SPLIT), (0, 0, -1)), cut_n, (0, sy - 0.05, 0)), BRASS)
part(p, clip(screw((sx, sy, s7.HEAD_SEAT), (0, 0, -1), s7.SCREW_L), cut_n, (0, sy - 0.1, 0)), STEEL)
P = {"lip": (s7.OX0 + s7.LIP_T / 2, sy, s7.Z_SPLIT + 1.0),
     "step": (s7.OX0 + s7.LIP_T + s7.LIP_CLR + 0.8, sy, s7.Z_SPLIT + 1.0),
     "vee": (s7.OX0 + 0.2, sy, s7.Z_SPLIT + s7.LIP_H + 0.3), "split": (s7.OX0 + 2.5, sy, s7.Z_SPLIT),
     "ins": (sx + 2.0, sy, s7.Z_SPLIT - 4), "scr": (sx, sy, s7.Z_SPLIT + 5.5)}
res["seam"] = finish(p, "seam", P, {"pos": [(s7.OX0 + 6, sy - 400, s7.Z_SPLIT + 1.5), (s7.OX0 + 6, sy, s7.Z_SPLIT + 1.5),
                                            (0, 0, 1)], "parallel": 7.0})

# ---------------- the fit ring, as printed (back side down: (x, y, z) -> (x, -y, Z_SPLIT - z)) ----------------
p = new()
part(p, load(os.path.join(SRC, "nightstand_7b_fitring.stl")), BLACK)
(bx0, bx1, by1), (ax0, ax1, ay1) = s7.top_reliefs()
zt = s7.Z_SPLIT - s7.Z_LEDGE
P = {"brk": (s7.to_board(d.BACK_X[0] - s7.PANEL_CLR, 0)[0] - 1, -s7.GCY, zt),
     "btn": ((bx0 + bx1) / 2, -by1 - 0.5, zt), "ant": ((ax0 + ax1) / 2, -ay1 - 0.5, zt),
     "fnotch": (s7.to_board(sum(d.FLEX_X) / 2, 0)[0], -s7.to_board(0, d.FLEX_Y[0])[1] + 1, zt)}
res["fitring"] = finish(p, "fitring", P, {"pos": [(GX - 40, -GCY - 260, 240), (GX, -GCY, 0), (0, 0, 1)],
                                          "zoom": 1.3})

# ---------------- annotated images ----------------
# (render, [(point id, label offset, starts a new number)]); numbers follow the keys in docs/slab-7b.md
CALLOUTS = {
    "parts": [("bezel", (-40, 40), 1), ("ins", (50, -30), 1), ("tape", (50, -20), 1), ("disp", (-60, 10), 1),
              ("pwr", (-20, -60), 1), ("i2c", (-70, -20), 1), ("back", (0, -50), 1), ("tins", (-50, 20), 1),
              ("scr", (50, -30), 1), ("bscr", (-50, -30), 1)],
    "step1": [("i1", (-40, -40), 1), ("i2", (40, -40), 0), ("i3", (0, -50), 0), ("i4", (0, 50), 0),
              ("ledge", (-40, -40), 1), ("fnotch", (40, 40), 1), ("notch", (50, 40), 1), ("foot", (-40, 40), 1)],
    "step2": [("tape", (-50, -30), 1), ("tape2", (-50, 30), 0), ("ledge", (0, -50), 1), ("pocket", (-50, 30), 1),
              ("fnotch", (40, 40), 1), ("board", (50, -40), 1)],
    "step3": [("glass", (-50, -30), 1), ("pwr", (-50, -40), 1), ("i2c", (-50, 30), 1), ("run", (0, 50), 1),
              ("notch", (50, 40), 1), ("ant", (40, -50), 1), ("m3a", (-40, -40), 1), ("m3b", (40, 40), 0)],
    "step4": [("s1", (-40, -40), 1), ("s2", (40, -40), 0), ("s3", (0, -50), 0), ("s4", (40, 40), 0),
              ("t1", (-40, 20), 1), ("t2", (40, 20), 0), ("tongue", (-60, 30), 1),
              ("b1", (-40, -40), 1), ("b2", (40, 40), 0)],
    "inside": [("sd", (-40, 40), 1), ("sd2", (40, -40), 0), ("chan", (50, 40), 1), ("antin", (-40, -50), 1)],
    "joint": [("foot", (60, 20), 1), ("step", (-60, -30), 1), ("tongue", (50, 30), 1), ("glass", (-50, -30), 1),
              ("pcb", (50, -30), 1)],
    "seam": [("lip", (-50, 50), 1), ("step", (60, 40), 1), ("vee", (-50, -40), 1), ("split", (60, 60), 1),
             ("ins", (70, 30), 1), ("scr", (70, -20), 1)],
    "fitring": [("brk", (-40, 40), 1), ("btn", (-40, -40), 1), ("ant", (40, -40), 1), ("fnotch", (40, 40), 1)],
    "fitcheck": [("pocket", (-50, 30), 1), ("ledge", (-50, -40), 1), ("tab", (-40, -40), 1), ("fnotch", (40, 40), 1)],
    "ledge": [("frame", (40, -50), 1), ("glass", (-40, -50), 1), ("tape", (-40, 50), 1), ("ledge", (40, 50), 1),
              ("brk", (-50, 40), 1), ("sd", (-50, -40), 1), ("back", (40, -40), 1)],
}
REDC = (193, 18, 31)
FONT = ImageFont.truetype(os.path.join(REPO, "assets", "roboto_medium.ttf"), 28)


def annotate(name, marks, pts):
    im = Image.open(os.path.join(RAW, name + ".png")).convert("RGB")
    dr = ImageDraw.Draw(im)
    num = 0
    for pid, (ox, oy), new_num in marks:
        num += new_num
        x, y = pts[pid]
        lx, ly = x + ox * 1.6, y + oy * 1.6
        dr.line([(x, y), (lx, ly)], fill=REDC, width=3)
        dr.ellipse([x - 6, y - 6, x + 6, y + 6], fill=REDC)
        dr.ellipse([lx - 25, ly - 25, lx + 25, ly + 25], fill=REDC)
        dr.text((lx, ly), str(num), fill="white", font=FONT, anchor="mm")
    im.save(os.path.join(OUT, name + ".png"), optimize=True)


for name in res:
    if name in CALLOUTS:
        annotate(name, CALLOUTS[name], res[name])
    else:
        Image.open(os.path.join(RAW, name + ".png")).convert("RGB").save(os.path.join(OUT, name + ".png"), optimize=True)
print("wrote", OUT)
