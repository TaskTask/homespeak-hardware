# Copyright (c) 2026 TaskTask LLC
# SPDX-License-Identifier: MIT
"""Two-piece plinth: the base fits and is held, every cable and part is enclosed, both rear exits work."""
import math
import os
import sys

import cadquery as cq
import pytest

sys.path.insert(0, os.path.dirname(os.path.dirname(os.path.abspath(__file__))))
import enclosure as e  # noqa: E402
import hardware as hw  # noqa: E402
import plinth as pl  # noqa: E402
import slab as s  # noqa: E402


@pytest.fixture(scope="module")
def asm():
    return e.assembly()


@pytest.fixture(scope="module", params=["port", "cable"])
def mode_parts(request):
    prev = pl.REAR_EXIT
    pl.REAR_EXIT = request.param
    try:
        yield request.param, pl.build()
    finally:
        pl.REAR_EXIT = prev


def vol(a, c):
    i = a.intersect(c)
    return i.val().Volume() if i.solids().size() else 0.0


def inside(part, v):
    return part.val().isInside(v)


def test_base_fills_rebate_flush(asm):
    body, base = asm["plinth"], asm["base"]
    assert abs(base.val().BoundingBox().zmin) < 1e-6 and abs(body.val().BoundingBox().zmin) < 1e-6
    x0, x1, y0, y1 = pl.rebate()
    xm, ym = (x0 + x1) / 2, (y0 + y1) / 2
    for edge, inward in ((cq.Vector(xm, y0, 0), cq.Vector(0, 1, 0)), (cq.Vector(xm, y1, 0), cq.Vector(0, -1, 0)),
                         (cq.Vector(x0, ym, 0), cq.Vector(1, 0, 0)), (cq.Vector(x1, ym, 0), cq.Vector(-1, 0, 0))):
        p = edge + cq.Vector(0, 0, pl.BASE_T / 2)
        if pl.REAR_EXIT == "cable" and edge.y == y1:
            p = p + cq.Vector(-20.0, 0, 0)                         # beside the cable tab
        if edge.y == y0:
            p = p + cq.Vector(-20.0, 0, 0)                         # beside the sensor tab
        assert inside(body, p - inward * 0.5)                      # rim outside the rebate edge
        assert not inside(base, p + inward * (pl.BASE_CLR / 2))    # gap
        assert inside(base, p + inward * (pl.BASE_CLR + 0.5))      # base inside it
    # the base's top face bears on the body's rebate ceiling (solid just above it away from cavities)
    assert inside(body, cq.Vector(-30.0, -20.0, pl.BASE_T + 0.3))


def test_base_screws(asm):
    body, base = asm["plinth"], asm["base"]
    hc, dc, c, lay = pl.BS_CBORE_H, pl.BS_CBORE_D, pl.BS_CLR_D, hw.BRIDGE_LAYER
    # button head fits its counterbore, sits below the underside, and has >= 2 mm of base plastic under it
    assert dc >= hw.BH_HEAD_D + 0.4 and hw.BH_HEAD_H < hc <= hw.BH_HEAD_H + 0.5
    assert pl.BASE_T - hc >= 2.0
    for x, y in pl.BASE_SCREWS:
        # flat counterbore open at the underside, round, with a flat floor (the bridge layers) at BS_CBORE_H
        for k in range(8):
            a = 2 * math.pi * k / 8
            r = dc / 2 - 0.2
            assert not inside(base, cq.Vector(x + r * math.cos(a), y + r * math.sin(a), hc - 0.1))
            if abs(r * math.sin(a)) > c / 2 + 0.1:                                             # off the bridge slot
                assert inside(base, cq.Vector(x + r * math.cos(a), y + r * math.sin(a), hc + 0.1))     # head seat
        # the counterbore keeps >= 1 mm of base round it (the side screws get a lug that reaches into the rim)
        for k in range(16):
            a = 2 * math.pi * k / 16
            for rr in (dc / 2 + 0.2, dc / 2 + pl.BS_LUG_WALL - 0.2):
                assert inside(base, cq.Vector(x + rr * math.cos(a), y + rr * math.sin(a), pl.BED_CH + 0.2)), (x, y, k)
            # ... and the rim round a lug keeps >= 1.2 mm of wall to the outside
            rr = pl.lug_r() + pl.BASE_CLR + 0.2
            px, py = x + rr * math.cos(a), y + rr * math.sin(a)
            if not inside(base, cq.Vector(px, py, 0.3)):
                assert inside(body, cq.Vector(px, py, 1.0)), (x, y, k)
    for x, y in pl.lug_screws():
        assert pl.P_W / 2 - abs(x) - pl.lug_r() - pl.BASE_CLR >= 1.2
        # stacked bridges: layer 1 leaves a slot (clearance width, along X), layer 2 a square, then the round hole
        z1, z2 = hc + lay / 2, hc + 1.5 * lay
        assert not inside(base, cq.Vector(x + dc / 2 - 0.3, y, z1))       # slot runs the counterbore's width
        assert inside(base, cq.Vector(x, y + c / 2 + 0.2, z1))            # strips either side of it
        assert not inside(base, cq.Vector(x + c / 2 - 0.1, y + c / 2 - 0.1, z2))   # square corner
        assert inside(base, cq.Vector(x + c / 2 + 0.2, y, z2))
        assert inside(base, cq.Vector(x + c / 2 - 0.05, y + c / 2 - 0.05, z2 + lay))   # round above it
        assert inside(base, cq.Vector(x + c / 2 + 0.3, y, pl.BASE_T - 0.3))
        assert not inside(base, cq.Vector(x, y, pl.BASE_T - 0.3))
        # insert hole (4.6 x 6.5 for a 5 mm OD x 6 insert), then the tip relief, then solid
        assert abs(pl.BS_INSERT_D - (hw.PLINTH_INSERT_OD - 0.4)) < 1e-9 and abs(pl.BS_INSERT_L - (hw.PLINTH_INSERT_LEN + 0.5)) < 1e-9
        assert not inside(body, cq.Vector(x + pl.BS_INSERT_D / 2 - 0.1, y, pl.BASE_T + pl.BS_INSERT_L - 0.2))
        assert inside(body, cq.Vector(x + pl.BS_INSERT_D / 2 - 0.1, y, pl.BASE_T + pl.BS_INSERT_L + 0.2))
        z_relief = pl.BASE_T + pl.BS_INSERT_L + hw.TIP_RELIEF_L
        assert not inside(body, cq.Vector(x, y, z_relief - 0.2))
        assert inside(body, cq.Vector(x, y, z_relief + 0.5))
        # >= 1.5 mm of plastic round the insert hole over its depth, and round the relief
        r = pl.BS_INSERT_D / 2 + pl.INSERT_WALL
        for k in range(16):
            a = 2 * math.pi * k / 16
            for z in (pl.BASE_T + 0.5, pl.BASE_T + pl.BS_INSERT_L / 2, pl.BASE_T + pl.BS_INSERT_L, z_relief):
                assert inside(body, cq.Vector(x + r * math.cos(a), y + r * math.sin(a), z)), (x, y, k, z)
        # clear of the feet
        for fx, fy in pl.feet():
            assert math.hypot(fx - x, fy - y) >= pl.FOOT_D / 2 + dc / 2 + 0.5


def test_base_inserts_both_modes(mode_parts):
    # >= 1.5 mm of plastic round every base insert hole and tip relief, with either rear exit
    _, parts = mode_parts
    body, base = parts["plinth"], parts["base"]
    r = pl.BS_INSERT_D / 2 + pl.INSERT_WALL
    for x, y in pl.BASE_SCREWS:
        for k in range(24):
            a = 2 * math.pi * k / 24
            for z in (pl.BASE_T + 0.3, pl.BASE_T + 3.0, pl.BASE_T + pl.BS_INSERT_L,
                      pl.BASE_T + pl.BS_INSERT_L + hw.TIP_RELIEF_L):
                assert inside(body, cq.Vector(x + r * math.cos(a), y + r * math.sin(a), z)), (x, y, k, z)
        # the counterbore is cut in the base in both modes
        assert not inside(base, cq.Vector(x + pl.BS_CBORE_D / 2 - 0.2, y + 0.0, 1.0))


def test_base_screw_length():
    # M3 x BS_L button head: the head seats at BS_CBORE_H. The screw passes the base, runs through the whole insert
    # (full thread engagement) and stops >= 0.5 mm short of the end of the tip relief (never bottoms out).
    tip = pl.BS_CBORE_H + pl.BS_L
    insert_end = pl.BASE_T + hw.PLINTH_INSERT_LEN               # insert pressed flush with the body's rebate face
    hole_end = pl.BASE_T + pl.BS_INSERT_L + hw.TIP_RELIEF_L
    assert tip >= insert_end + 0.5, (tip, insert_end)
    assert tip <= hole_end - 0.5, (tip, hole_end)
    assert pl.BS_L in (6.0, 8.0, 10.0, 12.0, 16.0)            # a stock ISO 7380 length


def test_underside_closed(mode_parts):
    # 0.5 mm below the base top (above the foot recesses and countersinks), the whole footprint is body or base,
    # except the screw holes (filled by the screws)
    _, parts = mode_parts
    body, base = parts["plinth"], parts["base"]
    z = pl.BASE_T - 0.5
    bad = []
    for i in range(0, 35):
        x = -pl.P_W / 2 + 1.0 + i * (pl.P_W - 2.0) / 34
        for j in range(0, 31):
            y = pl.P_D0 + 1.0 + j * (pl.P_D1 - pl.P_D0 - 2.0) / 30
            if any(math.hypot(x - sx, y - sy) < pl.BS_CLR_D / 2 + 0.3 for sx, sy in pl.BASE_SCREWS):
                continue
            # outside the rounded corners
            cx, cy = abs(x) - (pl.P_W / 2 - pl.P_R), min(y - pl.P_D0 - pl.P_R, pl.P_D1 - pl.P_R - y)
            if cx > 0 and cy < 0 and math.hypot(cx, cy) > pl.P_R - 1.0:
                continue
            v = cq.Vector(x, y, z)
            if not (inside(body, v) or inside(base, v)):
                bad.append((round(x, 1), round(y, 1)))
    # the gap round the base is BASE_CLR wide: allow samples that land in it
    x0, x1, y0, y1 = pl.rebate()
    gx = pl.groove_x()
    tab_x = (gx - s.RIBBON_W / 2 - pl.EXIT_CLR, gx + s.RIBBON_W / 2 + pl.EXIT_CLR)
    bad = [p for p in bad if not any(abs(math.hypot(p[0] - lx, p[1] - ly) - pl.lug_r()) < pl.BASE_CLR + 0.3
                                     for lx, ly in pl.lug_screws())]
    bad = [p for p in bad if min(abs(p[0] - x0), abs(p[0] - x1), abs(p[1] - y0), abs(p[1] - y1)) > pl.BASE_CLR + 0.3
           and not (p[1] > y1 and min(abs(p[0] - tab_x[0]), abs(p[0] - tab_x[1])) < pl.BASE_CLR + 0.3)]
    assert not bad, bad


def test_walls_closed(mode_parts):
    # 0.4 mm inside each outer wall, from the desk up to below the slab's notch, everything is solid except the
    # sensor window and the rear exit
    mode, parts = mode_parts
    body, base = parts["plinth"], parts["base"]
    zc = pl.PORT_ZC
    gx = pl.groove_x()
    z_top = 20.0
    pts = []
    for k in range(0, 33):
        x = -pl.P_W / 2 + pl.P_R + k * (pl.P_W - 2 * pl.P_R) / 32
        for z in [0.5 + 1.5 * i for i in range(int((z_top - 0.5) / 1.5) + 1)]:
            pts.append(("front", cq.Vector(x, pl.P_D0 + 0.4, z)))
            pts.append(("back", cq.Vector(x, pl.P_D1 - 0.4, z)))
    for k in range(0, 29):
        y = pl.P_D0 + pl.P_R + k * (pl.P_D1 - pl.P_D0 - 2 * pl.P_R) / 28
        for z in [0.5 + 1.5 * i for i in range(int((z_top - 0.5) / 1.5) + 1)]:
            pts.append(("left", cq.Vector(-pl.P_W / 2 + 0.4, y, z)))
            pts.append(("right", cq.Vector(pl.P_W / 2 - 0.4, y, z)))
    bad = []
    for side, v in pts:
        if inside(body, v) or inside(base, v):
            continue
        if side == "front" and pl.SENS_COVER == "open" and \
                math.hypot(v.x - pl.SENS_WIN_X, v.z - pl.SENS_WIN_Z) <= pl.SENS_WIN_D / 2 + 0.1:
            continue
        if side == "front" and pl.SENS_COVER == "slots" and abs(v.z - pl.SENS_WIN_Z) <= pl.SENS_SLOT_H / 2 + 0.1 \
                and min(abs(v.x - x) for x in pl.sensor_slot_xs()) <= pl.SENS_SLOT_W / 2 + 0.1:
            continue
        if side == "back" and mode == "cable" and abs(v.x - gx) <= s.RIBBON_W / 2 + pl.EXIT_CLR + 0.1 and \
                v.z <= pl.BASE_T + s.RIBBON_T + 0.4 + 0.1:
            continue
        if side == "back" and mode == "port" and abs(v.x - pl.PORT_X) <= pl.PORT_PLATE[0] / 2 + pl.PORT_CLR + 0.1 \
                and abs(v.z - zc) <= pl.PORT_PLATE[1] / 2 + pl.PORT_CLR + 0.1:
            continue                                                       # the socket's recess (its plate fills it)
        if abs(v.z - pl.BASE_T) < 0.6 and (abs(abs(v.x) - (pl.P_W / 2 - pl.RIM)) < 0.6 or
                                          min(abs(v.y - pl.P_D0 - pl.RIM), abs(v.y - pl.P_D1 + pl.RIM)) < 0.6):
            continue
        bad.append((side, round(v.x, 1), round(v.y, 1), round(v.z, 1)))
    assert not bad, bad


def test_slot_and_passage_covered_by_tongue(asm):
    # looking down the slot, the passage is under the tongue: points just above the passage top are tongue
    back = asm["back"]
    for x in (s.CHAN_X0 - pl.PASS_CLR + 0.5, (s.CHAN_X0 + s.CHAN_X1) / 2, s.CHAN_X1 + pl.PASS_CLR - 0.5):
        for z in (s.TONGUE_Z1 - 0.5, (s.CHAN_Z1 + s.TONGUE_Z1) / 2):
            assert inside(back, pl.to_desk_pt((x, s.TONGUE_Y0 + 0.5, z)))
    # the passage passes a USB-C plug head (overmold up to 12.5 x 8)
    assert s.CHAN_X1 - s.CHAN_X0 + 2 * pl.PASS_CLR >= 13.0
    assert s.TONGUE_Z1 - s.TONGUE_Z0 + 2 * pl.SLOT_CLR >= 8.0


def test_sensor_board_captured(asm):
    body, base = asm["plinth"], asm["base"]
    board = pl.sensor_board_box()
    assert vol(board, body) < 0.01 and vol(board, base) < 0.01
    w, h, t = pl.SENS_BOARD
    gy = pl.SENS_Y0 + pl.SENS_GAP
    zm = pl.BASE_T + h / 2
    x0 = pl.SENS_X
    for sx in (-1, 1):
        x = x0 + sx * (w / 2 - 0.4)                                      # the guides hold the board's edges
        c = pl.SENS_CLR
        assert inside(body, cq.Vector(x, gy - c - 0.4, zm))
        assert inside(body, cq.Vector(x, gy + t + c + 0.4, zm))
        assert inside(body, cq.Vector(x0 + sx * (w / 2 + c + 0.4), gy + t / 2, zm))
        assert not inside(body, cq.Vector(x0 + sx * (w / 2 + c - 0.1), gy + t / 2, zm))  # clearance at the edge
    assert inside(base, cq.Vector(x0, gy + t / 2, pl.BASE_T - 0.3))     # base under its bottom edge
    assert pl.SENS_Z1 - (pl.BASE_T + h) <= 1.0                          # little room to rattle up
    # final photo numbers (2026-12-04): element 9.75 from the left edge and 8.3 up; standard 1.6 PCB
    assert abs(w / 2 + pl.SENS_ELEM_DX - 9.75) < 1e-9 and abs(pl.SENS_ELEM_DZ - 8.3) < 1e-9 and t == 1.6
    # the window is centred on the sensing element and covers it within +-SENS_ELEM_TOL
    assert abs(pl.SENS_WIN_Z - (pl.BASE_T + pl.SENS_ELEM_DZ)) < 1e-6
    assert abs(pl.SENS_WIN_X - pl.SENS_X - pl.SENS_ELEM_DX) < 1e-6
    assert pl.SENS_WIN_D / 2 >= pl.SENS_ELEM_TOL + 0.5
    assert abs(pl.SENS_ELEM_DX) + pl.SENS_WIN_D / 2 < w / 2 - pl.SENS_LIP        # window inside the open pocket
    assert pl.SENS_WIN_D / 2 < pl.SENS_ELEM_DZ < h - pl.SENS_WIN_D / 2
    # the tallest top-side parts clear the front wall; the lead band meets the header row at the bottom edge
    assert pl.SENS_GAP >= pl.SENS_PART_H + 0.3
    assert pl.LEAD_GROOVE_H >= pl.SENS_HEADER_Z + 0.5
    # room behind the board for the wires to bend away from the header
    assert pl.SENS_POCKET_D - pl.SENS_GAP - t - pl.SENS_CLR >= 6.0
    # the chip measured at the test fit (2.4 above the PCB) clears the front wall by >= 0.3
    assert pl.SENS_PART_H >= 2.4 and pl.SENS_GAP - pl.SENS_PART_H >= 0.3


def test_sensor_board_inserts(mode_parts):
    # The print of 4adab06: the board "can't get over the lip" (the rim in front of the rebate's edge stood in the
    # chip's way). With the base off, the board slides straight up from below the underside into its guides, parts side
    # forward. Its swept envelope, grown by FDM_CLR a side for print tolerance, must clear the body all the way; the
    # parts side carries the 2.4 mm chip height across the whole parts zone (left caps to right resistor network).
    # Seated, it must clear the base too, and the chip must clear the front wall with the board pushed forward.
    FDM_CLR = 0.25
    _, parts = mode_parts
    body, base = parts["plinth"], parts["base"]
    w, h, t = pl.SENS_BOARD
    gy = pl.SENS_Y0 + pl.SENS_GAP
    left_in, right_in = pl.SENS_PARTS_IN
    z1 = pl.BASE_T + h
    def envelope(z0):
        pcb = pl._box(-w / 2 - FDM_CLR, w / 2 + FDM_CLR, gy - FDM_CLR, gy + t + FDM_CLR, z0, z1)
        chip = pl._box(-w / 2 + left_in - FDM_CLR, w / 2 - right_in + FDM_CLR, gy - pl.SENS_PART_H - FDM_CLR, gy,
                       z0, z1)
        return pcb.union(chip)
    assert vol(envelope(-5.0), body) < 1e-3                           # the whole way in, from below the underside
    assert vol(envelope(pl.BASE_T + 0.01), base) < 1e-3               # seated, the base clear of it
    assert pl.SENS_GAP - pl.SENS_CLR - pl.SENS_PART_H >= 0.3 - 1e-9         # board forward in its guides: chip to wall
    # the base's tab closes the rim notch again: solid under the parts room, flush with the underside
    nx0, nx1 = pl.sensor_notch_x()
    yn = (pl.SENS_Y0 + pl.rebate()[2]) / 2
    for x in (nx0 + pl.BASE_CLR + 0.3, 0.0, nx1 - pl.BASE_CLR - 0.3):
        assert not inside(body, cq.Vector(x, yn, pl.BASE_T / 2))
        assert inside(base, cq.Vector(x, yn, 0.2)) and inside(base, cq.Vector(x, yn, pl.BASE_T - 0.2))
    assert inside(body, cq.Vector(0.0, pl.P_D0 + 0.4, 0.5))           # the front wall still runs down to the desk


def test_sensor_guides_clear_parts(asm):
    # the guides grip only the PCB edge and the bare back face: on the parts side they overlap <= 0.8 mm, clear of the
    # left-edge capacitors (1.3 in) and the right-edge resistor network (2.7 in), over the board's whole height
    body = asm["plinth"]
    w, h, t = pl.SENS_BOARD
    gy = pl.SENS_Y0 + pl.SENS_GAP
    left_in, right_in = pl.SENS_PARTS_IN
    x0 = pl.SENS_X
    assert pl.SENS_LIP <= 0.8
    assert pl.SENS_LIP <= min(left_in, right_in) - 0.3
    for z in [pl.BASE_T + 0.3 + k * (h - 0.6) / 10 for k in range(11)]:
        for yy in (gy - 0.1, gy - pl.SENS_PART_H, pl.SENS_Y0 + 0.1):                 # the parts' height, in front
            # nothing in front of the board from SENS_LIP in from each edge
            assert not inside(body, cq.Vector(x0 - w / 2 + pl.SENS_LIP + 0.05, yy, z)), z
            assert not inside(body, cq.Vector(x0 + w / 2 - pl.SENS_LIP - 0.05, yy, z)), z
        # the lip itself is there, so the board is held in front
        assert inside(body, cq.Vector(x0 - w / 2 + pl.SENS_LIP - 0.2, gy - pl.SENS_CLR - 0.2, z))
        assert inside(body, cq.Vector(x0 + w / 2 - pl.SENS_LIP + 0.2, gy - pl.SENS_CLR - 0.2, z))
        # behind the board the guides overlap the bare back face by SENS_LEDGE
        assert inside(body, cq.Vector(x0 - w / 2 + pl.SENS_LEDGE - 0.2, gy + t + pl.SENS_CLR + 0.2, z))
        assert inside(body, cq.Vector(x0 + w / 2 - pl.SENS_LEDGE + 0.2, gy + t + pl.SENS_CLR + 0.2, z))


def test_port_socket(asm):
    # the default build is the panel receptacle
    with open(pl.__file__) as f:
        assert 'REAR_EXIT = "port"' in f.read()
    body, base = asm["plinth"], asm["base"]
    port = pl.port_box()
    assert vol(port, body) < 0.01 and vol(port, base) < 0.01
    pw, ph, pt = pl.PORT_PLATE
    mw, mh, ml = pl.PORT_MODULE
    zc, cl = pl.PORT_ZC, pl.PORT_CLR
    yf = pl.P_D1 - pl.PORT_WALL
    # the plate sits flush in its recess: floor behind it all round the module opening, recess as deep as the plate
    assert abs(pl.PORT_WALL - (pt + cl)) < 1e-9
    for x in (pl.PORT_X - pw / 2 + 0.5, pl.PORT_X + pw / 2 - 0.5):
        assert inside(body, cq.Vector(x, yf - 0.3, zc))                         # recess floor at the plate's ends
        assert not inside(body, cq.Vector(x, yf + 0.3, zc))                     # recess
    for z in (zc - ph / 2 + 0.3, zc + ph / 2 - 0.3):
        assert inside(body, cq.Vector(pl.PORT_X, yf - 0.3, z))                  # floor above and below the opening
    for x in (pl.PORT_X - pw / 2 - cl - 0.3, pl.PORT_X + pw / 2 + cl + 0.3):
        assert inside(body, cq.Vector(x, pl.P_D1 - 0.3, zc))                    # back face beside the recess
    # the module passes through the wall into a pocket with room for the wire bend
    assert not inside(body, cq.Vector(pl.PORT_X, yf - 1.0, zc))
    assert pl.port_y0() <= yf - ml - 5.0
    # on the flat back face (clear of the bed chamfer and the top fillet); the pocket stays above the base
    assert zc - ph / 2 - cl >= pl.BED_CH + 1.0 and zc + ph / 2 + cl <= pl.P_H - pl.P_R - 1.0
    assert zc - mh / 2 - cl >= pl.BASE_T
    # >= 2.5 mm of side wall beside the recess; base inserts clear of the pocket
    assert pl.P_W / 2 - (abs(pl.PORT_X) + pw / 2 + cl) >= 2.5
    for x, y in pl.BASE_SCREWS:
        r = pl.BS_INSERT_D / 2 + pl.INSERT_WALL
        assert not (abs(x - pl.PORT_X) < mw / 2 + cl + r and y > pl.port_y0() - r), (x, y)


def test_port_screws(asm):
    # two M2 screws through the plate's holes into self-tapping pilots: within the plate, clear of the module, a
    # blind pilot 1 mm past the tip with >= 1 mm of plastic round it, heads on the plate (reachable from outside)
    body = asm["plinth"]
    pw, ph, pt = pl.PORT_PLATE
    mw = pl.PORT_MODULE[0]
    zc = pl.PORT_ZC
    yf = pl.P_D1 - pl.PORT_WALL
    d, length = pl.PORT_SCREW
    assert pl.PORT_HOLE_DX / 2 + d / 2 + 0.5 <= pw / 2                          # holes inside the plate
    assert 1.4 <= pl.PORT_PILOT_D <= 1.8                                         # M2 self-tapping pilot
    engage = length - pt
    assert engage >= 5.0
    for sx in pl.port_screw_xs():
        # pilot along the screw's length, blind just past the tip
        for k in range(int(engage) + 1):
            assert not inside(body, cq.Vector(sx, yf - 0.05 - k * (engage - 0.1) / int(engage), zc)), (sx, k)
        assert inside(body, cq.Vector(sx, yf - engage - 1.5, zc))
        # >= 1 mm of plastic round the pilot (the module pocket is the nearest cavity)
        r = pl.PORT_PILOT_D / 2 + 1.0
        for k in range(12):
            a = 2 * math.pi * k / 12
            for y in (yf - 1.0, yf - engage / 2, yf - engage):
                assert inside(body, cq.Vector(sx + r * math.cos(a), y, zc + r * math.sin(a))), (sx, k, y)
    assert pl.PORT_HOLE_DX / 2 - pl.PORT_PILOT_D / 2 - (mw / 2 + pl.PORT_CLR) >= 1.0


def test_print_orientation():
    pp = e.print_parts()
    body, base = pp["nightstand_plinth"], pp["nightstand_plinth_base"]
    for part in (body, base):
        bb = part.val().BoundingBox()
        assert abs(bb.zmin) < 1e-6
        assert bb.xlen <= 220 and bb.ylen <= 220 and bb.zlen <= 250      # fits a 220 x 220 bed with room
    # body prints on its top face (flat, at the bed): the top face's centre point touches the bed
    assert inside(body, cq.Vector(-40.0, -pl.P_D1 + 10.0, 0.3))
    # base prints on its underside
    assert inside(base, cq.Vector(-20.0, 20.0, 0.3))


def test_layout_follows_the_channel():
    # the slab's channel is at the board's USB-C end, which (seen from the front) is the plinth's left: the passage,
    # the rear socket, its tunnel and slack bay are all on that side; the ballast sits on the other. The sensor window
    # is keyed to the sensor board and doesn't move.
    assert pl.SIDE == -1
    assert pl.groove_x() < -30.0
    assert pl.PORT_X * pl.SIDE > 0 and all(x * pl.SIDE > 0 for x in pl.port_tun_x())
    x0, x1 = pl.W_POCKET[:2]
    assert (x0 + x1) / 2 * pl.SIDE < 0
    assert abs(pl.SENS_WIN_X - 1.5) < 1e-9


@pytest.fixture(scope="module", params=["slots", "skin", "open"])
def cover_body(request):
    prev = pl.SENS_COVER
    pl.SENS_COVER = request.param
    try:
        yield request.param, pl.body()
    finally:
        pl.SENS_COVER = prev


def test_sensor_cover(cover_body):
    # each cover passes light to the sensing element over its +-SENS_ELEM_TOL position tolerance, stays inside the
    # pocket's open front, and (slots) blocks a straight-on view of the board
    mode, body = cover_body
    assert pl.SENS_COVER in ("slots", "skin", "open")
    with open(pl.__file__) as f:
        assert 'SENS_COVER = "slots"' in f.read()                     # default: works with any filament colour
    x0, z0, tol = pl.SENS_WIN_X, pl.SENS_WIN_Z, pl.SENS_ELEM_TOL
    w = pl.SENS_BOARD[0]
    yo, yi = pl.P_D0, pl.SENS_Y0                                       # outer face, inner face of the front wall
    if mode == "open":
        assert not inside(body, cq.Vector(x0, yo + pl.FRONT_WALL / 2, z0))
    elif mode == "skin":
        # a closed skin SENS_SKIN_T thick (2 to 3 layers' worth; one line of a 0.4 nozzle) over a recess that covers
        # the element's tolerance with margin, chip right behind it
        assert 0.4 <= pl.SENS_SKIN_T <= 0.6 and pl.SENS_SKIN_D / 2 >= tol + 1.5
        assert abs(x0) + pl.SENS_SKIN_D / 2 < w / 2 - pl.SENS_LIP
        for dx, dz in ((0, 0), (tol, 0), (-tol, 0), (0, tol), (0, -tol)):
            assert inside(body, cq.Vector(x0 + dx, yo + pl.SENS_SKIN_T / 2, z0 + dz))          # skin
            assert not inside(body, cq.Vector(x0 + dx, yo + pl.SENS_SKIN_T + 0.1, z0 + dz))    # recess behind it
        assert yi + pl.SENS_GAP - pl.SENS_PART_H - (yo + pl.SENS_SKIN_T) <= 1.8                # chip close behind
    else:
        xs = pl.sensor_slot_xs()
        pitch = pl.SENS_SLOT_W + pl.SENS_SLOT_RIB
        assert 3 <= pl.SENS_SLOT_N <= 5 and 0.6 <= pl.SENS_SLOT_W <= 0.8 and 0.8 <= pl.SENS_SLOT_RIB <= 1.0
        span = pl.SENS_SLOT_N * pl.SENS_SLOT_W + (pl.SENS_SLOT_N - 1) * pl.SENS_SLOT_RIB
        assert span / 2 >= tol + 1.0 and pl.SENS_SLOT_H / 2 >= tol + 1.0                       # covers the element
        assert abs(x0) + span / 2 + pl.FRONT_WALL * math.tan(math.radians(pl.SENS_SLOT_ANGLE)) < w / 2 - pl.SENS_LIP
        ym = yo + pl.FRONT_WALL / 2
        for x in xs:
            for dz in (-pl.SENS_SLOT_H / 2 + 0.3, 0, pl.SENS_SLOT_H / 2 - 0.3):
                assert not inside(body, cq.Vector(x, ym, z0 + dz)), (x, dz)                    # slot open
            assert inside(body, cq.Vector(x, ym, z0 + pl.SENS_SLOT_H / 2 + 0.3))               # closed ends
        for x in xs[:-1]:
            assert inside(body, cq.Vector(x + pitch / 2, ym, z0))                              # ribs
        # louvred: no straight-on (along Y) line passes through the wall anywhere across the grille
        for i in range(int(span * 20) + 41):
            x = x0 - span / 2 - 1.0 + i * 0.05
            for dz in (-1.5, 0.0, 1.5):
                assert any(inside(body, cq.Vector(x, yo + 0.05 + k * 0.1, z0 + dz)) for k in range(16)), (x, dz)
