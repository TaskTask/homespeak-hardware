# Copyright (c) 2026 TaskTask LLC
# SPDX-License-Identifier: MIT
import os, sys
import cadquery as cq
import pytest

sys.path.insert(0, os.path.dirname(os.path.dirname(os.path.abspath(__file__))))
import board  # noqa: E402
import bezel_test_plate as tp  # noqa: E402


@pytest.fixture(scope="module")
def plate():
    return tp.build()


def _hits(solid, x, y, z):
    return solid.val().isInside(cq.Vector(x, y, z))


def test_hole_centers():
    exp = [(3.525, 3.6), (119.725, 3.6), (119.725, 70.4), (3.525, 70.4)]
    for (x, y), (ex, ey) in zip(board.hole_centers(), exp):
        assert abs(x - ex) < 0.01 and abs(y - ey) < 0.01


def test_glass_flush_with_bezel_face(plate):
    # The bezel's front face is the glass plane: material just behind it beside the opening, none in front.
    x, y = board.CX, board.CY + tp.WIN_H / 2 + 1.5
    assert _hits(plate, x, y, board.Z_GLASS + 0.05)
    assert not _hits(plate, x, y, board.Z_GLASS - 0.05)
    assert abs(plate.val().BoundingBox().zmin - board.Z_GLASS) < 0.01


def test_opening_clears_display_module(plate):
    # the whole module outline (with 0.2 mm per side to spare) is free through the plate's thickness
    cx, cy, w, h = board.display_rect()
    assert tp.WIN_W >= w + 0.4 and tp.WIN_H >= h + 0.4
    for z in (board.Z_GLASS + 0.05, board.Z_GLASS + tp.FRONT_T - 0.05):
        for px in (cx - w / 2 - 0.2, cx, cx + w / 2 + 0.2):
            for py in (cy - h / 2 - 0.2, cy, cy + h / 2 + 0.2):
                assert not _hits(plate, px, py, z), (px, py, z)


def test_pegs_fit_holes(plate):
    assert tp.PEG_D < board.HOLE_D
    for x, y in board.hole_centers():
        assert _hits(plate, x, y, board.Z_PCB_FRONT + 0.5)            # peg passes through the PCB
        assert _hits(plate, x + tp.PEG_D / 2 + 0.6, y, board.Z_PCB_FRONT - 0.2)   # standoff under the PCB
        assert not _hits(plate, x + tp.PEG_D / 2 + 0.6, y, board.Z_PCB_FRONT + 0.2)


def test_front_edges_softened(plate):
    bb = plate.val().BoundingBox()
    z = bb.zmin + 0.05
    # outer front perimeter is chamfered: a point just inside the outline at the face is empty
    assert not _hits(plate, bb.xmin + 0.2, board.CY - 15, z)
    assert _hits(plate, bb.xmin + 1.0, board.CY - 15, z)
    # window front edge is chamfered too
    wx = board.CX - tp.WIN_W / 2
    assert not _hits(plate, wx - 0.1, board.CY, z)
    assert _hits(plate, wx - 0.6, board.CY, z)
