# Copyright (c) 2026 TaskTask LLC
# SPDX-License-Identifier: MIT
"""Parts diagrams for the parts family (docs/parts-family/img/parts_*.png): one exploded, shaded render per assembly
(small, medium and full plinth; the 4.3-inch and the 7B display enclosures), every printed part, screw, insert, board
and small part numbered, with the key drawn beside the render. Shapes come from the CadQuery model (family.py and the
modules behind it); screws and inserts are drawn at their real sizes on their real axes.

    cd enclosure
    pip install pyvista pillow                    # on top of requirements.txt
    python render_parts.py [OUT_DIR]              # NS_PLINTH_INSERT=4.2x4 for the 4.2-insert variant's key
"""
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
import plinth as pl
import plinth_flex as f
import plinth_voice as v
import respeaker_flex as fx
import slab as s
import slab7 as s7

pv.OFF_SCREEN = True
HERE = os.path.dirname(os.path.abspath(__file__))
REPO = os.path.dirname(HERE)
OUT = sys.argv[1] if len(sys.argv) > 1 else os.path.join(REPO, "docs", "parts-family", "img")
RAW = os.path.join(HERE, "out", "family", "parts")
os.makedirs(OUT, exist_ok=True)
os.makedirs(RAW, exist_ok=True)
W, H, KEY_W = 1500, 1150, 760

BLACK = "#3a3d42"; BACKC = "#55595f"; BODY = "#8a8f96"; BASE = "#6f8fae"; BRASS = "#d4a63a"; STEEL = "#b4bcc6"
PCB = "#2f6db5"; GLASS = "#1b2430"; TPU = "#2b2b2b"; WIRE_R = "#c1121f"; WIRE_Y = "#e9b10a"; SENS = "#2a8f4f"
SPKC = "#444a52"; WHITE = "#e8e8e8"
FONT = ImageFont.truetype(os.path.join(REPO, "assets", "roboto_medium.ttf"), 26)
FONT_K = ImageFont.truetype(os.path.join(REPO, "assets", "roboto_medium.ttf"), 23)
FONT_T = ImageFont.truetype(os.path.join(REPO, "assets", "roboto_medium.ttf"), 32)
RED = (193, 18, 31)
_n = [0]


# ---------------------------------------------------------------- meshes
def mesh(shape):
    if isinstance(shape, pv.PolyData):
        return shape
    if not any(x.Volume() > 1e-6 for x in shape.solids().vals()):
        return pv.PolyData()
    _n[0] += 1
    path = os.path.join(RAW, f"m{_n[0]}.stl")
    cq.exporters.export(shape, path, tolerance=0.05, angularTolerance=0.15)
    return pv.read(path)


def cyl(c, d, r, h):
    d = np.array(d, float) / np.linalg.norm(d)
    return pv.Cylinder(center=np.array(c, float) + d * h / 2, direction=d, radius=r, height=h, resolution=36)


def insert(face, into, od=hw.INSERT_OD, L=hw.INSERT_LEN):
    """A heat-set insert, its flush face centred on `face`, running `into` the part."""
    return cyl(face, into, od / 2, L)


def screw(head_floor, up, L, hd=hw.BH_HEAD_D, hh=hw.BH_HEAD_H, sd=3.0):
    """A button head: its underside on head_floor, the shank running `up` (toward the thread)."""
    up = np.array(up, float) / np.linalg.norm(up)
    return cyl(np.array(head_floor) - up * hh, up, hd / 2, hh).merge(cyl(head_floor, up, sd / 2, L))


def merge(ms):
    out = pv.PolyData()
    for m in ms:
        if m.n_points:
            out = out.merge(m)
    return out


def mv(m, t):
    return m.translate(tuple(float(x) for x in t), inplace=False)


# ---------------------------------------------------------------- render + key
def render(name, title, items, view, up=(0, 0, 1), zoom=1.0):
    """items: (qty, text, mesh, colour, anchor or None). Writes OUT/name.png: the render with numbered callouts and the
    key beside it."""
    p = pv.Plotter(off_screen=True, window_size=(W, H), lighting="none")
    p.set_background("white")
    p.add_light(pv.Light(light_type="headlight", intensity=0.55))
    p.add_light(pv.Light(position=(1, 1, 2), focal_point=(0, 0, 0), light_type="camera light", intensity=0.55))
    p.add_light(pv.Light(position=(-1, 0.4, 0.6), focal_point=(0, 0, 0), light_type="camera light", intensity=0.25))
    for _, _, m, col, _ in items:
        if not m.n_points:
            continue
        p.add_mesh(m, color=col, smooth_shading=False, specular=0.25, specular_power=20, ambient=0.2, diffuse=0.8)
        fe = m.extract_feature_edges(feature_angle=35, boundary_edges=False, non_manifold_edges=False,
                                     manifold_edges=False)
        if fe.n_points:
            p.add_mesh(fe, color="#15171a", line_width=1.0)
    p.view_vector(view, viewup=up)
    p.reset_camera()
    p.camera.zoom(zoom)
    try:
        p.enable_anti_aliasing("ssaa")
    except Exception:
        pass
    p.render()
    pts = []
    drawn = [i for i, it in enumerate(items) if it[2].n_points or it[4] is not None]
    for _, _, m, _, a in (items[i] for i in drawn):
        if a is None:
            a = nearest_point(m, p)
        c = vtk.vtkCoordinate()
        c.SetCoordinateSystemToWorld()
        c.SetValue(*map(float, a))
        dsp = c.GetComputedDoubleDisplayValue(p.renderer)
        pts.append([dsp[0], H - dsp[1]])
    raw = os.path.join(RAW, name + ".png")
    p.screenshot(raw)
    p.close()

    im = Image.open(raw).convert("RGB")
    key_h = 90 + sum(28 * len(wrap(f"{q} {tx}", 50)) + 14 for q, tx, _, _, _ in items) + 30
    canvas = Image.new("RGB", (W + KEY_W, max(H, key_h)), "white")
    canvas.paste(im, (0, 0))
    d = ImageDraw.Draw(canvas)
    cx, cy = np.mean([q[0] for q in pts]), np.mean([q[1] for q in pts])
    labels = []
    for x, y in pts:
        dx, dy = x - cx, y - cy
        n = math.hypot(dx, dy) or 1.0
        labels.append([x + dx / n * 70, y + dy / n * 70])
    for _ in range(400):
        moved = False
        for i, li in enumerate(labels):
            for j, q in enumerate(labels + pts):
                if j == i:
                    continue
                need = 56.0 if j < len(labels) else 30.0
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
            li[1] = min(max(li[1], 80), H - 30)
        if not moved:
            break
    for num, ((x, y), (lx, ly)) in zip([i + 1 for i in drawn], zip(pts, labels)):
        d.line([(x, y), (lx, ly)], fill=RED, width=3)
        d.ellipse([x - 5, y - 5, x + 5, y + 5], fill=RED)
        d.ellipse([lx - 23, ly - 23, lx + 23, ly + 23], fill=RED)
        d.text((lx, ly), str(num), fill="white", font=FONT, anchor="mm")
    d.text((36, 28), title, fill=(30, 30, 30), font=FONT_T)
    # key
    x0, y = W + 10, 90
    d.line([(W, 70), (W, max(H, key_h) - 40)], fill=(210, 210, 210), width=2)
    for num, (qty, text, _, col, _) in enumerate(items, 1):
        d.ellipse([x0, y - 16, x0 + 32, y + 16], fill=RED if num - 1 in drawn else (150, 150, 150))
        d.text((x0 + 16, y), str(num), fill="white", font=FONT_K, anchor="mm")
        d.rectangle([x0 + 42, y - 9, x0 + 60, y + 9], fill=col, outline=(30, 30, 30))
        lines = wrap(f"{qty}  {text}" + ("" if num - 1 in drawn else " (not drawn)"), 50)
        for k, ln in enumerate(lines):
            d.text((x0 + 72, y + k * 28), ln, fill=(30, 30, 30), font=FONT_K, anchor="lm")
        y += 28 * len(lines) + 14
    canvas.save(os.path.join(OUT, name + ".png"), optimize=True)
    print("wrote", name, "items", len(items), "key ends at", y)


def wrap(t, n):
    out, line = [], ""
    for w_ in t.split():
        if len(line) + len(w_) + 1 > n and line:
            out.append(line)
            line = w_
        else:
            line = (line + " " + w_).strip() if line else w_
    out.append(line)
    return out


def nearest_point(m, p):
    """An anchor on the part's side facing the camera: for a group (screws, inserts) the nearest one's middle, for a
    big part a point between its centre and its nearest corner."""
    cam = np.array(p.camera.position)
    pts = np.asarray(m.points)
    dist = np.linalg.norm(pts - cam, axis=1)
    near = pts[np.argmin(dist)]
    size = np.linalg.norm(np.array(m.bounds[1::2]) - np.array(m.bounds[::2]))
    if m.n_points and m.connectivity().n_cells and m.connectivity()["RegionId"].max() > 0:
        loc = pts[np.linalg.norm(pts - near, axis=1) < 5.0]
        return loc.mean(axis=0)
    a = near + (np.array(m.center) - near) * 0.35 if size > 40 else np.array(m.center)
    return pts[np.argmin(np.linalg.norm(pts - a, axis=1))]          # on the part itself


# ---------------------------------------------------------------- plinths
def plinth_diagram(kind):
    access = kind != "small"
    pp = fam.build_plinth(kind, access=True) if kind == "small" else fam.build_plinth(kind)
    st = fam.standins(kind)
    BZ = {"small": 62.0, "medium": 78.0, "full": 100.0}[kind]          # body lifted
    IZ = 30.0 if kind == "small" else 38.0           # parts inside, lifted
    items = []
    with fam.plinth(kind):
        if kind == "small":
            pl.ACCESS_HOLES = True
        base_n, bs_l = len(pl.BASE_SCREWS), pl.BS_L
        ins_od, ins_l = hw.PLINTH_INSERT_OD, hw.PLINTH_INSERT_LEN
        name = {"small": "nightstand_plinth", "medium": "nightstand_plinth_medium",
                "full": "nightstand_plinth_full"}[kind]
        items.append(("1 x", f"body, printed ({name}.stl)", mv(mesh(pp["plinth"]), (0, 0, BZ)), BODY, None))
        bname = "nightstand_plinth_base_access" if kind == "small" else name + "_base"
        items.append(("1 x", f"base, printed ({bname}.stl; access holes for the joint screws)", mesh(pp["base"]),
                      BASE, None))
        # base inserts in the body, base screws up through the base
        ins = merge([insert((x, y, pl.BASE_T + BZ - 14), (0, 0, 1), ins_od, ins_l) for x, y in pl.BASE_SCREWS])
        items.append((f"{base_n} x", f"M3 heat-set insert {ins_od:g} OD x {ins_l:g}, in the body's base seats",
                      ins, BRASS, None))
        scr = merge([screw((x, y, pl.BS_CBORE_H - 26), (0, 0, 1), bs_l) for x, y in pl.BASE_SCREWS])
        items.append((f"{base_n} x", f"M3 x {bs_l:g} button head (ISO 7380), base -> body", scr, STEEL, None))
        # the joint screws: along their axes, out below the counterbores
        js = []
        for cb, dvec in pl.screw_lines():
            dd = np.array([dvec.x, dvec.y, dvec.z])
            c0 = np.array([cb.x, cb.y, cb.z])
            js.append(screw(c0 + dd * ((c0[2] + 34.0) / -dd[2]), -dd, pl.SCREW_L))   # head 34 below the desk
        items.append(("2 x", "M3 x 12 button head: plinth -> the slab's tongue inserts (in from below, through "
                      "the base's access holes)", merge(js), STEEL, None))
        # rear USB-C socket and its M2 screws
        port = mv(mesh(pl.port_box()), (0, 28, BZ))
        items.append(("1 x", "USB-C panel receptacle (plate 20.1 x 6.7), rear", port, "#2b2b2b", None))
        m2 = merge([screw((x, pl.P_D1 + 44, pl.PORT_ZC + BZ), (0, -1, 0), pl.PORT_SCREW[1], hd=3.8, hh=1.3,
                          sd=2.0) for x in pl.port_screw_xs()])
        items.append(("2 x", "M2 x 8 pan or button head, self-tapping: socket plate -> back wall", m2, STEEL, None))
        items.append(("1 x", "VEML7700 light sensor module (16.5 x 16.6)", mv(mesh(pl.sensor_board_box()),
                                                                                   (pl.P_W / 2 + 30 - pl.SENS_X, 0,
                                                                                    IZ)), SENS, None))
    if kind == "small":
        cab = st
        items.append(("1 x", "JST-SH 1.0 4-pin pigtail, P4 -> sensor (black GND, red 3.3 V, blue IO17, yellow IO18)",
                      mv(mesh(cab["lead"]), (0, 0, IZ)), WIRE_Y, None))
        items.append(("1 x", "MX1.25 4-pin cable, P1 -> socket (5V and GND only)", mv(mesh(cab["ribbon"]
                      .intersect(pl._box(-200, 200, -200, 200, -10, 30))), (0, 0, IZ)), WIRE_R, None))
        feet = merge([cyl((x, y, -18), (0, 0, 1), 5.0, 2.5) for x, y in pl.FEET])
        items.append(("4 x", "10 mm stick-on bumper, in the base's recesses", feet, TPU, None))
        items.append(("~290 g", "steel shot (or washers) in the body's two ballast pockets", pv.PolyData(),
                      "#777777", None))
    elif kind == "medium":
        brd = merge([mesh(st[k]) for k in st if k.startswith("board_")])
        items.append(("1 x", "Seeed ReSpeaker Lite with XIAO ESP32-S3 (82 x 34)", mv(brd, (0, 0, IZ)), PCB, None))
        items.append(("1 x", "Seeed mono enclosed speaker 4R 5W (44.6 x 49.6 x 22)",
                      mv(merge([mesh(st["spk_speaker"]), mesh(st["spk_cone"])]), (0, 0, IZ - 10)), SPKC, None))
        items.append(("3 x", "TPU seal ring (voice_tpu_seal_rings.stl), glued on the PCB round the mics and LEDs",
                      mv(mesh(st["foam_mic"]), (0, -14, IZ)), TPU, None))
        items.append(("1 x", "TPU speaker gasket (voice_tpu_speaker_gasket.stl)", mv(mesh(st["foam_spk"]),
                                                                                     (0, 0, IZ - 22)), TPU, None))
        items.append(("1 x", "MTS-102 mini toggle (mute) with M6 nut and lock washer, back face",
                      mv(mesh(st["mute_switch"]), (0, 26, BZ)), "#9a9a9a", None))
        wires = merge([mesh(st[k]) for k in st if k.startswith("wire_")])
        items.append(("1 set", "wires: 5 V pair XIAO -> socket, speaker lead, mute pair", mv(wires, (0, 0, IZ)),
                      WIRE_R, None))
        items.append(("1 x", "JST-SH 1.0 4-pin pigtail, XIAO -> sensor (black GND, red 3.3 V, blue, yellow)",
                      pv.PolyData(), WIRE_Y, None))
        items.append(("4 x", "TPU foot (voice_tpu_feet.stl), pressed into the base's recesses",
                      mv(mesh(st["feet"]), (0, 0, -12)), TPU, None))
    else:
        strip = merge([mesh(st[k]) for k in st if k.startswith("strip_")])
        items.append(("1 x", "reSpeaker Flex mic strip, Linear-4 (110 x 11) [sizes partly photo-estimated]",
                      mv(strip, (0, -10, BZ + 34)), PCB, None))
        core = merge([mesh(st[k]) for k in st if k.startswith("core_")])
        items.append(("1 x", "reSpeaker Flex core board with XIAO ESP32-S3 (70.5 x 52.2) [estimate: measure]",
                      mv(core, (0, 0, IZ + 10)), "#3d7cc4", None))
        items.append(("1 x", "FPC, 24-pin, 20 cm (supplied), strip -> core board", mv(mesh(st["fpc"]), (0, 0, IZ + 10)),
                      "#d98c1f", None))
        items.append(("1 x", "TPU strip gasket 0.6 (nightstand_plinth_full_strip_gasket_tpu.stl)",
                      mv(mesh(st["gasket"]), (0, -10, BZ + 22)), TPU, None))
        with f.flex():
            bi, bsc = [], []
            z0 = f.CORE_Z0 + fx.CORE_T
            for hx, hy in fx.CORE_HOLES:
                x, y, _ = f.core_pt(hx, hy, 0)
                bi.append(insert((x, y, z0 + IZ + 10 + 14), (0, 0, 1), hw.PLINTH_INSERT_OD, hw.PLINTH_INSERT_LEN))
                bsc.append(screw((x, y, f.CORE_Z0 + IZ + 10 - 14), (0, 0, 1), 8.0))
        items.append(("4 x", f"M3 heat-set insert {hw.PLINTH_INSERT_OD:g} OD x {hw.PLINTH_INSERT_LEN:g}, in the "
                      "bosses under the top", merge(bi), BRASS, None))
        items.append(("4 x", "M3 x 8 button head, up through the core board into the bosses", merge(bsc), STEEL,
                      None))
        items.append(("1 x", "Seeed mono enclosed speaker 4R 5W", mv(merge([mesh(st["spk_speaker"]),
                                                                            mesh(st["spk_cone"])]), (0, 0, IZ - 14)),
                      SPKC, None))
        with v.voice():
            sg = v.foam()["foam_spk"].translate((f.SPK_X - v.SPK_X, f.SPK_Y - v.SPK_Y, 0))
        items.append(("1 x", "TPU speaker gasket (voice_tpu_speaker_gasket.stl)", mv(mesh(sg), (0, 0, IZ - 26)), TPU,
                      None))
        items.append(("1 x", "MTS-102 mini toggle (mute) with M6 nut and lock washer, back face",
                      mv(mesh(st["mute_switch"]), (0, 26, BZ)), "#9a9a9a", None))
        items.append(("1 set", "wires: 5 V pair XIAO -> socket; JST-SH pigtail XIAO -> sensor (black GND, red 3.3 V, "
                      "blue, yellow)", pv.PolyData(), WIRE_R, None))
        items.append(("4 x", "TPU foot (voice_tpu_feet.stl)", mv(mesh(st["feet"]), (0, 0, -12)), TPU, None))
    title = {"small": "Small plinth (light sensor): every part",
             "medium": "Medium plinth (ReSpeaker Lite + speaker): every part",
             "full": "Full plinth (reSpeaker Flex + speaker): every part - DO NOT PRINT YET"}[kind]
    # drop the placeholder (not drawn) items' anchors to the nearest sensible point; they keep their key line
    render(f"parts_{kind}", title, items, view=(0.8, 1.0, 0.35), zoom=1.15)


# ---------------------------------------------------------------- displays (board frame: z toward the back cover)
def display_43():
    sl = s.build()
    EB, EK, ES = -55.0, 45.0, 85.0
    items = [("1 x", "bezel, printed (nightstand_bezel.stl)", mv(mesh(sl["bezel"]), (0, 0, EB)), BLACK, None),
             ("1 x", "back cover with the tongue, printed (nightstand_back.stl)", mv(mesh(sl["back"]), (0, 0, EK)),
              BACKC, None)]
    pcb = mesh(s._box(0, b.PCB_W, 0, b.PCB_H, -b.PCB_T, 0))
    dcx, dcy, dw, dh = b.display_rect()
    disp = mesh(s._box(dcx - dw / 2, dcx + dw / 2, dcy - dh / 2, dcy + dh / 2, b.Z_GLASS, -b.PCB_T))
    items.append(("1 x", "Sunton ESP32-8048S043C (4.3-inch, 800 x 480)", merge([pcb, disp]), PCB, None))
    scr = merge([screw((x, y, s.HEAD_SEAT + ES), (0, 0, -1), s.SCREW_L) for x, y in s.BOSSES])
    items.append(("4 x", "M3 x 10 button head, back cover -> bezel bosses (self-tapping)", scr, STEEL, None))
    ti = merge([insert((x, s.TONGUE_Y0 - 14, s.INSERT_Z + EK), (0, 1, 0)) for x in s.INSERT_X])
    items.append(("2 x", "M3 heat-set insert 5 OD x 6, in the tongue's end face (joint J1)", ti, BRASS, None))
    items.append(("1 x", "MX1.25 4-pin cable on P1 (power, out through the tongue's channel)",
                  mv(mesh(s.power_path()), (0, 0, 12)), WIRE_R, None))
    items.append(("1 x", "JST-SH 1.0 4-pin pigtail on P4 (light sensor)", mv(mesh(s.p4_plug()), (0, 0, 12)), WIRE_Y,
                  None))
    render("parts_43", "4.3-inch display enclosure (Sunton): every part", items, view=(0.35, -1.0, 0.5),
           up=(0, 0, 1), zoom=1.05)


def display_7b():
    sl = s7.build()
    st = s7.standins()
    EB, EK, ES = -60.0, 50.0, 95.0
    items = [("1 x", "bezel, printed (nightstand_7b_bezel.stl)", mv(mesh(sl["bezel"]), (0, 0, EB)), BLACK, None),
             ("1 x", "back cover with the tongue and the full-width foot, printed (nightstand_7b_back.stl)",
              mv(mesh(sl["back"]), (0, 0, EK)), BACKC, None),
             ("1 x", "Waveshare ESP32-S3-Touch-LCD-7B: glass, panel and board",
              merge([mesh(st["glass"]), mesh(st["panel"]), mesh(st["pcb"]), mesh(st["flex"])]), PCB, None)]
    ins = merge([insert((x, y, s7.Z_SPLIT + EB + 14), (0, 0, -1)) for x, y in s7.SCREWS])
    items.append(("6 x", "M3 heat-set insert 5 OD x 6, in the bezel frame", ins, BRASS, None))
    scr = merge([screw((x, y, s7.HEAD_SEAT + ES), (0, 0, -1), s7.SCREW_L) for x, y in s7.SCREWS])
    items.append(("6 x", "M3 x 16 button head, back cover -> bezel inserts", scr, STEEL, None))
    ti = merge([insert((x, s.TONGUE_Y0 - 14, s.INSERT_Z + EK), (0, 1, 0)) for x in s.INSERT_X])
    items.append(("2 x", "M3 heat-set insert 5 OD x 6, in the tongue's end face (joint J1)", ti, BRASS, None))
    items.append(("4 x", "VHB pad, 0.5 mm (3M 4905), 20 x 6, on the bezel's ledge under the glass",
                  mv(mesh(st["tape"]), (0, 0, 14)), WHITE, None))
    bscr = merge([screw((x, y, s7.BACKUP_SEAT + ES), (0, 0, -1), s7.BACKUP_L) for x, y in s7.backups()])
    items.append(("4 x", "M3 x 16 button head, backup only: back cover standoffs -> the panel's M3 points", bscr,
                  "#8fa0b3", None))
    items.append(("1 x", "PH2.0 lead on the power header (J9), out through the tongue's channel",
                  mv(mesh(st["lead_power"]), (0, 0, 22)), WIRE_R, None))
    items.append(("1 x", "PH2.0 lead on the I2C header (H1), to the light sensor", mv(mesh(st["lead_i2c"]), (0, 0, 22)),
                  WIRE_Y, None))
    render("parts_7b", "7-inch display enclosure (Waveshare 7B): every part", items, view=(0.35, -1.0, 0.5),
           up=(0, 0, 1), zoom=1.05)


if __name__ == "__main__":
    which = [a for a in sys.argv[2:]] or ["small", "medium", "full", "43", "7b"]
    for k in which:
        if k in fam.PLINTHS:
            plinth_diagram(k)
        elif k == "43":
            display_43()
        elif k == "7b":
            display_7b()
