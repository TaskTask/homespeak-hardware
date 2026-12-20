# Copyright (c) 2026 TaskTask LLC
# SPDX-License-Identifier: MIT
"""Render the voice plinth's images (docs/voice/img) from its STLs: the print files for the body and base, and the
stand-ins (boards, speaker, foam, wires, screws, inserts) that `python enclosure.py --voice` writes next to them.

Shaded pyvista renders with feature edges; section views are capped (closed meshes clipped by a plane); numbered
callouts are projected from 3D points and drawn onto a copy of the parts-diagram renders.

    cd enclosure
    python enclosure.py --voice                   # STLs + stand-ins into enclosure/out/voice/
    pip install pyvista pillow                    # on top of requirements.txt
    python render_voice.py                        # or: render_voice.py [STL_DIR] [OUT_DIR]

Callout numbers match the keys in docs/voice-plinth.md: keep CALLOUTS below in step with it.
"""
import math
import os
import sys

import numpy as np
import pyvista as pv
import vtk
from PIL import Image, ImageDraw, ImageFont

import hardware as hw
import plinth as pl
import plinth_voice as v
import respeaker as rs

pv.OFF_SCREEN = True
_VOICE = v.voice()                                 # plinth.py's globals (height, sensor corner) as the voice body's
_VOICE.__enter__()
HERE = os.path.dirname(os.path.abspath(__file__))
REPO = os.path.dirname(HERE)
SRC = sys.argv[1] if len(sys.argv) > 1 else os.path.join(HERE, "out", "voice")
OUT = sys.argv[2] if len(sys.argv) > 2 else os.path.join(REPO, "docs", "voice", "img")
RAW = os.path.join(SRC, "raw")                     # un-annotated renders (not committed)
os.makedirs(OUT, exist_ok=True)
os.makedirs(RAW, exist_ok=True)
W, H = 1600, 1100

BLACK = "#3a3d42"; BODY = "#8a8f96"; BASE = "#6f8fae"; BRASS = "#d4a63a"; STEEL = "#c9ced4"; PCB = "#2f7d4f"
RSPK = "#1f2328"; FOAM = "#34373c"; PLUG = "#30343a"; WHITE = "#f0f0f0"; RED = "#c1121f"; XIAO = "#3b6fb6"
SENSOR = "#2f8f5f"; PORT = "#9a9a9a"

STAND = {  # stand-in file -> colour
    "board_pcb": PCB, "board_mic0": STEEL, "board_mic1": STEEL, "board_mute": WHITE, "board_usr": WHITE,
    "board_led": "#ffffff", "board_usb": STEEL, "board_jack": "#222222", "board_spk_conn": WHITE,
    "board_xmos_parts": "#1c1c1c", "board_xiao": XIAO, "board_xiao_usb": STEEL,
    "spk_speaker": RSPK, "spk_cone": "#555a60", "foam_mic": FOAM, "foam_spk": FOAM, "wire_pwr": RED,
    "wire_spk": "#e8c547", "wire_mute": "#4a8fe0", "mute_switch": "#b9bec4", "feet": FOAM,
    "sensor": SENSOR, "port": PORT, "inserts": BRASS, "base_screws": STEEL,
}


def load(name):
    return pv.read(os.path.join(SRC, name))


def body_mesh():
    """The body's print STL back in the desk frame (it prints top down: (x, y, z) -> (x, -y, P_H - z))."""
    m = load(v.PRINT_NAMES["plinth"] + ".stl")
    q = m.points.copy()
    m.points = np.c_[q[:, 0], -q[:, 1], v.P_H - q[:, 2]]          # a rotation (180 about X): normals stay outward
    return m


def base_mesh():
    return load(v.PRINT_NAMES["base"] + ".stl")


def stand(name):
    return load(os.path.join("standins", name + ".stl"))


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


def finish(p, name, pts, cam, title=None):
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
    if title:
        p.add_text(title, position="upper_left", font_size=13, color="#202124")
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


def add_standins(p, names, xform=None):
    for n in names:
        m = stand(n)
        if xform:
            m = xform(m)
        part(p, m, STAND[n], edges=not n.startswith("foam"))


def _xz3(xz, y):
    """A board-face (X, Z) at depth Y, as a desk point."""
    return (xz[0], y, xz[1])


BOARD = ["board_pcb", "board_mic0", "board_mic1", "board_mute", "board_usr", "board_led", "board_usb", "board_jack",
         "board_spk_conn", "board_xmos_parts", "board_xiao", "board_xiao_usb"]
res = {}

# ---------------- outside: assembled, front 3/4 and back 3/4 ----------------
for name, cam in (
        ("outside_front", {"pos": [(-210, -330, 190), (0, 10, 45), (0, 0, 1)], "zoom": 1.05}),
        ("outside_back", {"pos": [(230, 300, 230), (0, 10, 30), (0, 0, 1)], "zoom": 1.15})):
    p = new()
    part(p, stand("bezel"), BLACK)
    part(p, stand("back"), "#55595f")
    part(p, body_mesh(), BODY)
    part(p, base_mesh(), BASE)
    add_standins(p, ["mute_switch", "feet"])
    res[name] = finish(p, name, {}, cam)

# ---------------- back: the mute switch and the rear socket ----------------
p = new()
part(p, stand("back"), "#55595f")
part(p, body_mesh(), BODY)
part(p, base_mesh(), BASE)
add_standins(p, ["mute_switch", "port", "feet"])
P = {"sw": (v.SW_X + 3.5, pl.P_D1 + 3.0, v.SW_Z + 2.5), "label": (v.SW_X + 4.0, pl.P_D1, v.SW_LABEL_Z),
     "rear": (pl.PORT_X, pl.P_D1, pl.PORT_ZC), "feet": (38.0, 47.0, -v.FEET_H / 2)}
res["back"] = finish(p, "back", P, {"pos": [(90, 330, 45), (0, 30, 12), (0, 0, 1)], "zoom": 1.6})

# ---------------- front: the openings toward the bed ----------------
p = new()
part(p, stand("bezel"), BLACK)
part(p, stand("back"), "#55595f")
part(p, body_mesh(), BODY)
part(p, base_mesh(), BASE)
_, yu, zu = v.xiao_usb_mouth()
(mrx, mrz), (mlx, mlz) = v.mic_xz()
P = {"mic_r": (mrx, pl.P_D0, mrz), "mic_l": (mlx, pl.P_D0, mlz),
     "sens": (pl.SENS_WIN_X, pl.P_D0, pl.SENS_WIN_Z)}
res["front"] = finish(p, "front", P, {"pos": [(170, -300, 110), (0, -10, 25), (0, 0, 1)], "zoom": 1.45})


# ---------------- fit check 1: cut-away from behind (the top off, the sensor's corner opened) ----------------
def cutaway_mesh():
    """The body cut with exact booleans in CadQuery (capped faces), written next to the stand-ins."""
    import cadquery as cq
    path = os.path.join(RAW, "body_cutaway.stl")
    with v.voice():
        b = v.body()
        b = b.cut(pl._box(-60, 60, -60, 60, 22.0, 50))                          # the top, down past the speaker's
        b = b.cut(pl._box(-60, v.BOARD_CAV[0] + 0.5, -60, -20.0, 14.0, 50))     # down into the sensor's corner
    cq.exporters.export(b, path, tolerance=0.05, angularTolerance=0.1)
    return pv.read(path)


WIRES = ["wire_pwr", "wire_spk", "wire_mute"]
p = new()
part(p, cutaway_mesh(), BODY)
part(p, base_mesh(), BASE)
add_standins(p, BOARD + ["spk_speaker", "foam_mic", "sensor", "port", "mute_switch"] + WIRES)
P = {"board": (-5.0, v.Y_PCB_B + rs.CAP_H, 34.0), "xiao": (40.0, v.Y_PCB_B + rs.XIAO_DROP, 24.0),
     "spk": (v.SPK_X - 10, v.SPK_Y + 10, v.Z_SPK_TOP),
     "wpwr": (34.5, v.CAV_Y0 + 3.0, 10.5), "wspk": (-19.5, v.CAV_Y0_SPK - 0.3, 17.5),
     "sens": (pl.SENS_X, pl.SENS_Y0 + pl.SENS_GAP + 1.6, 18.0), "rear": (pl.PORT_X, pl.P_D1, pl.PORT_ZC),
     "sw": (v.SW_X, v.CAV_Y1 - v.SW_BODY[1] / 2, v.SW_Z + v.SW_BODY[2] / 2),
     "wmute": (v.PWR_CHAN[1] - 1.5, 30.0, (v.PWR_CHAN[2] + v.PWR_CHAN[3]) / 2 + 1.0)}
res["fit_cut"] = finish(p, "fit_cut", P, {"pos": [(190, 250, 250), (0, -5, 8), (0, 0, 1)], "zoom": 1.3})

# ---------------- fit check 1b: x-ray from the front (body ghosted): the mic side ----------------
p = new()
part(p, body_mesh(), BODY, edges=False, opacity=0.22)
part(p, base_mesh(), BASE)
add_standins(p, BOARD + ["spk_speaker", "foam_mic", "sensor", "port", "mute_switch"] + WIRES)
lx, lz = v.led_xz()
r_ = v.COLLAR_OD / 2
P = {"mic": (mlx, v.YM - 1.6, mlz + r_), "mic2": (mrx, v.YM - 1.6, mrz + r_), "led": (lx, v.YM - 1.6, lz + r_),
     "sens": (pl.SENS_X, pl.SENS_Y0 + pl.SENS_GAP, 18.0), "spk": (v.SPK_X, v.SPK_Y, v.Z_SPK_TOP),
     "sw": (v.SW_X, v.CAV_Y1 - v.SW_BODY[1] / 2, v.SW_Z + v.SW_BODY[2] / 2)}
res["fit_xray"] = finish(p, "fit_xray", P, {"pos": [(-190, -280, 190), (0, 0, 14), (0, 0, 1)], "zoom": 1.3})


# ---------------- fit check 2: sections, seen from the right ----------------
def section(name, xs, pts, extra=()):
    p = new()
    keep = lambda m: clip(m, (-1, 0, 0), (xs, 0, 0))         # keep x < xs, seen from +x
    part(p, keep(body_mesh()), BODY)
    part(p, keep(base_mesh()), BASE)
    part(p, keep(stand("back")), "#55595f")
    part(p, keep(stand("bezel")), BLACK)
    for n in BOARD + ["spk_speaker", "spk_cone", "foam_mic", "foam_spk", "sensor"] + WIRES + list(extra):
        m = stand(n)
        b = m.bounds
        if b[0] < xs:
            part(p, keep(m) if b[1] > xs else m, STAND[n], edges=not n.startswith("foam"))
    res[name] = finish(p, name, pts, {"pos": [(320, 5, 40), (0, 5, 30), (0, 0, 1)], "parallel": 62})


section("fit_section", lx,
        {"led": (lx, v.YM - 1.0, lz - 4.0), "top": (lx, (v.YM + v.Y_PCB_B) / 2, v.Z_GROOVE1),
         "bot": (lx, (v.YM + v.Y_PCB_B) / 2, v.Z_BOARD0), "spk": (lx, v.SPK_Y + 10, 14),
         "grille": (lx, v.SPK_Y - 8, 0.8), "slot": (lx, -10, 30)})
section("fit_section_mic", mrx,
        {"hole": (mrx, pl.P_D0, mrz), "foam": (mrx, v.YM - 0.8, mrz + 4.0), "xiao": (mrx, v.Y_PCB_B + rs.XIAO_DROP, 24),
         "pcb": (mrx, v.Y_PCB_B, 32.0), "usr": (mrx, v.Y_FRONT_IN - 0.3, 6.0)})


# ---------------- parts diagrams ----------------
def flip(m, dz=0.0):
    """Desk frame -> the body's upside-down frame (its print orientation), lifted dz."""
    m = m.copy()
    q = m.points.copy()
    m.points = np.c_[q[:, 0], -q[:, 1], v.P_H - q[:, 2] + dz]
    return m


def fpt(x, y, z, dz=0.0):
    return (x, -y, v.P_H - z + dz)


CAM_IN = {"pos": [(140, 190, 330), (0, -12, 20), (0, 0, 1)], "zoom": 1.25}
BODY_STL = load(v.PRINT_NAMES["plinth"] + ".stl")

# step A: the empty body upside down, inserts above their holes
p = new()
part(p, BODY_STL, BODY)
part(p, flip(stand("inserts"), 12.0), BRASS)
part(p, flip(stand("mute_switch")), STAND["mute_switch"])
bs = v.BASE_SCREWS
P = {"ins": fpt(*bs[0], pl.BASE_T, 12), "ins2": fpt(*bs[2], pl.BASE_T, 12), "ins3": fpt(*bs[6], pl.BASE_T, 12),
     "ins4": fpt(*bs[4], pl.BASE_T, 12), "room": fpt(10.0, -26.0, pl.BASE_T),
     "spk": fpt(v.SPK_X, v.SPK_Y + 10, v.Z_SPK_TOP), "chan": fpt(34.5, v.CAV_Y0, 9.0),
     "chan2": fpt(-19.5, v.CAV_Y0_SPK, 16.0), "sens": fpt(pl.SENS_X, pl.SENS_Y0 + 6.0, pl.BASE_T),
     "rear": fpt(pl.PORT_X, pl.port_y0(), pl.BASE_T),
     "sw": fpt(v.SW_X, v.CAV_Y1 - v.SW_BODY[1] - v.SW_LUG_L / 2, v.SW_Z - v.SW_BODY[2] / 2 + 1.0)}
res["step_a"] = finish(p, "step_a", P, {"pos": [(-150, 170, 330), (0, -12, 20), (0, 0, 1)], "zoom": 1.25})


# step B: the board room from behind (body cut just behind it), the board pulled back out of it
def front_mesh():
    import cadquery as cq
    path = os.path.join(RAW, "body_front.stl")
    with v.voice():
        b = v.body().intersect(pl._box(-60, 60, -60, v.BOARD_CAV[3] - 0.05, -1, 50))
    cq.exporters.export(b, path, tolerance=0.05, angularTolerance=0.1)
    return pv.read(path)


EXB, EXZ = 4.0, 46.0                             # the board lifted up and back out of its room
p = new()
part(p, front_mesh(), BODY)
for n in BOARD:
    part(p, stand(n).translate((0, EXB, EXZ), inplace=False), STAND[n])
part(p, stand("foam_mic").translate((0, 7.0, 0), inplace=False), FOAM, edges=False)
part(p, stand("sensor"), SENSOR)
x0, x1 = v.pcb_x()
ex = lambda q: (q[0], q[1] + EXB, q[2] + EXZ)
P = {"foam": (mlx, v.YM + 7, mlz + 4.0), "foam2": (lx, v.YM + 7, lz + 4.0), "foam3": (mrx, v.YM + 7, mrz + 4.0),
     "collar": (max(mlx, mrx) + 3.6, v.Y_FRONT_IN + 0.6, mlz + 2.6), "groove": (0.0, (v.YM + v.Y_PCB_B) / 2, v.Z_CEIL),
     "end": (x0 - v.END_CLR - 0.4, v.Y_PCB_B - 0.1, 10.0), "end2": (x1 + v.END_CLR + 0.4, v.Y_PCB_B - 0.1, 8.0),
     "relief": (*_xz3(v.at(rs.BTN_USR), v.Y_FRONT_IN), ), "xport": (v.CAV_X, v.xiao_usb_mouth()[1], zu),
     "board": ex((-5.0, v.Y_PCB_B + rs.CAP_H, 30.0)), "xiao": ex((38.0, v.Y_PCB_B + rs.XIAO_DROP, 18.0)),
     "pads": ex((47.1, v.Y_PCB_B + rs.XIAO_DROP - 3.3, 27.8)),
     "sens": (pl.SENS_X, pl.SENS_Y0 + pl.SENS_GAP + 1.6, 19.0)}
res["step_b"] = finish(p, "step_b", P, {"pos": [(60, 210, 85), (8, -26, 38), (0, 0, 1)], "zoom": 1.25})

# step C: the speaker goes in cone up (in this upside-down view), lead into the board's connector; gasket on its face;
# the power pair from the XIAO back through its channel
p = new()
part(p, BODY_STL, BODY)
part(p, flip(stand("inserts")), BRASS)
for n in BOARD + WIRES + ["mute_switch"]:
    part(p, flip(stand(n)), STAND[n])
part(p, flip(stand("spk_speaker"), 40.0), RSPK)
part(p, flip(stand("spk_cone"), 40.0), "#555a60")
part(p, flip(stand("foam_spk"), 62.0), FOAM, edges=False)
P = {"spk": fpt(v.SPK_X + rs.SPK[0] / 2, v.SPK_Y, 14, 40), "gasket": fpt(v.SPK_X + rs.SPK[0] / 2, v.SPK_Y + 10,
                                                                          v.SPK_FLOOR, 62),
     "ear": fpt(v.SPK_X, v.SPK_Y - rs.SPK_EAR_PITCH / 2 + 3.0, v.Z_CONE + 5, 40),
     "lead": fpt(-19.5, v.CAV_Y0_SPK - 0.3, 14.5), "pwr": fpt(33.5, v.CAV_Y0 + 3.0, 7.5),
     "mute": fpt(v.PWR_CHAN[1] - 1.5, 30.0, 8.0)}
res["step_c"] = finish(p, "step_c", P, CAM_IN)

# ---------------- the base from above, with the speaker's gasket and the screws under it ----------
p = new()
part(p, base_mesh(), BASE)
EXD = 18
bsm = stand("base_screws").translate((0, 0, -EXD), inplace=False)
part(p, bsm, STEEL)
w, h_, _ = rs.SPK
gasket = pv.Box(bounds=(v.SPK_X - w / 2, v.SPK_X + w / 2, v.SPK_Y - h_ / 2, v.SPK_Y + h_ / 2, 12, 13.5))
hole = pv.Cylinder(center=(v.SPK_X, v.SPK_Y, 12.75), direction=(0, 0, 1), radius=rs.SPK_CONE_D / 2 + 0.5, height=3,
                   resolution=64)
gasket = gasket.triangulate().boolean_difference(hole.triangulate())
part(p, gasket, FOAM, edges=False)
part(p, stand("feet").translate((0, 0, -EXD - 10 + v.FEET_H / 2), inplace=False), FOAM)
(fx0, fx1, fy0, _), (rx0, rx1, ry0, ry1) = v.rim_notches()
P = {"bscr": (48.2, 48, -EXD + 0.5), "bscr2": (bs[0][0], bs[0][1], -EXD + 0.5),
     "gasket": (v.SPK_X + w / 2, v.SPK_Y, 13.5), "grille": (v.SPK_X, v.SPK_Y + 10, v.SPK_FLOOR),
     "groove": (0.0, (v.YM + v.Y_PCB_B) / 2, v.Z_BOARD0), "tab": (20.0, fy0 + 0.5, pl.BASE_T),
     "tab2": ((rx0 + rx1) / 2, (ry0 + ry1) / 2, pl.BASE_T),
     "feet": (38, -24, -EXD - 10 - v.FEET_H / 2), "feet2": (-38, -24, -EXD - 10 - v.FEET_H / 2),
     "recess": (v.SPK_X - w / 2 - 0.4, v.SPK_Y - 20, pl.BASE_T)}
res["parts_base"] = finish(p, "parts_base", P, {"pos": [(170, -200, 230), (0, 10, 0), (0, 0, 1)], "zoom": 1.25})

# ---------------- the TPU parts, as printed ----------------
p = new()
tf = load(v.TPU_NAMES["feet"] + ".stl").translate((-75, -10, 0), inplace=False)
ts = load(v.TPU_NAMES["seals"] + ".stl").translate((-44, 30, 0), inplace=False)
tg = load(v.TPU_NAMES["gasket"] + ".stl").translate((28, 0, 0), inplace=False)
for m in (tf, ts, tg):
    part(p, m, "#45494f")
d_, h_f = v.TPU_FOOT
P = {"tfeet": (-75 + d_ / 2, -10 - d_ / 2 + 1, h_f), "tseal": (-44 + v.SEAL_LIP[1], 30, v.SEAL_H),
     "tseal2": (-44 + 2 * (2 * v.SEAL_R[1] + 4) - v.SEAL_LIP[1], 30, v.SEAL_H),
     "tgasket": (28 + w / 2 - 2, 0, v.GASKET_T), "tlip": (28 + v.GASKET_LIP[0] * 0.7, v.GASKET_LIP[0] * 0.7,
                                                          v.GASKET_T + v.GASKET_LIP[2])}
res["tpu"] = finish(p, "tpu", P, {"pos": [(30, -160, 170), (-15, 8, 0), (0, 0, 1)], "zoom": 1.3})

# ---------------- annotated images ----------------
# (render, [(point id, label offset, starts a new number)]): an entry that doesn't start a new number repeats the last.
# Numbers follow the keys in docs/voice-plinth.md.
CALLOUTS = [
    ("back", "voice_back", [("sw", (40, -45), 1), ("label", (40, 40), 1), ("rear", (-40, -40), 1),
                            ("feet", (45, 30), 1)]),
    ("tpu", "voice_tpu_parts", [("tfeet", (-40, -40), 1), ("tseal", (-30, -50), 1), ("tseal2", (30, -50), 0),
                                ("tgasket", (45, 30), 1), ("tlip", (40, -45), 1)]),
    ("front", "voice_front", [("mic_l", (-40, 40), 1), ("mic_r", (40, 40), 0),
                              ("sens", (-45, 40), 1)]),
    ("fit_cut", "voice_fit_cut", [("board", (-40, -45), 1), ("xiao", (45, -40), 1),
                                  ("spk", (-40, -40), 1), ("wpwr", (45, 30), 1),
                                  ("sens", (-45, -30), 1), ("rear", (-40, 40), 1), ("sw", (40, -40), 1),
                                  ("wmute", (45, 35), 1)]),
    ("fit_xray", "voice_fit_xray", [("mic", (-30, -50), 1), ("mic2", (40, -45), 0), ("led", (10, -55), 1),
                                    ("sens", (-45, 30), 1), ("spk", (-45, -30), 1), ("sw", (45, -30), 1)]),
    ("fit_section", "voice_fit_section", [("led", (-40, 30), 1), ("top", (-40, -35), 1), ("bot", (-40, 35), 0),
                                          ("spk", (40, -20), 1), ("grille", (40, 30), 1), ("slot", (40, -40), 1)]),
    ("fit_section_mic", "voice_fit_section_mic", [("hole", (-45, 0), 1), ("foam", (-40, -40), 1),
                                                  ("pcb", (40, -40), 1), ("xiao", (45, 20), 1),
                                                  ("usr", (-40, 40), 1)]),
    ("step_a", "voice_step_a", [("ins", (40, 30), 1), ("ins2", (-40, -30), 0), ("ins3", (-40, 30), 0),
                                ("ins4", (40, 30), 0), ("room", (45, -30), 1), ("spk", (-40, 40), 1),
                                ("chan", (40, -40), 1), ("chan2", (-40, -40), 0), ("sens", (40, 40), 1),
                                ("rear", (-40, 30), 1), ("sw", (40, 40), 1)]),
    ("step_b", "voice_step_b", [("collar", (-30, -50), 1), ("foam", (-40, 40), 1), ("foam2", (0, 50), 0),
                                ("foam3", (40, 40), 0), ("groove", (-45, -30), 1), ("end", (-45, 30), 1),
                                ("end2", (45, 30), 0), ("relief", (40, 40), 1), ("xport", (50, 10), 1),
                                ("board", (-40, -40), 1), ("xiao", (45, -20), 1), ("pads", (45, -40), 1),
                                ("sens", (-45, 30), 1)]),
    ("step_c", "voice_step_c", [("spk", (-50, 20), 1), ("ear", (45, 20), 1), ("gasket", (45, -20), 1),
                                ("lead", (-50, -30), 1), ("pwr", (50, 30), 1), ("mute", (50, -30), 1)]),
    ("parts_base", "voice_parts_base", [("bscr", (45, 20), 1), ("bscr2", (45, 20), 0),
                                        ("recess", (-50, -20), 1), ("gasket", (50, -20), 1), ("grille", (40, 40), 1),
                                        ("groove", (-40, -40), 1), ("tab", (-30, 45), 1), ("tab2", (40, 40), 0),
                                        ("feet", (45, 20), 1), ("feet2", (-45, 20), 0)]),
]
RED_RGB = (193, 18, 31)
FONT = ImageFont.truetype(os.path.join(REPO, "assets", "roboto_medium.ttf"), 28)


def annotate(src, dst, marks, pts):
    im = Image.open(os.path.join(RAW, src + ".png")).convert("RGB")
    d = ImageDraw.Draw(im)
    num = 0
    anchors = [pts[pid] for pid, _, _ in marks]
    labels = [[x + ox * 1.6, y + oy * 1.6] for (x, y), (_, (ox, oy), _) in zip(anchors, marks)]
    W, H = im.size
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
for name in ("outside_front", "outside_back"):
    Image.open(os.path.join(RAW, name + ".png")).convert("RGB").save(os.path.join(OUT, f"voice_{name}.png"),
                                                                    optimize=True)
print("wrote", OUT)
