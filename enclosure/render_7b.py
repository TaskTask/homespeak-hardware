"""Render the 7-inch slab's images (docs/slab-7b/img) from its STLs.

Shaded pyvista renders of the print STLs (moved back from print orientation into place), with the board, foam, leads,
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
PCBC = "#2a5fa8"; GLASS = "#15181c"; METAL = "#b8bcc2"; FOAM = "#e9e3d0"; RED = "#c1121f"; YEL = "#e8c547"
WHITE = "#f0f0f0"


def load(path):
    return pv.read(path)


def bezel_mesh():
    """The bezel's print STL back in place (it prints face down: z_print = z - Z_F)."""
    m = load(os.path.join(SRC, "nightstand_7b_bezel.stl"))
    m.points = m.points + np.array([0, 0, s7.Z_F])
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
        c = m.clip_closed_surface(normal=normal, origin=origin)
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
EX = {"display": 45.0, "foam": 80.0, "leads": 45.0, "back": 135.0, "screws": 190.0, "inserts": 22.0}
p = new()
part(p, bezel_mesh(), BLACK)
for m, c in board_parts():
    m = m.copy(); m.points = m.points + np.array([0, 0, EX["display"]]); part(p, m, c, edges=c != GLASS)
for m, c in lead_meshes():
    m = m.copy(); m.points = m.points + np.array([0, 0, EX["leads"]]); part(p, m, c, edges=False)
fm = stand("foam"); fm.points = fm.points + np.array([0, 0, EX["foam"]]); part(p, fm, FOAM)
bk = back_mesh(); bk.points = bk.points + np.array([0, 0, EX["back"]]); part(p, bk, BACKC)
for x, y in s7.SCREWS:
    part(p, insert((x, y, s7.Z_SPLIT + EX["inserts"]), (0, 0, -1)), BRASS)
    part(p, screw((x, y, s7.HEAD_SEAT + EX["screws"]), (0, 0, -1), s7.SCREW_L), STEEL)
ti = []
for x in s.INSERT_X:
    top = (x, s.TONGUE_Y0 - 14.0, s.INSERT_Z + EX["back"])
    part(p, insert(top, (0, 1, 0)), BRASS); ti.append(top)
fx0, fx1, fy0, fy1 = s7.fingers()[3]
P = {"bezel": (s7.OX0 + 4, GCY - 30, s7.Z_SPLIT), "ins": (s7.SCREWS[3][0], s7.SCREWS[3][1], s7.Z_SPLIT + EX["inserts"] + 1),
     "disp": (GX - 96, GCY - 40, s7.Z_GLASS + EX["display"]),
     "foam": ((fx0 + fx1) / 2, (fy0 + fy1) / 2, s7.Z_FINGER + EX["foam"]),
     "pwr": tuple(np.array(hdr_pt("J9 POWER")) + [0, 0, EX["leads"]]),
     "i2c": tuple(np.array(hdr_pt("H1 I2C")) + [0, 0, EX["leads"]]),
     "back": (GX + 40, s7.OY1, s7.Z_BO + EX["back"]),
     "tins": (ti[1][0], ti[1][1] - 3, ti[1][2]),
     "scr": (s7.SCREWS[3][0], s7.SCREWS[3][1], s7.Z_BO + EX["screws"])}
res["parts"] = finish(p, "parts", P, {"pos": [(GX + 300, GCY - 470, 190), (GX, GCY - 10, 95), (0, 0, 1)],
                                      "zoom": 1.15})

# ---------------- step 1: bezel from behind, inserts over their holes ----------------
p = new()
part(p, bezel_mesh(), BLACK)
for x, y in s7.SCREWS:
    part(p, insert((x, y, s7.Z_SPLIT + 12), (0, 0, -1)), BRASS)
xc = (s.CHAN_X0 + s.CHAN_X1) / 2
P = {"i1": (s7.SCREWS[0][0], s7.SCREWS[0][1], s7.Z_SPLIT + 13), "i2": (s7.SCREWS[3][0], s7.SCREWS[3][1], s7.Z_SPLIT + 13),
     "i3": (s7.SCREWS[4][0], s7.SCREWS[4][1], s7.Z_SPLIT + 13), "i4": (s7.SCREWS[5][0], s7.SCREWS[5][1], s7.Z_SPLIT + 13),
     "lip": (GX - 60, s7.PY1 - 1, s7.Z_GLASS), "notch": (xc, s7.PY0 - 3, s7.Z_LAP),
     "foot": (GX - 40, s.OY0 + 1, s7.Z_LAP)}
res["step1"] = finish(p, "step1", P, {"pos": BACK_CAM, "zoom": 1.25})

# ---------------- step 2: the 7B in the bezel, foam on the glass overhang, leads plugged in ----------------
p = new()
part(p, bezel_mesh(), BLACK)
for m, c in board_parts():
    part(p, m, c, edges=c != GLASS)
part(p, stand("foam"), FOAM)
for m, c in lead_meshes():
    part(p, m, c, edges=False)
fl = s7.fingers()
P = {"glass": (GX - 90, GCY + 20, s7.Z_GLASS_BACK), "f1": ((fl[0][0] + fl[0][1]) / 2, (fl[0][2] + fl[0][3]) / 2, s7.Z_FINGER),
     "f2": ((fl[2][0] + fl[2][1]) / 2, (fl[2][2] + fl[2][3]) / 2, s7.Z_FINGER),
     "pwr": hdr_pt("J9 POWER"), "i2c": hdr_pt("H1 I2C"),
     "run": (GX - 10, s7.to_board(0, d.PCB_Y0)[1] - 5, s.CHAN_Z1), "notch": (xc, s7.PY0 - 3, s7.Z_LAP),
     "ant": (s7.to_board(sum(d.ANT_X) / 2, 0)[0], s7.to_board(0, sum(d.ANT_Y) / 2)[1], s7.Z_GLASS + d.PARTS_Z)}
res["step2"] = finish(p, "step2", P, {"pos": BACK_CAM, "zoom": 1.25})

# ---------------- step 3: back cover, outside, screws and tongue inserts ----------------
p = new()
part(p, back_mesh(), BACKC)
for x, y in s7.SCREWS:
    part(p, screw((x, y, s7.HEAD_SEAT + 22), (0, 0, -1), s7.SCREW_L), STEEL)
ti = []
for x in s.INSERT_X:
    top = (x, s.TONGUE_Y0 - 12.0, s.INSERT_Z)
    part(p, insert(top, (0, 1, 0)), BRASS); ti.append(top)
ax = s7.to_board(sum(d.ANT_X) / 2, 0)[0]; ay = s7.to_board(0, sum(d.ANT_Y) / 2)[1]
P = {"s1": (s7.SCREWS[1][0], s7.SCREWS[1][1], s7.Z_BO + 22), "s2": (s7.SCREWS[3][0], s7.SCREWS[3][1], s7.Z_BO + 22),
     "s3": (s7.SCREWS[4][0], s7.SCREWS[4][1], s7.Z_BO + 22), "s4": (s7.SCREWS[5][0], s7.SCREWS[5][1], s7.Z_BO + 22),
     "t1": (ti[0][0], ti[0][1] - 3, ti[0][2]), "t2": (ti[1][0], ti[1][1] - 3, ti[1][2]),
     "tongue": (GX - 20, s.TONGUE_Y0 + 2, s.TONGUE_Z1),
     "svc": (s7.to_board(sum(s7.SERVICE_X) / 2, 0)[0], s7.to_board(0, sum(d.USB_Y["UART1"]) / 2)[1], s7.Z_BO)}
res["step3"] = finish(p, "step3", P, {"pos": BACK_CAM, "zoom": 1.1})

# ---------------- step 3b: back cover, inside (the fingers) ----------------
p = new()
part(p, back_mesh(), BACKC)
P = {"fing": ((fl[1][0] + fl[1][1]) / 2, (fl[1][2] + fl[1][3]) / 2, s7.Z_FINGER),
     "fing2": ((fl[3][0] + fl[3][1]) / 2, (fl[3][2] + fl[3][3]) / 2, s7.Z_FINGER),
     "chan": (xc, s7.PY0 - 2, s.CHAN_Z0), "lap": (GX + 40, s7.OY1 - s7.LIP_T - 1, s7.Z_SPLIT),
     "antin": (ax, ay, s7.Z_BI)}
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

# ---------------- section through a finger: lip, glass, foam, finger ----------------
fx0, fx1, fy0, fy1 = fl[3]
p = new()
cut_n, cut_o = (0, 1, 0), (0, (fy0 + fy1) / 2, 0)
for m, c in ((bezel_mesh(), BLACK), (back_mesh(), BACKC), (stand("foam"), FOAM)):
    part(p, clip(m, cut_n, cut_o), c)
for m, c in board_parts():
    part(p, clip(m, cut_n, cut_o), c, edges=False)
sx, sy = s7.SCREWS[3]
part(p, clip(insert((sx, sy, s7.Z_SPLIT), (0, 0, -1)), cut_n, (0, sy, 0)), BRASS)
P = {"lip": (s7.PX1 - 4, cut_o[1], s7.Z_F + 0.3), "glass": (GX + 92, cut_o[1], s7.Z_GLASS + 0.5),
     "foam": ((fx0 + fx1) / 2, cut_o[1], s7.Z_GLASS_BACK + 0.4), "fing": ((fx0 + fx1) / 2, cut_o[1], 0.0),
     "frame": (s7.OX1 - 3, cut_o[1], s7.Z_F + 5)}
res["finger"] = finish(p, "finger", P, {"pos": [(GX + 75, cut_o[1] - 400, -5), (GX + 75, cut_o[1], -5), (0, 0, 1)],
                                        "parallel": 30})

# ---------------- annotated images ----------------
# (render, [(point id, label offset, starts a new number)]); numbers follow the keys in docs/slab-7b.md
CALLOUTS = {
    "parts": [("bezel", (-40, 40), 1), ("ins", (50, -30), 1), ("disp", (-60, 10), 1), ("foam", (50, -20), 1),
              ("pwr", (-20, -60), 1), ("i2c", (-70, -20), 1), ("back", (0, -50), 1), ("tins", (-50, 20), 1),
              ("scr", (50, -30), 1)],
    "step1": [("i1", (-40, -40), 1), ("i2", (40, -40), 0), ("i3", (0, -50), 0), ("i4", (0, 50), 0),
              ("lip", (-40, -40), 1), ("notch", (50, 40), 1), ("foot", (-40, 40), 1)],
    "step2": [("glass", (-50, -30), 1), ("f1", (-40, 40), 1), ("f2", (40, 40), 0), ("pwr", (-50, -40), 1),
              ("i2c", (-50, 30), 1), ("run", (0, 50), 1), ("notch", (50, 40), 1), ("ant", (40, -50), 1)],
    "step3": [("s1", (-40, -40), 1), ("s2", (40, -40), 0), ("s3", (0, -50), 0), ("s4", (40, 40), 0),
              ("t1", (-40, 20), 1), ("t2", (40, 20), 0), ("tongue", (-60, 30), 1), ("svc", (50, -30), 1)],
    "inside": [("fing", (40, -40), 1), ("fing2", (40, 40), 0), ("chan", (50, 40), 1), ("lap", (0, -50), 1),
               ("antin", (-40, -50), 1)],
    "joint": [("foot", (60, 20), 1), ("step", (-60, -30), 1), ("tongue", (50, 30), 1), ("glass", (-50, -30), 1),
              ("pcb", (50, -30), 1)],
    "finger": [("lip", (40, 50), 1), ("glass", (-60, 50), 1), ("foam", (-70, -10), 1), ("fing", (-50, -40), 1),
               ("frame", (40, -40), 1)],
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
