# Copyright (c) 2026 TaskTask LLC
# SPDX-License-Identifier: MIT
"""The parts family (family.py, joint.py, docs/parts-family.md): every display enclosure sits on every plinth through
joint J1, the joint is the same on each plinth, the printed parts did not change, and the new joint features (slot
lead-in, base access holes) are where they should be."""
import math
import os
import sys

import pytest

sys.path.insert(0, os.path.dirname(os.path.dirname(os.path.abspath(__file__))))
import cadquery as cq  # noqa: E402

import board as b  # noqa: E402
import family as fam  # noqa: E402
import hardware as hw  # noqa: E402
import joint as j  # noqa: E402
import plinth as pl  # noqa: E402
import slab as s  # noqa: E402
import slab7 as s7  # noqa: E402

# volumes of the printed parts' print files (mm^3), taken before the family work: they must not move
PRINTED = {"nightstand_bezel": 21620.32, "nightstand_back": 42110.76, "nightstand_plinth": 153812.14,
           "nightstand_plinth_base": 34515.94}


def vol(a, b):
    i = a.intersect(b)
    return i.val().Volume() if i.solids().size() else 0.0


@pytest.fixture(scope="module")
def plinths():
    return {k: fam.build_plinth(k) for k in fam.PLINTHS}


@pytest.fixture(scope="module")
def displays():
    return {k: fam.build_display(k) for k in fam.DISPLAYS}


@pytest.mark.skipif(hw.PLINTH_INSERT != "5x6", reason="the printed parts have 5 x 6 seats")
def test_printed_parts_unchanged():
    import enclosure as e
    pp = e.print_parts()
    for name, v in PRINTED.items():
        assert pp[name].val().Volume() == pytest.approx(v, abs=0.05), name


def test_small_plinth_is_the_printed_one(plinths):
    assert pl.LEAD_IN == 0.0 and pl.ACCESS_HOLES is False
    if hw.PLINTH_INSERT != "5x6":
        return
    assert plinths["small"]["base"].val().Volume() == pytest.approx(PRINTED["nightstand_plinth_base"], abs=0.05)


@pytest.mark.parametrize("kind", fam.PLINTHS)
def test_plinth_size(plinths, kind):
    bb = plinths[kind]["plinth"].val().BoundingBox()
    assert bb.xlen == pytest.approx(fam.PLINTH_W[kind], abs=0.01)
    assert bb.zlen == pytest.approx(fam.PLINTH_H[kind], abs=0.01)
    assert j.PLINTH_W_MIN <= bb.xlen <= j.PLINTH_W_MAX
    assert bb.zlen >= j.PLINTH_H_MIN


@pytest.mark.parametrize("kind", fam.PLINTHS)
def test_joint_is_the_same_on_every_plinth(kind):
    """Measured from the plinth's top: the seat cut's depth and the counterbore floor; and the screws in X."""
    with fam.plinth(kind):
        assert j.seat_sink() == pytest.approx(2.21, abs=0.02)
        assert j.cbore_below_top() == pytest.approx(19.35, abs=0.02)
        xs = sorted(round(cb.x, 2) for cb, _ in pl.screw_lines())
        assert xs == [-27.0, 27.0]


@pytest.mark.parametrize("kind", fam.PLINTHS)
@pytest.mark.parametrize("disp", fam.DISPLAYS)
def test_every_display_on_every_plinth(plinths, displays, kind, disp):
    pp = plinths[kind]
    with fam.plinth(kind):
        d = {k: pl.to_desk(p) for k, p in displays[disp].items()}
    for dn, dp in d.items():
        for pn, p in pp.items():
            assert vol(dp, p) < 0.01, (disp, dn, kind, pn)
    # the tongue is in the slot: the back cover's lowest point is below the plinth top by the tongue's depth
    assert d["back"].val().BoundingBox().zmin < fam.PLINTH_H[kind] - j.TONGUE_D + 1.0


@pytest.mark.parametrize("disp", fam.DISPLAYS)
def test_seat_band_covers_every_plinth_width(disp):
    """The display's flat bottom edge (its seat band) spans the widest plinth's seat cut."""
    if disp == "4.3":
        x0, x1 = s.OX0 + s.CORNER_R, s.OX1 - s.CORNER_R
    else:
        x0, x1 = s7.FOOT_X0, s7.FOOT_X1
    assert x1 - x0 >= j.SEAT_W_MIN - 0.01
    assert x0 - b.CX <= -j.PLINTH_W_MAX / 2 - 2.0 and x1 - b.CX >= j.PLINTH_W_MAX / 2 + 2.0


def test_tongue_identical_on_both_displays(displays):
    r = j.tongue_region()
    t43 = displays["4.3"]["back"].intersect(r)
    t7 = displays["7b"]["back"].intersect(r)
    assert t43.val().Volume() == pytest.approx(t7.val().Volume(), abs=0.05)
    assert t43.cut(t7).solids().size() == 0 or t43.cut(t7).val().Volume() < 0.05


def test_lead_in_only_on_new_plinths(plinths):
    for kind in fam.PLINTHS:
        with fam.plinth(kind):
            assert pl.LEAD_IN == (0.0 if kind == "small" else j.LEAD_IN), kind
            if kind != "small":
                # the lead-in's corner is gone from the body
                assert vol(pl.lead_in_cut(), plinths[kind]["plinth"]) < 0.01


@pytest.mark.parametrize("kind", ("small-access", "medium", "full"))
def test_access_holes_and_driver_line(kind):
    """With the base on, a 6.4 driver passes along each tongue-screw axis from the counterbore floor out through the
    underside, touching neither body nor base nor any part inside; the hole in the base is ACCESS_D, on the axis."""
    k = "small" if kind == "small-access" else kind
    pp = fam.build_plinth(k, access=True) if k == "small" else fam.build_plinth(k)
    st = fam.standins(k)
    with fam.plinth(k):
        if k == "small":
            pl.ACCESS_HOLES = True
        drv = j.driver_lines()
        assert vol(drv, pp["plinth"]) < 0.01 and vol(drv, pp["base"]) < 0.01
        for n, p in st.items():
            assert vol(drv, p) < 0.01, (kind, n)
        for ax, ay in pl.access_xy():
            assert abs(ax) == pytest.approx(27.0, abs=0.01)
            assert not pp["base"].val().isInside(cq.Vector(ax, ay, 0.2))
            # access holes stay clear of the base screws and the feet
            for bx, by in pl.BASE_SCREWS:
                assert math.hypot(ax - bx, ay - by) >= j.ACCESS_D / 2 + pl.BS_CBORE_D / 2 + 1.0
            for fx_, fy in pl.FEET:
                assert math.hypot(ax - fx_, ay - fy) >= j.ACCESS_D / 2 + pl.FOOT_D / 2 + 1.0


def test_small_access_base_differs_only_by_the_holes():
    a = fam.build_plinth("small", access=True)["base"]
    with fam.plinth("small"):
        pl.ACCESS_HOLES = True
        holes = pl.access_cut()
    plain = fam.build_plinth("small")["base"]
    assert plain.val().Volume() - a.val().Volume() == pytest.approx(vol(plain, holes), abs=0.05)
    assert pl.ACCESS_HOLES is False


def test_screw_lengths():
    # 5 x 6 inserts (the default): base screws M3 x 10; with 4.2 x 4 seats, M3 x 8
    clamped = pl.BASE_T - hw.BH_CBORE_H
    assert hw.screw_len(clamped, 6.0) == 10.0
    assert hw.screw_len(clamped, 4.0) == 8.0
    assert pl.BS_L == hw.screw_len(clamped, hw.PLINTH_INSERT_LEN)
    # the screw passes all the way through its insert, and its tip stays short of the hole's end
    for _, ins_len in hw.INSERT_SEATS.values():
        L = hw.screw_len(clamped, ins_len)
        assert clamped + ins_len <= L <= clamped + ins_len + 0.5 + hw.TIP_RELIEF_L - 0.5
    # the joint's own inserts are always 5 x 6, screw M3 x 12
    assert (j.INSERT_OD, j.INSERT_LEN, j.SCREW_L) == (5.0, 6.0, 12.0)


def test_family_print_files():
    names = set(fam.print_parts())
    want = {"nightstand_bezel", "nightstand_back", "nightstand_plinth", "nightstand_plinth_base",
            "nightstand_plinth_base_access", "nightstand_7b_bezel", "nightstand_7b_back",
            "nightstand_plinth_medium", "nightstand_plinth_medium_base", "nightstand_plinth_full",
            "nightstand_plinth_full_base", "nightstand_plinth_full_strip_gasket_tpu"}
    assert want <= names


@pytest.mark.parametrize("kind", fam.PLINTHS)
@pytest.mark.parametrize("disp", fam.DISPLAYS)
def test_tip_over(plinths, displays, kind, disp):
    """A push at the picture's centre, backward: every combination stands on its own (centre of mass well inside the
    feet) and takes 1 N (the medium and full plinths carry no ballast: Ryan's plain plinth stood fine without it,
    2026-12-10); the small plinth with its ballast takes 2 N, as test_assembly.py asks of it."""
    n, com, _ = fam.tip_push(disp, kind, plinths[kind], displays[disp])
    with fam.plinth(kind):
        ys = [y for _, y in pl.feet()]
        xs = [x for x, _ in pl.feet()]
    assert min(ys) - pl.FOOT_D / 2 + 10 < com.y < max(ys) + pl.FOOT_D / 2 - 10
    assert min(xs) + 10 < com.x < max(xs) - 10
    assert n >= (2.0 if kind == "small" else 1.0), n
