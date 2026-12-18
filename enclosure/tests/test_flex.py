"""Flex fit study (plinth_flex.py): every part of the reSpeaker Flex Linear-4, the speaker and the rest fit in the
study body without touching it (except where they are meant to: pins, bosses, the speaker's clamp), and plinth.py is
back to the plain plinth after flex()."""
import os
import sys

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


def test_size(fit):
    bb = fit[0].val().BoundingBox()
    assert (bb.xlen, bb.ylen, bb.zlen) == pytest.approx((116.0, 93.0, 40.0), abs=0.01)


def test_nothing_collides(fit):
    body, base, slab, st = fit
    for n, p in st.items():
        if n in ("inserts", "screws", "feet"):
            continue
        assert vol(p, body) < 0.01, n
        assert vol(p, base) < 0.01, n
        assert vol(p, slab["bezel"]) < 0.01 and vol(p, slab["back"]) < 0.01, n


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
