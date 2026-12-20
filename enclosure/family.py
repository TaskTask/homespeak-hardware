# Copyright (c) 2026 TaskTask LLC
# SPDX-License-Identifier: MIT
"""The nightstand parts family (docs/parts-family.md): three plinths and the display enclosures, all on joint J1
(joint.py). One place that names them, switches plinth.py to each plinth, builds them in the desk frame and in print
orientation, and exports every print file.

Plinths (desk frame as plinth.py: X right seen from the front, Y back, Z up):
- small:  light sensor only, 108 x 93 x 30 (plinth.py, the printed one; unchanged)
- medium: light sensor + ReSpeaker Lite + speaker, 108 x 93 x 39.2 (plinth_voice.py)
- full:   light sensor + reSpeaker Flex Linear-4 with XIAO + speaker, 116 x 93 x 40 (plinth_flex.py). Not to be printed
          until the Flex's photo-estimated sizes are measured and the echo bench test passes.
Displays:
- 4.3: Sunton ESP32-8048S043C (slab.py, printed)
- 7b:  Waveshare ESP32-S3-Touch-LCD-7B (slab7.py)

    python enclosure.py --family [OUT]      # every print file into OUT (default out/family)
"""
import contextlib
import os

import cadquery as cq

import plinth as pl
import plinth_flex as f
import plinth_voice as v
import slab as s
import slab7 as s7

PLINTHS = ("small", "medium", "full")
DISPLAYS = ("4.3", "7b")
PLINTH_W = {"small": 108.0, "medium": 108.0, "full": f.P_W}
PLINTH_H = {"small": 30.0, "medium": v.P_H, "full": f.P_H}
PRINT_OK = {"small": True, "medium": True, "full": False}   # full: after the Flex is measured and the echo test


@contextlib.contextmanager
def plinth(kind):
    """plinth.py switched to one family plinth (restored on exit)."""
    if kind == "small":
        saved = (pl.LEAD_IN, pl.ACCESS_HOLES)
        try:
            yield
        finally:
            pl.LEAD_IN, pl.ACCESS_HOLES = saved
    elif kind == "medium":
        with v.voice():
            yield
    elif kind == "full":
        with f.flex():
            yield
    else:
        raise ValueError(kind)


def build_plinth(kind, access=None):
    """{"plinth", "base"} in the desk frame. access: build the small plinth's base with the access holes."""
    with plinth(kind):
        if kind == "small":
            if access is not None:
                pl.ACCESS_HOLES = access
            return pl.build()
        return v.build() if kind == "medium" else {"plinth": f.body(), "base": f.base()}


def standins(kind):
    """The non-printed parts inside a plinth, desk frame."""
    if kind == "small":
        import enclosure as e
        return e.cables()
    return v.standins() if kind == "medium" else f.standins()


def build_display(kind):
    """{"bezel", "back"} in the board frame."""
    return s.build() if kind == "4.3" else s7.build()


def display_desk(kind, plinth_kind):
    """The display enclosure placed on a plinth (desk frame)."""
    sl = build_display(kind)
    with plinth(plinth_kind):
        return {k: pl.to_desk(p) for k, p in sl.items()}


def _upside_down(p):
    p = p.rotate((0, 0, 0), (1, 0, 0), 180)
    return p.translate((0, 0, -p.val().BoundingBox().zmin))


def print_parts():
    """Every family print file, in print orientation, by file name (without .stl)."""
    import enclosure as e
    out = dict(e.print_parts())                                  # the printed 4.3 slab and small plinth: unchanged
    out["nightstand_plinth_base_access"] = build_plinth("small", access=True)["base"]
    out.update(e.print_parts_7b())
    out.update(v.print_parts())                                  # nightstand_plinth_medium(_base)
    out.update(v.tpu_parts())
    fp = build_plinth("full")
    out["nightstand_plinth_full"] = _upside_down(fp["plinth"])
    out["nightstand_plinth_full_base"] = fp["base"]
    out["nightstand_plinth_full_strip_gasket_tpu"] = strip_gasket_print()
    return out


def strip_gasket_print():
    """The Flex strip's TPU gasket, flat on the bed."""
    with f.flex():
        g = f.gasket()
    g = g.rotate((0, 0, 0), (1, 0, 0), -90)
    bb = g.val().BoundingBox()
    return g.translate((-(bb.xmin + bb.xmax) / 2, -(bb.ymin + bb.ymax) / 2, -bb.zmin))


def export(out_dir="out/family"):
    os.makedirs(out_dir, exist_ok=True)
    names = []
    for name, part in print_parts().items():
        cq.exporters.export(part, os.path.join(out_dir, name + ".stl"), tolerance=0.05, angularTolerance=0.1)
        names.append(name)
    return names


# --- stability: the push at the picture's centre, backward, that tips each combination over its rear feet ---
INSIDE_G = {"small": [], "medium": [("ReSpeaker Lite + XIAO", 15.0), ("speaker", 40.0)],
            "full": [("Flex core + XIAO + strip", 25.0), ("speaker", 40.0)]}


def _inside_points(kind):
    import respeaker as rs
    if kind == "medium":
        return [cq.Vector(v.BOARD_X, v.YM, v.BZ), cq.Vector(v.SPK_X, v.SPK_Y, v.Z_CONE + rs.SPK[2] / 2)]
    if kind == "full":
        x, y, z = f.core_pt(0, 0, 0)
        return [cq.Vector(x, y, f.CORE_Z0), cq.Vector(f.SPK_X, f.SPK_Y, v.Z_CONE + rs.SPK[2] / 2)]
    return []


def tip_push(display, kind, plinth_parts=None, display_parts=None):
    """(push in N at the picture's centre, backward, that tips it over the rear feet; the centre of mass). Printed parts
    at ~40 % effective density (PETG 1.27, the small body wood PLA 1.15), the screen board (Sunton 40 g, 7B
    board7b.MASS_G), the boards and speaker inside, steel shot at 50 % packing in the small plinth's ballast pockets."""
    import board7b as d
    pp = plinth_parts or build_plinth(kind)
    dp = display_parts or build_display(display)
    with plinth(kind):
        items = [(p.val().Volume() * rho / 1000.0, p.val().Center()) for p, rho in (
            (pl.to_desk(dp["bezel"]), 1.27 * 0.4), (pl.to_desk(dp["back"]), 1.27 * 0.4),
            (pp["plinth"], (1.15 if kind == "small" else 1.27) * 0.4), (pp["base"], 1.27 * 0.4))]
        if display == "4.3":
            items.append((40.0, pl.to_desk_pt((s.b.CX, s.b.CY, -2.0))))
            tap_z = pl.to_desk_pt((s.b.CX, s.b.CY, s.Z_F)).z
        else:
            items.append((d.MASS_G, pl.to_desk_pt(s7.to_board(0, 0, 8.0))))
            tap_z = pl.to_desk_pt((s7.GX, s7.PIC_CY, s7.Z_F)).z
        items += [(g, p) for (_, g), p in zip(INSIDE_G[kind], _inside_points(kind))]
        if pl.BALLAST:
            for x0, x1, y0, y1, z1 in (pl.W_POCKET, pl.W_FRONT):
                m = (x1 - x0) * (y1 - y0) * (z1 - pl.BASE_T) / 1000.0 * 7.85 * 0.5
                items.append((m, cq.Vector((x0 + x1) / 2, (y0 + y1) / 2, (z1 + pl.BASE_T) / 2)))
        m = sum(i[0] for i in items)
        com = sum((i[1] * i[0] for i in items), cq.Vector(0, 0, 0)) / m
        pivot = max(y for _, y in pl.feet()) + pl.FOOT_D / 2
        return m / 1000.0 * 9.81 * (pivot - com.y) / tap_z, com, m
