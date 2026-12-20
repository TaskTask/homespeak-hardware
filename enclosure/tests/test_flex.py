# Copyright (c) 2026 TaskTask LLC
# SPDX-License-Identifier: MIT
"""The full plinth (plinth_flex.py): every part of the reSpeaker Flex Linear-4, the speaker and the rest fit in the
body without touching it (except where they are meant to: pins, bosses, the speaker's clamp, the keepers' press on
the strip), the strip can slide in, and plinth.py is back to the plain plinth after flex()."""
import os
import sys

import cadquery as cq
import pytest

sys.path.insert(0, os.path.dirname(os.path.dirname(os.path.abspath(__file__))))
import plinth as pl  # noqa: E402
import plinth_flex as f  # noqa: E402
import respeaker_flex as fx  # noqa: E402

from OCP.BRepExtrema import BRepExtrema_DistShapeShape  # noqa: E402


@pytest.fixture(scope="module")
def fit():
    with f.flex():
        body, base = f.body(), f.base()
        slab = f.slab_desk()
    return body, base, slab, f.standins()


def vol(a, b):
    i = a.intersect(b)
    return i.val().Volume() if i.solids().size() else 0.0


def dist(a, b):
    e = BRepExtrema_DistShapeShape(a.val().wrapped, b.val().wrapped)
    e.Perform()
    return e.Value()


def test_plinth_globals_restored():
    with f.flex():
        assert pl.P_W == f.P_W and pl.P_H == f.P_H
    assert pl.P_W == 108.0 and pl.P_H == 30.0 and pl.BALLAST
    assert pl.LEAD_IN == 0.0 and pl.ACCESS_HOLES is False


def test_size(fit):
    bb = fit[0].val().BoundingBox()
    assert (bb.xlen, bb.ylen, bb.zlen) == pytest.approx((116.0, 93.0, 40.0), abs=0.01)


def test_nothing_collides(fit):
    body, base, slab, st = fit
    for n, p in st.items():
        if n in ("inserts", "screws", "feet"):
            continue
        assert vol(p, body) < 0.01, n
        if n == "strip_pcb":                    # the keepers press on it: see test_keepers_press_the_strip
            assert vol(p, base.cut(f.keepers())) < 0.01, n
        else:
            assert vol(p, base) < 0.01, n
        assert vol(p, slab["bezel"]) < 0.01 and vol(p, slab["back"]) < 0.01, n


def test_no_xiao_port(fit):
    # no opening for the XIAO's USB-C in the left wall (docs/parts-family.md "Enclosure design rules")
    body = fit[0]
    with f.flex():
        _, y, z = f.xiao_mouth()
        x_in = f.X_IN
    for px in (-f.P_W / 2 + 0.2, -(f.P_W / 2 + x_in) / 2, -x_in - 0.2):
        for dy, dz in ((0, 0), (3.0, 5.5), (-3.0, -5.5), (3.0, -5.5), (-3.0, 5.5)):
            assert body.val().isInside(cq.Vector(px, y + dy, z + dz)), (px, dy, dz)


def test_strip_fits_across_the_front(fit):
    body, _, _, st = fit
    assert fx.STRIP_L + 2 * 0.4 <= 2 * f.X_IN
    assert dist(st["strip_mics"], body) > 0.5
    # four holes through the front face, one at each mic
    for x, z in f.mic_xz():
        assert not body.val().isInside(pl.cq.Vector(x, pl.P_D0 + 1.0, z))


def test_board_over_the_speaker(fit):
    _, _, _, st = fit
    assert dist(st["spk_speaker"], st["core_pcb"]) >= 2.0
    assert dist(st["spk_speaker"], st["screws"]) >= 0.5
    assert f.CORE_Z0 + fx.core_top() <= f.Z_CEIL - 1.0


def test_fpc_long_enough():
    assert f.fpc_length() < 200.0 - 50.0          # the supplied cable is 20 cm


def test_keepers_press_the_strip(fit):
    _, base, _, st = fit
    k = f.keepers()
    # only the planned squeeze: KEEPER_SQUEEZE deep over each finger's face, nothing else on the strip touched
    zt = f.STRIP_ZC + fx.STRIP_W / 2 - 0.5
    z0 = f.STRIP_ZC - fx.STRIP_W / 2
    face = 2 * (f.KEEPER_W * (zt - max(z0, pl.BASE_T)) - 3.14159 * (fx.STRIP_HOLE_D / 2) ** 2) * f.KEEPER_SQUEEZE
    # (each finger is centred on the strip's M3 hole: it presses the board round the hole)
    assert vol(st["strip_pcb"], k) == pytest.approx(face, rel=0.05)
    for n, p in st.items():
        if n.startswith("strip_") and n != "strip_pcb":
            assert vol(p, k) < 0.01, n
    # the fingers stand clear of the body's band walls when the base goes on
    with f.flex():
        assert vol(k, f.body()) < 0.01


def test_strip_slides_in():
    """The strip, its parts and the FPC connector, swept from the band's open end up to its place, offset back by
    STRIP_SLIDE (clear of the pins' 0.6), touch nothing of the body."""
    with f.flex():
        body = f.body()
        parts = f.strip()
    for n, p in parts.items():
        s = p.translate((0, f.STRIP_SLIDE, 0))
        for dz in (0.0, -4.0, -8.0, -12.0, -16.0):
            assert vol(s.translate((0, 0, dz)), body) < 0.01, (n, dz)


def test_pins_engage_the_strip():
    assert f.PIN_TIP - (f.Y_FRONT_IN + f.GASKET_T) == pytest.approx(f.PIN_IN)
    assert f.STRIP_SLIDE > f.PIN_IN
