# Copyright (c) 2026 TaskTask LLC
# SPDX-License-Identifier: MIT
"""Build every part, place them in the desk frame, run the checks (--check), export STLs, render PNGs (--render).
--cable builds the plinth's continuous-flat-cable variant instead of the default panel-mount socket.
--sensor=slots|skin|open picks the cover over the light sensor (default plinth.SENS_COVER, "slots"); the default export
also writes the other covers' plinth bodies as nightstand_plinth_sensor-<cover>.stl.
--voice exports the voice plinth (plinth_voice.py: ReSpeaker Lite + speaker) to out/voice/, with stand-ins of the
parts inside it for render_voice.py.
The default export also writes the 7-inch slab (slab7.py, for the Waveshare ESP32-S3-Touch-LCD-7B) next to the 4.3-inch
one: nightstand_7b_bezel.stl, nightstand_7b_back.stl, nightstand_7b_fitring.stl (the bezel's wall round the board, to
check the bracket, BOOT / RESET and the antenna before the full bezel), nightstand_7b_jointtest.stl (one corner of the
bezel / back cover lap joint, both halves) and nightstand_7b_fitcheck.stl (the glass pocket only, to check
the glass's fit before the full bezel). The plinth is the same for both slabs.
--7b writes only the 7-inch slab's STLs, plus the stand-ins render_7b.py needs (out/7b/standins/).
--family writes every print file of the parts family (family.py, docs/parts-family.md) to out/family/: the small,
medium and full plinths, the 4.3 and 7B enclosures, the TPU parts. NS_PLINTH_INSERT=4.2x4 builds the plinths' base
screw seats (and the full plinth's board seats) for 4.2-OD x 4-long M3 inserts instead of 5 x 6 (base screws M3 x 8)."""
import os
import sys

import cadquery as cq

import plinth as pl
import slab as s

COLORS = {"bezel": (0.22, 0.22, 0.25), "back": (0.34, 0.34, 0.38), "plinth": (0.72, 0.53, 0.34),
          "base": (0.45, 0.58, 0.70), "ribbon": (0.85, 0.25, 0.20), "lead": (0.95, 0.75, 0.15),
          "sensor": (0.15, 0.55, 0.30), "port": (0.6, 0.6, 0.6),
          "cover_slots": (0.72, 0.53, 0.34), "cover_skin": (0.88, 0.84, 0.74), "cover_open": (0.72, 0.53, 0.34)}
COVERS = ("slots", "skin", "open")
DEFAULT_COVER = pl.SENS_COVER


def assembly():
    sl = s.build()
    pp = pl.build()
    return {"bezel": pl.to_desk(sl["bezel"]), "back": pl.to_desk(sl["back"]),
            "plinth": pp["plinth"], "base": pp["base"]}


# print orientation: front face down (bezel), back face down (back cover), top down (plinth body), base underside down
def print_parts():
    sl = s.build()
    pp = pl.build()
    bez = sl["bezel"].translate((0, 0, -s.Z_F))
    bk = sl["back"].rotate((0, 0, 0), (1, 0, 0), 180)
    bk = bk.translate((0, 0, -bk.val().BoundingBox().zmin))
    # body upside down: the rebate and every cavity then open upward and need no support, and the visible top face
    # gets the bed finish
    pt = pp["plinth"].rotate((0, 0, 0), (1, 0, 0), 180)
    pt = pt.translate((0, 0, -pt.val().BoundingBox().zmin))
    return {"nightstand_bezel": bez, "nightstand_back": bk, "nightstand_plinth": pt,
            "nightstand_plinth_base": pp["base"]}


def _tag():
    return ("" if pl.REAR_EXIT == "port" else "_cable") + \
        ("" if pl.SENS_COVER == DEFAULT_COVER else f"_sensor-{pl.SENS_COVER}")


def _stl(part, path):
    cq.exporters.export(part, path, tolerance=0.05, angularTolerance=0.1)


def export(out_dir="out"):
    os.makedirs(out_dir, exist_ok=True)
    tag = _tag()
    for name, part in print_parts().items():
        if tag and name != "nightstand_plinth" and not (tag == "_cable" and name.startswith("nightstand_plinth")):
            continue                                    # the slab and base don't change with the variants
        _stl(part, os.path.join(out_dir, name + tag + ".stl"))
    if not tag:
        export_7b(out_dir, with_standins=False)
        # the alternative sensor covers: only the plinth body differs
        for cover in COVERS:
            if cover == DEFAULT_COVER:
                continue
            pl.SENS_COVER = cover
            try:
                _stl(print_parts()["nightstand_plinth"], os.path.join(out_dir, f"nightstand_plinth_sensor-{cover}.stl"))
            finally:
                pl.SENS_COVER = DEFAULT_COVER


PRINT_7B = {"bezel": "nightstand_7b_bezel", "back": "nightstand_7b_back", "fit": "nightstand_7b_fitcheck",
            "ring": "nightstand_7b_fitring", "joint": "nightstand_7b_jointtest"}


def _face_up(part):
    """Turn a slab part over (180 degrees about X) and set it on the bed: its back face down, its front face on top."""
    p = part.rotate((0, 0, 0), (1, 0, 0), 180)
    return p.translate((0, 0, -p.val().BoundingBox().zmin))


def _face_down(part):
    """Set a slab part on the bed as it is: its front face down (the 7B bezel on the smooth plate)."""
    return part.translate((0, 0, -part.val().BoundingBox().zmin))


def print_parts_7b():
    """The 7-inch slab in print orientation: the bezel FACE DOWN on the smooth PEI plate (2026-12-22: the front face is
    the plate's finish, no ironing; the glass ledge over the pocket prints on a PLA support interface, see
    docs/slab-7b.md), the back cover back face down, the fit-check frame face down like the bezel, the fit ring back
    face down, and the joint test's two corners side by side, each as its part prints."""
    import slab7 as s7
    sl = s7.build()
    jb, jk = s7.joint_test(sl["bezel"], sl["back"])
    jb, jk = _face_down(jb), _face_up(jk)
    bb, kb = jb.val().BoundingBox(), jk.val().BoundingBox()
    jk = jk.translate((bb.xmax + 8 - kb.xmin, bb.ymin - kb.ymin, 0))
    return {PRINT_7B["bezel"]: _face_down(sl["bezel"]), PRINT_7B["back"]: _face_up(sl["back"]),
            PRINT_7B["fit"]: _face_down(s7.fit_frame(sl["bezel"])),
            PRINT_7B["ring"]: _face_up(s7.fit_ring(sl["bezel"])),
            PRINT_7B["joint"]: jb.union(jk)}


def export_7b(out_dir="out", with_standins=True):
    """The 7-inch slab's STLs (print orientation) into out_dir, and for render_7b.py its parts and stand-ins in the
    slab's board frame (out_dir/7b/standins/board/) and on the plinth in the desk frame (.../standins/desk/)."""
    import slab7 as s7
    os.makedirs(out_dir, exist_ok=True)
    for name, part in print_parts_7b().items():
        _stl(part, os.path.join(out_dir, name + ".stl"))
    if not with_standins:
        return
    out_dir = os.path.join(out_dir, "7b")
    parts = {**s7.build(), **s7.standins()}
    pp = pl.build()
    for frame in ("board", "desk"):
        sd = os.path.join(out_dir, "standins", frame)
        os.makedirs(sd, exist_ok=True)
        for name, part in parts.items():
            _stl(part if frame == "board" else pl.to_desk(part), os.path.join(sd, name + ".stl"))
    for name, part in pp.items():
        _stl(part, os.path.join(out_dir, "standins", "desk", name + ".stl"))


def render_covers(out_dir="out"):
    """The sensor covers side by side: the front wall around the window, from the front, from inside, and cut through
    the window centre seen from above (shows the slots' louvre angle)."""
    import render as r
    os.makedirs(out_dir, exist_ok=True)
    prev = pl.SENS_COVER
    full, sect = {}, {}
    try:
        for i, cover in enumerate(COVERS):
            pl.SENS_COVER = cover
            b = pl.body()
            box = pl._box(pl.SENS_WIN_X - 8, pl.SENS_WIN_X + 8, pl.P_D0 - 0.5, pl.SENS_Y0 + 3, pl.SENS_WIN_Z - 7,
                          pl.SENS_WIN_Z + 7)
            chunk = b.intersect(box).translate((i * 20, 0, 0))
            full[f"cover_{cover}"] = chunk
            sect[f"cover_{cover}"] = b.intersect(pl._box(pl.SENS_WIN_X - 5, pl.SENS_WIN_X + 5, pl.P_D0 - 0.5,
                                                         pl.SENS_Y0 + 0.5, pl.SENS_WIN_Z - 1, pl.SENS_WIN_Z)).translate((i * 12, 0, 0))
    finally:
        pl.SENS_COVER = prev
    order = ", ".join(c + (" (default)" if c == DEFAULT_COVER else "") for c in COVERS)
    r.render_assembly(full, COLORS, os.path.join(out_dir, "plinth_sensor_covers.png"),
                      views=((5, -90, "from the front"), (5, 90, "from inside (order reversed)")),
                      title=f"Sensor covers, left to right: {order}. Skin shown in natural PETG.")
    r.render_assembly(sect, COLORS, os.path.join(out_dir, "plinth_sensor_covers_section.png"),
                      views=((90, -90, "cut at the window centre, from above (front at the bottom)"),),
                      title=f"Sensor covers in section: {order}")


def cables():
    """Stand-ins for the parts inside the plinth (desk frame), for the cutaway render."""
    gx = pl.groove_x()
    rib = pl.to_desk(s.power_path())
    xc = s.RIB_XC
    down = pl._board_box(xc - s.RIBBON_W / 2, xc + s.RIBBON_W / 2, s.TONGUE_Y0 - 60.0, s.TONGUE_Y0,
                         s.RIB_Z0, s.RIB_Z0 + s.RIBBON_T).intersect(pl._box(-200, 200, -200, 200, pl.BASE_T, 200))
    z = pl.BASE_T + 0.2
    if pl.REAR_EXIT == "cable":
        # straight runs either side of the strain-relief wave (the wave itself isn't modelled)
        y0, y1, _ = pl.sr_zone()
        out = pl._box(gx - s.RIBBON_W / 2, gx + s.RIBBON_W / 2, pl.TUN_Y0 + 6, y0, z, z + s.RIBBON_T).union(
            pl._box(gx - s.RIBBON_W / 2, gx + s.RIBBON_W / 2, y1, pl.P_D1 + 6, z, z + s.RIBBON_T))
    else:
        # the socket's round cable, from the passage foot back to the overmold (spare length coils in the slack bay)
        r = pl.PORT_CABLE_D / 2
        out = pl._box(pl.PORT_X - r, pl.PORT_X + r, pl.TUN_Y0 + 6, pl.port_y0(), pl.BASE_T, pl.BASE_T + 2 * r)
    lf = pl.lead_foot()
    by = sum(pl.LEAD_BAND_Y) / 2
    lx0, lx1 = sorted((pl.SIDE * (pl.SENS_BOARD[0] / 2 - 4), lf.x + pl.SIDE * 1.5))
    lead = pl._box(lx0, lx1, by - 1.5, by + 1.5, z, z + 2.0)
    parts = {"ribbon": rib.union(down).union(out), "lead": lead, "sensor": pl.sensor_board_box()}
    if pl.REAR_EXIT == "port":
        parts["port"] = pl.port_box()
    return parts


def render_all(out_dir="out"):
    import render as r
    os.makedirs(out_dir, exist_ok=True)
    a = assembly()
    tag = _tag()
    if not tag:
        render_covers(out_dir)
    r.render_assembly(a, COLORS, os.path.join(out_dir, f"plinth_assembled{tag}.png"),
                      views=((20, -115, "front 3/4"), (25, 60, "back 3/4"), (-55, -60, "underside")),
                      title="Nightstand: slab on the two-piece plinth")
    up = cq.Vector(*pl.desk_dir((0, 1, 0)))
    ex = {"bezel": a["bezel"].translate(up * 45 + cq.Vector(0, 0, 0)), "back": a["back"].translate(up * 45),
          "plinth": a["plinth"], "base": a["base"].translate((0, 0, -35))}
    ex.update({k: v.translate((0, 0, -18)) for k, v in cables().items() if k != "ribbon"})
    r.render_assembly(ex, COLORS, os.path.join(out_dir, f"plinth_exploded{tag}.png"),
                      views=((15, -115, "exploded, front 3/4"), (-30, -60, "exploded, from below")),
                      title="Exploded: slab lifts off the tongue slot, base drops from the body (sensor, lead shown)")
    # cutaways: plinth body only, sliced so the cable runs show
    cx = pl.PORT_X if pl.REAR_EXIT == "port" else pl.groove_x()
    cab = cables()
    keep_x = pl._box(-200, cx, -200, 200, -200, 200) if pl.SIDE > 0 else pl._box(cx, 200, -200, 200, -200, 200)
    cut = {"plinth": a["plinth"].intersect(keep_x), "base": a["base"].intersect(keep_x)}
    cut.update({k: v.intersect(keep_x) for k, v in cab.items() if v.intersect(keep_x).solids().size()})
    keep_z = pl._box(-200, 200, -200, 200, -200, pl.BASE_T + 2.5)
    plan = {"plinth": a["plinth"].intersect(keep_z), "base": a["base"]}
    plan.update(cab)
    plan["ribbon"] = plan["ribbon"].intersect(pl._box(-200, 200, -200, 200, -200, 12))
    r.render_assembly(cut, COLORS, os.path.join(out_dir, f"plinth_cutaway{tag}.png"),
                      views=((8, 0, "cut along the ribbon run, seen from the right"),) if pl.SIDE > 0 else
                      ((8, 180, "cut along the ribbon run, seen from the left"),),
                      title="Cutaway: passage, tunnel and rear exit")
    r.render_assembly(plan, COLORS, os.path.join(out_dir, f"plinth_layout{tag}.png"),
                      views=((90, -90, "plan, body cut 2.5 mm above the base"), (40, -120, "3/4")),
                      title="Layout inside the plinth: ribbon (red), lead (yellow), sensor (green), base (blue)")
    # sensor close-up: the front wall + pocket, with the board in its guides
    near = a["plinth"].intersect(pl._box(-25, 25, pl.P_D0 - 1, pl.P_D0 + 17, 0, 24))
    r.render_assembly({"plinth": near, "sensor": pl.sensor_board_box()}, COLORS,
                      os.path.join(out_dir, f"plinth_sensor{tag}.png"),
                      views=((10, -90, "front: window on the sensing element"), (-35, -60, "from behind, base off")),
                      title="Sensor pocket, guides and window")
    pp = print_parts()
    for name in ("nightstand_plinth", "nightstand_plinth_base"):
        r.render(pp[name], os.path.join(out_dir, f"{name}{tag}_print.png"),
                 views=((35, -60, "as printed, 3/4"), (90, -90, "as printed, top")),
                 title=f"{name}: print orientation (bed at Z = 0)")


if __name__ == "__main__":
    if "--check" in sys.argv:
        import pytest
        rc = pytest.main(["-q", os.path.join(os.path.dirname(os.path.abspath(__file__)), "tests")])
        print("all checks passed" if rc == 0 else "CHECKS FAILED")
        sys.exit(rc)
    if "--voice" in sys.argv:
        # the voice plinth (plinth_voice.py): body + base STLs in print orientation, and stand-ins for the renders
        import plinth_voice as pv
        args = [x for x in sys.argv[1:] if not x.startswith("--")]
        pv.export(args[0] if args else os.path.join("out", "voice"))
        sys.exit(0)
    if "--family" in sys.argv:
        import family
        args = [x for x in sys.argv[1:] if not x.startswith("--")]
        print("\n".join(family.export(args[0] if args else os.path.join("out", "family"))))
        sys.exit(0)
    if "--7b" in sys.argv:
        args = [x for x in sys.argv[1:] if not x.startswith("--")]
        export_7b(args[0] if args else "out")
        sys.exit(0)
    if "--cable" in sys.argv:
        pl.REAR_EXIT = "cable"
    for x in sys.argv[1:]:
        if x.startswith("--sensor="):
            pl.SENS_COVER = x.split("=", 1)[1]
            assert pl.SENS_COVER in COVERS, pl.SENS_COVER
    args = [x for x in sys.argv[1:] if not x.startswith("--")]
    out = args[0] if args else "out"
    if "--render" in sys.argv:
        render_all(out)
    else:
        export(out)
