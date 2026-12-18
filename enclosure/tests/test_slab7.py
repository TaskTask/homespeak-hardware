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
        if ns == "foam":
            continue                                    # the foam is squeezed by the fingers (checked below)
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


def test_glass_held_by_lip_and_fingers(parts, stand):
    bz, bk = parts["bezel"], parts["back"]
    gx0, gx1 = s7.GX - d.GLASS_W / 2, s7.GX + d.GLASS_W / 2
    gy0, gy1 = s7.GCY - d.GLASS_H / 2, s7.GCY + d.GLASS_H / 2
    zf = s7.Z_GLASS - 0.3                               # in the lip, just in front of the glass
    # the lip covers the black border all round (inside the glass edge, outside the opening)
    for x, y in ((gx0 + 2, s7.GCY), (gx1 - 2, s7.GCY), (s7.GX, gy0 + 2), (s7.GX, gy1 - 2)):
        assert inside(bz, (x, y, zf)), (x, y)
    # the opening shows the whole active area (1024 x 600 at ~0.1506 mm: 154.21 x 85.92, centred in the visible area)
    aw, ah = 154.21, 85.92
    for sx, sy in itertools.product((-1, 1), (-1, 1)):
        pt = (s7.OPEN_CX + sx * (aw / 2 - 0.05), s7.OPEN_CY + sy * (ah / 2 - 0.05), zf)
        assert not inside(bz, pt), pt
    # and the opening edge lies on the black border (inside the visible area by OPEN_MARGIN)
    assert s7.OPEN_W < d.VIS_W and s7.OPEN_H < d.VIS_H
    # fingers: over the glass overhang (outside the panel, inside the glass), tips squeezing the foam
    for fx0, fx1, fy0, fy1 in s7.fingers():
        x, y = (fx0 + fx1) / 2, (fy0 + fy1) / 2
        assert not (d.PANEL_X[0] < x - s7.GX < d.PANEL_X[1]) and abs(x - s7.GX) < d.GLASS_W / 2
        assert inside(bk, (x, y, s7.Z_FINGER + 0.2))
        assert not inside(bk, (x, y, s7.Z_FINGER - 0.2))
        assert inside(stand["foam"], (x, y, s7.Z_GLASS_BACK + 0.3))
    assert s7.Z_FINGER - s7.Z_GLASS_BACK == pytest.approx(s7.FOAM_T - s7.FOAM_SQUEEZE)
    # clear of the panel's sides by >= 0.5, and >= 8 mm of glass under each
    for fx0, fx1, _, _ in s7.fingers():
        assert fx0 - s7.GX >= d.PANEL_X[1] + 0.5 or fx1 - s7.GX <= d.PANEL_X[0] - 0.5
        assert fx1 - fx0 >= 8.0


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
        assert edge - hw.INSERT_HOLE_D / 2 >= s7.LIP_T + 0.8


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
    # the fingers and the tongue inserts are far from it too
    for fx0, fx1, fy0, fy1 in s7.fingers():
        fx, fy = (fx0 + fx1) / 2, (fy0 + fy1) / 2
        assert math.hypot(fx - cx, fy - cy) >= s7.ANT_KEEP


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
    tap_z = pl.to_desk_pt((s7.GX, s7.OPEN_CY, s7.Z_F)).z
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


def test_uart1_service_opening(parts):
    # an opening in the back plate beside the PCB's right edge, level with the "UART1" USB-C, and nothing of the back
    # cover between it and the port
    bk = parts["back"]
    y = s7.to_board(0, sum(d.USB_Y["UART1"]) / 2)[1]
    x0, x1 = (s7.to_board(v, 0)[0] for v in s7.SERVICE_X)
    for x in (x0 + 1, (x0 + x1) / 2, x1 - 1):
        assert not inside(bk, (x, y, s7.Z_BO - 0.5)) and not inside(bk, (x, y, s7.Z_BI + 0.5))
    lane = s7._box(s7.to_board(d.USB_X[1], 0)[0], x1, y - 5, y + 5, s7.Z_PANEL, s7.Z_BI - 0.01)
    assert vol(bk, lane) < 0.01
    # well away from the antenna, the fingers and the screws
    ax, ay = s7.to_board(sum(d.ANT_X) / 2, 0)[0], s7.to_board(0, sum(d.ANT_Y) / 2)[1]
    assert math.hypot((x0 + x1) / 2 - ax, y - ay) > 30
    for sx_, sy_ in s7.SCREWS:
        assert math.hypot((x0 + x1) / 2 - sx_, y - sy_) > 20
