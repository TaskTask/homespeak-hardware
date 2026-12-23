# Copyright (c) 2026 TaskTask LLC
# SPDX-License-Identifier: MIT
"""Checks for the 7-inch slab (slab7.py) on the unchanged plinth."""
import itertools
import math
import os
import sys

import cadquery as cq
import pytest

sys.path.insert(0, os.path.dirname(os.path.dirname(os.path.abspath(__file__))))
import board as b  # noqa: E402
import board7b as d  # noqa: E402
import enclosure as e  # noqa: E402
import hardware as hw  # noqa: E402
import plinth as pl  # noqa: E402
import slab as s  # noqa: E402
import slab7 as s7  # noqa: E402


@pytest.fixture(scope="module")
def parts():
    return s7.build()


@pytest.fixture(scope="module")
def stand():
    return s7.standins()


@pytest.fixture(scope="module")
def plinth():
    return pl.build()


@pytest.fixture(scope="module")
def desk(parts, plinth):
    return {"bezel": pl.to_desk(parts["bezel"]), "back": pl.to_desk(parts["back"]), **plinth}


def vol(a, c):
    i = a.intersect(c)
    return i.val().Volume() if i.solids().size() else 0.0


def inside(part, v):
    return part.val().isInside(cq.Vector(*v) if not isinstance(v, cq.Vector) else v)


def test_parts_are_single_valid_solids(parts):
    for name, p in parts.items():
        assert p.solids().size() == 1, name
        assert p.val().isValid(), name


def test_no_overlap_on_the_plinth(desk):
    for (na, a), (nc, c) in itertools.combinations(desk.items(), 2):
        assert vol(a, c) < 0.01, (na, nc)


def test_board_and_leads_clear_the_slab(parts, stand):
    for (np_, p), (ns, x) in itertools.product(parts.items(), stand.items()):
        if ns == "tape":
            continue                                    # the tape pads sit on the ledge (checked below)
        assert vol(p, x) < 0.01, (np_, ns)


def test_plinth_does_not_depend_on_the_7b_slab():
    # the plinth is cut only from slab.py's numbers: same module, untouched
    import inspect
    src = inspect.getsource(pl)
    assert "slab7" not in src and "board7b" not in src


def test_tongue_is_the_4_3_inch_tongue(parts):
    # below the slab's bottom face, the 7-inch back cover is exactly the 4.3-inch one: tongue, channel, inserts
    below = s._box(-50, 200, s.TONGUE_Y0 - 1, s.OY0 - s.TONGUE_GAP - 0.01, -50, 50)
    old = s.back().intersect(below)
    new = parts["back"].intersect(below)
    assert abs(old.val().Volume() - new.val().Volume()) < 0.01
    assert vol(old, new) == pytest.approx(old.val().Volume(), abs=0.01)


def test_foot_fills_the_plinth_cut(parts, desk):
    # across the plinth's width, the strip the plinth top is cut for (slab.OY0 .. , z slab.Z_F .. Z_BO) is slab
    p = desk["plinth"]
    for xd in (-50.0, -20.0, 0.0, 20.0, 50.0):
        x = b.CX - xd                                   # board x runs to desk -X
        for z in (s.Z_F + s7.STEP + 0.3, (s.Z_F + s.Z_BO) / 2, s.Z_BO - 0.3):
            pt = (x, s.OY0 + 0.3, z)
            assert inside(parts["bezel"], pt) or inside(parts["back"], pt), (xd, z)
            # and it sits below the plinth top (no gap shows at the joint)
            assert pl.to_desk_pt(pt).z < pl.P_H - 0.5
    # the slab forward of slab.Z_F (the extra depth of the 7B) clears the plinth top
    for xd in (-50.0, 0.0, 50.0):
        for z in (s7.Z_F + 1, s.Z_F - 0.01):
            q = pl.to_desk_pt((b.CX - xd, s7.OYB, z))
            assert q.z > pl.P_H + 0.5, (xd, z, q)
            assert not inside(p, q)


def test_foot_spans_the_plinth():
    """The foot (the joint's seat band) runs the flat bottom edge and covers every family plinth with 2 to spare."""
    import joint as j
    assert s7.FOOT_X0 == pytest.approx(s7.OX0 + s7.CORNER_R) and s7.FOOT_X1 == pytest.approx(s7.OX1 - s7.CORNER_R)
    assert min(s7.FOOT_X1 - s7.GX, s7.GX - s7.FOOT_X0) >= j.PLINTH_W_MAX / 2 + 2.0


def test_tongue_fits_slot(desk):
    p = desk["plinth"]
    for x in (s.TONGUE_X0 + 20, b.CX, s.TONGUE_X1 - 20):
        y = s.TONGUE_Y0 + s.TONGUE_D / 2
        assert not inside(p, pl.to_desk_pt((x, y, s.TONGUE_Z0 - pl.SLOT_CLR / 2)))
        assert not inside(p, pl.to_desk_pt((x, y, s.TONGUE_Z1 + pl.SLOT_CLR / 2)))


def test_glass_flush_on_the_ledge(parts, stand):
    bz = parts["bezel"]
    # flush: the glass's front face is the bezel's front face, and nothing of the bezel is in front of the glass
    assert s7.Z_F == s7.Z_GLASS
    assert vol(bz, stand["glass"]) < 0.01
    assert vol(bz, s7._box(s7.OX0, s7.OX1, s7.OYB - 5, s7.OY1, s7.Z_F - 5, s7.Z_F)) < 0.01
    # the pocket: POCKET_CLR_X / _Y a side round the glass (2026-12-22: 0.65 / 0.45, Ryan's print was tight on both
    # axes), corners following the glass's radius; the frame's reference outline (GLASS_CLR) doesn't move
    assert s7.POCKET_CLR_X == pytest.approx(0.65) and s7.POCKET_CLR_Y == pytest.approx(0.45)
    assert s7.QX1 - s7.QX0 == pytest.approx(d.GLASS_W + 1.3) and s7.QY1 - s7.QY0 == pytest.approx(d.GLASS_H + 0.9)
    assert s7.POCKET_R == pytest.approx(d.GLASS_R + s7.POCKET_CLR_Y)
    assert s7.OX1 - s7.OX0 == pytest.approx(d.GLASS_W + 2 * s7.GLASS_CLR + 2 * s7.FRAME)
    zp = s7.Z_GLASS + 0.5
    for x, y in ((s7.QX0 - 0.1, s7.GCY), (s7.QX1 + 0.1, s7.GCY), (s7.GX, s7.QY0 - 0.1), (s7.GX, s7.QY1 + 0.1)):
        assert inside(bz, (x, y, zp)), (x, y)
    for x, y in ((s7.QX0 + 0.1, s7.GCY), (s7.QX1 - 0.1, s7.GCY), (s7.GX, s7.QY0 + 0.1), (s7.GX, s7.QY1 - 0.1)):
        assert not inside(bz, (x, y, zp)), (x, y)
    # at 45 degrees into a corner the pocket follows its arc (within 0.05), at least POCKET_CLR_Y from the glass's
    rc = s7.POCKET_R
    cx, cy = s7.QX1 - rc, s7.QY1 - rc
    gx, gy = s7.GX + d.GLASS_W / 2 - d.GLASS_R, s7.GCY + d.GLASS_H / 2 - d.GLASS_R
    assert math.hypot(cx - gx, cy - gy) + d.GLASS_R + s7.POCKET_CLR_Y <= rc + 0.2 + 1e-9
    k = math.sqrt(0.5)
    assert not inside(bz, (cx + k * (rc - 0.05), cy + k * (rc - 0.05), zp))
    assert inside(bz, (cx + k * (rc + 0.05), cy + k * (rc + 0.05), zp))
    # the ledge: GLASS_T + TAPE_T behind the front face, under the glass's overhang on all four sides, >= 3.5 wide
    # (>= 2 at the flex notch), and the bracket passes through its opening
    assert s7.Z_LEDGE - s7.Z_F == pytest.approx(d.GLASS_T + s7.TAPE_T)
    zl = s7.Z_LEDGE + 0.3
    gx0, gx1 = s7.GX - d.GLASS_W / 2, s7.GX + d.GLASS_W / 2
    gy0, gy1 = s7.GCY - d.GLASS_H / 2, s7.GCY + d.GLASS_H / 2
    px0, py0, _ = s7.to_board(d.BACK_X[0], d.BACK_Y[0])
    px1, py1, _ = s7.to_board(d.BACK_X[1], d.BACK_Y[1])
    for name, w in (("L", px0 - s7.PANEL_CLR - gx0), ("R", gx1 - px1 - s7.PANEL_CLR),
                    ("B", py0 - s7.PANEL_CLR - gy0), ("T", gy1 - py1 - s7.PANEL_CLR)):
        assert w >= 3.5, (name, w)
    for x, y in ((gx0 + 1, s7.GCY), (gx1 - 1, s7.GCY), (s7.GX - 40, gy0 + 1), (s7.GX, gy1 - 1)):
        assert inside(bz, (x, y, zl)), (x, y)
    fy = s7.to_board(0, d.FLEX_Y[0] - s7.FLEX_CLR)[1]
    assert fy - gy0 >= 2.0
    assert vol(bz, stand["panel"]) < 0.01 and vol(bz, stand["flex"]) < 0.01
    # four tape pads on the side ledges, wholly over the ledge and under the glass
    for x0, x1, y0, y1 in s7.pads():
        for x, y in ((x0, y0), (x1, y1)):
            assert inside(bz, (x, y, s7.Z_LEDGE + 0.2)) and inside(stand["glass"], (x, y, s7.Z_GLASS_BACK - 0.2))
            assert not inside(bz, (x, y, s7.Z_LEDGE - 0.2))
    assert len(s7.pads()) == 4


def test_backup_standoffs(parts, stand):
    bk = parts["back"]
    for (x, y), (bx, by) in zip(s7.backups(), d.PANEL_M3):
        # on the bracket's M3 point, clear of the bracket by BACKUP_GAP (the tape holds the glass on its own)
        assert inside(stand["panel"], (x + 2.5, y, s7.Z_PANEL - 0.2))
        assert inside(bk, (x + 2.5, y, s7.Z_BACKUP_TIP + 0.2))
        assert not inside(bk, (x + 2.5, y, s7.Z_BACKUP_TIP - 0.1))
        # a through hole and the head's counterbore; the screw's tip goes into the M3 point but not past M3_TIP_MIN
        for z in (s7.Z_BACKUP_TIP + 0.5, s7.Z_BI - 0.5, s7.Z_BO - 0.5):
            assert not inside(bk, (x, y, z))
        assert inside(bk, (x + hw.BH_CBORE_D / 2 + 0.3, y, s7.Z_BI - 0.5))
        tip = s7.BACKUP_SEAT - s7.BACKUP_L - s7.Z_GLASS
        assert d.M3_TIP_MIN <= tip <= d.PANEL_Z - 1.0
        assert s7.BACKUP_L in hw.SCREW_LENGTHS
        # clear of the PCB, the header row and the leads
        assert not (d.PCB_X0 - s7.BACKUP_D / 2 < bx < d.PCB_X1 + s7.BACKUP_D / 2
                    and d.PCB_Y0 - s7.BACKUP_D / 2 < by < d.PCB_Y1 + s7.BACKUP_D / 2)
    standoffs = None
    for x, y in s7.backups():
        c = s7._cyl(x, y, s7.BACKUP_D, s7.Z_BACKUP_TIP, s7.Z_BI)
        standoffs = c if standoffs is None else standoffs.union(c)
    for name in ("pcb", "lead_power", "lead_i2c", "flex"):
        assert vol(standoffs, stand[name]) < 0.01, name


def test_backup_standoffs_are_braced(parts, stand):
    """Ryan's first back (2026-12-22): the standoffs popped off. The head's counterbore goes through the plate, so the
    standoff must join the plate well outside it: thick walls, a flare and four ribs, clear of the board by BACKUP_KEEP."""
    bk = parts["back"]
    assert (s7.BACKUP_D - hw.M3_CLR_D) / 2 >= 2.5
    keep = s7._backup_keepout()
    for x, y in s7.backups():
        # the joint with the plate, just in front of its inner face: was a 0.4 ring outside the counterbore (about 7 mm2)
        ring = vol(bk, s7._box(x - 15, x + 15, y - 15, y + 15, s7.Z_BI - 0.3, s7.Z_BI - 0.1)) / 0.2
        assert ring >= 200, (x, y, ring)
        brace = s7._backup_brace(x, y).cut(keep)
        for name in ("pcb", "lead_power", "lead_i2c", "flex"):
            assert brace.val().distance(stand[name].val()) >= s7.BACKUP_KEEP - 0.01, name
    # the antenna window stays clear
    ax = [s7.to_board(v, 0)[0] for v in d.ANT_X]
    ay = [s7.to_board(0, v)[1] for v in d.ANT_Y]
    win = s7._box(ax[0] - s7.ANT_MARGIN, ax[1] + s7.ANT_MARGIN, ay[0] - s7.ANT_MARGIN, ay[1] + s7.ANT_MARGIN,
                  s7.Z_BI - 0.05, s7.Z_BO - s7.ANT_PLATE - 0.05)
    assert vol(bk, win) < 0.01


def test_board_clearance_round_the_opening(parts, stand):
    """Ryan's first print (2026-12-21) was tight round the bracket, BOOT / RESET and the antenna end: PANEL_CLR round the
    bracket, PARTS_CLR past the top-edge parts, and nothing of the bezel within ANT_CLEAR of the antenna's end."""
    bz = parts["bezel"]
    assert s7.PANEL_CLR >= 1.0 and s7.PARTS_CLR >= 1.0 and s7.ANT_CLEAR >= 5.0
    zb = (s7.Z_LEDGE + s7.Z_PANEL) / 2                   # beside the bracket
    px0, py0, _ = s7.to_board(d.BACK_X[0], d.BACK_Y[0])
    px1, py1, _ = s7.to_board(d.BACK_X[1], d.BACK_Y[1])
    c = s7.PANEL_CLR - 0.05
    for x, y in ((px0 - c, s7.GCY), (px1 + c, s7.GCY), (s7.GX - 40, py0 - c), (s7.GX - 30, py1 + c)):
        assert not inside(bz, (x, y, zb)), (x, y)
    # the top-edge parts: clear by PARTS_CLR past their tops, over their whole width and depth
    for name, ((x0, x1), ytop, (z0, z1)) in d.TOP_PARTS.items():
        clr = s7.ANT_CLEAR if name == "ESP32 module" else s7.PARTS_CLR
        for x in (x0 + 0.05, (x0 + x1) / 2, x1 - 0.05):
            for z in (z0 + 0.1, z1 - 0.1):
                q = s7.to_board(x, ytop + clr - 0.05, z)
                assert not inside(bz, q), (name, x, z)
    # the antenna's keep-out runs the bezel's full depth and ANT_SIDE past the module's sides
    (mx0, mx1), _, _ = d.TOP_PARTS["ESP32 module"]
    for x in (mx0 - s7.ANT_SIDE + 1.1, mx1 + s7.ANT_SIDE - 1.1):          # (its corners are R1)
        for z in (s7.Z_LEDGE + 0.1, s7.Z_SPLIT - 0.1):
            assert not inside(bz, s7.to_board(x, d.ANT_Y[1] + s7.ANT_CLEAR - 0.1, z - s7.Z_GLASS)), (x, z)
    # and the glass still rests on >= 2.5 of ledge past the keep-out
    assert s7.PY1 - (s7.GCY + d.ANT_Y[1] + s7.ANT_CLEAR) >= 2.5 + s7.GLASS_CLR
    assert vol(bz, stand["pcb"]) < 0.01


def test_fit_ring(parts, stand):
    r = s7.fit_ring(parts["bezel"])
    assert r.solids().size() == 1 and r.val().isValid()
    bb = r.val().BoundingBox()
    assert bb.zmin == pytest.approx(s7.Z_LEDGE, abs=0.02) and bb.zmax == pytest.approx(s7.Z_SPLIT)
    # it is the bezel's own wall round the board: the same opening, clear of the board
    for name in ("panel", "pcb", "flex"):
        assert vol(r, stand[name]) < 0.01, name
    assert vol(r, parts["bezel"]) == pytest.approx(r.val().Volume(), rel=1e-6)
    assert r.val().Volume() < 25000


def test_lap_joint(parts):
    # the bezel's lip runs LIP_H past the split, LIP_T thick; the back cover steps in LIP_T + LIP_CLR under it and its
    # full wall starts LIP_END_GAP past the lip's end; they meet face to face at Z_SPLIT inside the lip
    bz, bk = parts["bezel"], parts["back"]
    assert s7.LIP_CLR >= 0.3 and s7.LIP_T >= 1.2 and s7.LIP_H >= 2.0
    zm = s7.Z_SPLIT + s7.LIP_H / 2
    for x, y, nx, ny in ((s7.OX0, s7.GCY, 1, 0), (s7.OX1, s7.GCY, -1, 0), (s7.GX + 40, s7.OY1, 0, -1),
                         (s7.GX - 60, s7.OYB, 0, 1)):
        at = lambda dd, z: (x + nx * dd, y + ny * dd, z)  # noqa: E731
        assert inside(bz, at(s7.LIP_T / 2, zm)) and not inside(bk, at(s7.LIP_T / 2, zm)), (x, y)
        assert not inside(bz, at(s7.LIP_T + s7.LIP_CLR / 2, zm)) and not inside(bk, at(s7.LIP_T + s7.LIP_CLR / 2, zm))
        assert inside(bk, at(s7.LIP_T + s7.LIP_CLR + 0.2, zm)) and not inside(bz, at(s7.LIP_T + s7.LIP_CLR + 0.2, zm))
        ze = s7.Z_SPLIT + s7.LIP_H + s7.LIP_END_GAP / 2
        assert not inside(bz, at(s7.LIP_T / 2, ze)) and not inside(bk, at(s7.LIP_T / 2, ze)), (x, y)
        assert inside(bk, at(s7.LIP_T / 2, s7.Z_SHOULDER + 0.5))
        # the inner faces meet at the split
        assert inside(bz, at(3.0, s7.Z_SPLIT - 0.1)) and inside(bk, at(3.0, s7.Z_SPLIT + 0.1))
    # the foot stays solid up to the lip's bottom run: no slot along the bottom edge
    for x in (s7.FOOT_X0 + 5, s7.GX - 60, s7.FOOT_X1 - 5):
        assert inside(bk, (x, s7.OYB - 0.1, zm)), x
    assert vol(bz, bk) < 0.01


def test_joint_test_pieces(parts):
    jb, jk = s7.joint_test(parts["bezel"], parts["back"])
    assert jb.solids().size() == 1 and jk.solids().size() == 1
    # the corner holds a side screw and its insert, whole
    x, y = s7.SCREWS[1]
    assert x < s7.OX0 + s7.JT_LEG and y > s7.OY1 - s7.JT_LEG
    assert jb.val().BoundingBox().zmin < s7.Z_SPLIT - hw.INSERT_HOLE_L - hw.TIP_RELIEF_L
    assert vol(jb, jk) < 0.01
    pp = e.print_parts_7b()[e.PRINT_7B["joint"]]
    assert pp.solids().size() == 2


def test_fit_frame():
    f = s7.fit_frame()
    assert f.solids().size() == 1 and f.val().isValid()
    bb = f.val().BoundingBox()
    assert bb.zmin == pytest.approx(s7.Z_F) and bb.zmax == pytest.approx(s7.Z_LEDGE + s7.FIT_BASE)
    # the same pocket and ledge as the bezel
    zp, zl = s7.Z_GLASS + 0.5, s7.Z_LEDGE + 0.3
    assert inside(f, (s7.QX1 + 0.1, s7.GCY, zp)) and not inside(f, (s7.QX1 - 0.1, s7.GCY, zp))
    assert inside(f, (s7.GX + d.GLASS_W / 2 - 1, s7.GCY, zl))
    assert not inside(f, (s7.GX, s7.GCY, zl))
    assert f.val().Volume() < 15000


def test_back_plate_clears_the_board(parts):
    assert s7.Z_GLASS + d.DEPTH <= s7.Z_BI - 0.5
    # the PCB envelope sits under the back plate with no back-cover feature over it except the plate
    env = s7.pcb().union(s7.header_plug("J9 POWER")).union(s7.header_plug("H1 I2C")).translate((0, 0, 0.4))
    assert vol(parts["back"], env) < 0.01


def test_screws_and_inserts(parts):
    bz, bk = parts["bezel"], parts["back"]
    for x, y in s7.SCREWS:
        # insert hole with >= INSERT_WALL of plastic each side (pocket side and outside)
        r = hw.INSERT_HOLE_D / 2 + hw.INSERT_WALL - 0.05
        for dx, dy in ((r, 0), (-r, 0), (0, r), (0, -r)):
            assert inside(bz, (x + dx, y + dy, s7.Z_SPLIT - 3.0)), (x, y, dx, dy)
        # >= 1 mm of bezel in front of the tip relief
        z_relief = s7.Z_SPLIT - hw.INSERT_HOLE_L - hw.TIP_RELIEF_L
        assert z_relief - s7.Z_F >= 1.0
        assert inside(bz, (x, y, s7.Z_F + 0.5))
        # screw: head seat -> tip runs through the whole insert (pressed flush with the split face) and stops in the
        # tip relief, >= 0.5 short of its end
        tip = s7.HEAD_SEAT - s7.SCREW_L
        assert tip <= s7.Z_SPLIT - hw.INSERT_LEN
        assert tip >= z_relief + 0.5
        # clear path through the back cover; head counterbore
        for z in (s7.Z_SPLIT + 0.5, 0.0, s7.Z_BI - 0.5):
            assert not inside(bk, (x, y, z))
            assert inside(bk, (x + hw.M3_CLR_D / 2 + 1.0, y, z))
        assert not inside(bk, (x + hw.BH_CBORE_D / 2 - 0.2, y, s7.Z_BO - 0.5))
        assert inside(bk, (x + hw.BH_CBORE_D / 2 - 0.2, y, s7.HEAD_SEAT - 0.5))
        # the head's counterbore keeps >= 1.2 of wall outside it and toward the cavity, and the insert stays clear of
        # the lap lip (the outer LIP_T of the bezel)
        edge = min(x - s7.OX0, s7.OX1 - x, y - s7.OYB, s7.OY1 - y)
        assert edge - hw.BH_CBORE_D / 2 >= 1.2
        assert s7.FRAME - edge - hw.BH_CBORE_D / 2 >= 1.2
        assert edge - hw.INSERT_HOLE_D / 2 >= hw.INSERT_WALL


def test_antenna_keepout(parts):
    bk = parts["back"]
    ax = [s7.to_board(v, 0)[0] for v in d.ANT_X]
    ay = [s7.to_board(0, v)[1] for v in d.ANT_Y]
    cx, cy = sum(ax) / 2, sum(ay) / 2
    for x, y in s7.SCREWS:
        dx = max(ax[0] - x, 0, x - ax[1])
        dy = max(ay[0] - y, 0, y - ay[1])
        assert math.hypot(dx, dy) >= s7.ANT_KEEP, (x, y)
    # the back plate is thinned over the antenna, to ANT_PLATE
    assert not inside(bk, (cx, cy, s7.Z_BO - s7.ANT_PLATE - 0.2))
    assert inside(bk, (cx, cy, s7.Z_BO - s7.ANT_PLATE + 0.2))
    # the backup standoffs are the board's own M3 points: the nearest is about 11 from the antenna's end, with no screw
    # in it unless the tape lets go
    for x, y in s7.backups():
        dx = max(ax[0] - x, 0, x - ax[1])
        dy = max(ay[0] - y, 0, y - ay[1])
        assert math.hypot(dx, dy) >= 10.0, (x, y)


def test_cable_channel_open(parts):
    # the leads drop from the cavity into the tongue's channel: open through the bottom wall and the foot
    xc = (s.CHAN_X0 + s.CHAN_X1) / 2
    for y in (s.OY0 + 0.5, s7.OYB + 2.0, s7.PY0 - 1.0):
        for z in (s.CHAN_Z0 + 0.3, s.CHAN_Z1 - 0.3):
            assert not inside(parts["bezel"], (xc, y, z)) and not inside(parts["back"], (xc, y, z)), (y, z)


def test_stability_on_the_plinth(desk):
    # as tests/test_assembly.py: PETG / PLA at ~40 % effective density, steel shot at 50 % packing in both pockets,
    # plus the 7B (board7b.MASS_G, its centre 8 mm behind the glass front)
    def mc(part, rho):
        v = part.val()
        return v.Volume() * rho / 1000.0, v.Center()
    items = [mc(desk["bezel"], 1.27 * 0.4), mc(desk["back"], 1.27 * 0.4), mc(desk["plinth"], 1.15 * 0.4),
             mc(desk["base"], 1.27 * 0.4), (d.MASS_G, pl.to_desk_pt(s7.to_board(0, 0, 8.0)))]
    for x0, x1, y0, y1, z1 in (pl.W_POCKET, pl.W_FRONT):
        m = (x1 - x0) * (y1 - y0) * (z1 - pl.BASE_T) / 1000.0 * 7.85 * 0.5
        items.append((m, cq.Vector((x0 + x1) / 2, (y0 + y1) / 2, (z1 + pl.BASE_T) / 2)))
    m = sum(i[0] for i in items)
    com = sum((i[1] * i[0] for i in items), cq.Vector(0, 0, 0)) / m
    pivot = max(y for _, y in pl.feet()) + pl.FOOT_D / 2
    front = min(y for _, y in pl.feet()) - pl.FOOT_D / 2
    restoring = m / 1000.0 * 9.81 * (pivot - com.y)
    # 2 N at the picture's centre, backward
    tap_z = pl.to_desk_pt((s7.GX, s7.PIC_CY, s7.Z_F)).z
    assert restoring > 2.0 * tap_z, (m, com.y, tap_z)
    # 1.5 N at the very top edge (the 4.3-inch slab took 1.43 N there)
    top_z = pl.to_desk_pt((s7.GX, s7.OY1, s7.Z_F)).z
    assert restoring > 1.5 * top_z, (restoring, top_z)
    # it stands without the 7B leaning it forward over the front feet, and the COM is well inside the feet sideways
    assert front + 10 < com.y < pivot - 10
    xs = [x for x, _ in pl.feet()]
    assert min(xs) + 10 < com.x < max(xs) - 10
    # with the board lighter than estimated (180 g) it still takes 2 N at the centre
    m2 = m - d.MASS_G + 180.0
    assert m2 / 1000.0 * 9.81 * (pivot - com.y) > 2.0 * tap_z


def test_prints_flat_and_fits_the_bed():
    for name, p in e.print_parts_7b().items():
        bb = p.val().BoundingBox()
        assert abs(bb.zmin) < 1e-6, name
        assert max(bb.xlen, bb.ylen) <= 215.0 and min(bb.xlen, bb.ylen) <= 215.0, name


def test_no_service_opening(parts):
    # the back plate is solid behind the 7B's USB-C pair and right of the PCB (no USB or service opening: power comes up
    # the cable channel to J9, updates go over Wi-Fi, see docs/parts-family.md "Enclosure design rules")
    bk = parts["back"]
    z = (s7.Z_BI + s7.Z_BO) / 2
    x0 = s7.to_board(d.USB_X[0], 0)[0]
    x1 = s7.to_board(d.PCB_X1 + 24.5, 0)[0]
    for usb in ("USB", "UART1"):
        y = s7.to_board(0, sum(d.USB_Y[usb]) / 2)[1]
        for x in (x0, (x0 + x1) / 2, x1):
            assert inside(bk, (x, y, z)), (usb, x)
    # the back cover's only through-holes: the six cover screws and the four backup screws
    # (a thin layer just inside the back face, less the back cover: what's left inside the outline is the holes)
    x0, x1, y0, y1 = s7.OX0 - 1, s7.OX1 + 1, s7.OYB - 1, s7.OY1 + 1
    gaps = s7._box(x0, x1, y0, y1, s7.Z_BO - 0.3, s7.Z_BO - 0.1).cut(bk).solids().vals()
    holes = [g for g in gaps if (lambda bb: bb.xmin > x0 + 0.5 and bb.xmax < x1 - 0.5 and bb.ymin > y0 + 0.5
                                 and bb.ymax < y1 - 0.5)(g.BoundingBox())]
    assert len(holes) == len(s7.SCREWS) + len(s7.backups())

