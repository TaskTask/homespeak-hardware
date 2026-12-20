# Copyright (c) 2026 TaskTask LLC
# SPDX-License-Identifier: MIT
import itertools
import math
import os
import sys

import cadquery as cq
import pytest

sys.path.insert(0, os.path.dirname(os.path.dirname(os.path.abspath(__file__))))
import board as b  # noqa: E402
import enclosure as e  # noqa: E402
import hardware as hw  # noqa: E402
import plinth as pl  # noqa: E402
import slab as s  # noqa: E402


@pytest.fixture(scope="module")
def asm():
    return e.assembly()


@pytest.fixture(scope="module")
def cable_asm():
    prev = pl.REAR_EXIT
    pl.REAR_EXIT = "cable"
    try:
        yield e.assembly()
    finally:
        pl.REAR_EXIT = prev


def vol(a, c):
    i = a.intersect(c)
    return i.val().Volume() if i.solids().size() else 0.0


def inside(part, v):
    return part.val().isInside(v)


def test_no_part_overlap(asm):
    for (na, a), (nc, c) in itertools.combinations(asm.items(), 2):
        assert vol(a, c) < 0.01, (na, nc)


def test_tongue_fits_slot(asm):
    # tongue clears the slot walls by the slot clearance: probe just outside the tongue faces
    p = asm["plinth"]
    for x in (s.TONGUE_X0 + 20, b.CX, s.TONGUE_X1 - 20):
        y = s.TONGUE_Y0 + s.TONGUE_D / 2
        assert not inside(p, pl.to_desk_pt((x, y, s.TONGUE_Z0 - pl.SLOT_CLR / 2)))
        assert inside(p, pl.to_desk_pt((x, y, s.TONGUE_Z0 - pl.SLOT_CLR - 0.6)))
        assert not inside(p, pl.to_desk_pt((x, y, s.TONGUE_Z1 + pl.SLOT_CLR / 2)))
        assert inside(p, pl.to_desk_pt((x, y, s.TONGUE_Z1 + pl.SLOT_CLR + 0.6)))
    # the slot floor supports the tongue end
    assert inside(p, pl.to_desk_pt((b.CX, s.TONGUE_Y0 - pl.SLOT_CLR - 0.6, 0.0)))


def test_slab_sits_in_plinth(asm):
    # the slab's bottom edge is below the plinth top everywhere, so no gap shows at the joint
    for x in (s.OX0 + 1, b.CX, s.OX1 - 1):
        for z in (s.Z_F, s.Z_BO):
            assert pl.to_desk_pt((x, s.OY0, z)).z < pl.P_H - 0.5


def test_screws_reach_inserts(asm):
    p = asm["plinth"]
    for start, d in pl._screw_axes():
        # clear path from the counterbore up to the tongue
        for k in range(0, int(pl.SCREW_L - pl.BITE) + 1):
            assert not inside(p, start + d * (k + 0.01)), k
        cb = start + d * (pl.SCREW_L - pl.BITE + 1.0)
        assert not inside(p, cb + cq.Vector(pl.SCREW_CLR_D / 2 + 0.6, 0, 0))        # counterbore wider
        # counterbore reaches the underside
        t = (0.0 - start.z) / d.z
        assert t > 0
        assert abs((start + d * t).y) < pl.P_D1 and abs((start + d * t).x) < pl.P_W / 2
        assert pl.BITE >= 5.0 and pl.SCREW_L <= 12.0
    # M3x12 button head (ISO 7380): the head fits the counterbore with a flat seat, and there is >= 2 mm of plastic
    # between the seat and the slot floor
    assert pl.CBORE_D >= hw.BH_HEAD_D + 0.4
    assert pl.SCREW_L - pl.BITE - pl.SLOT_CLR >= hw.MIN_UNDER_HEAD
    # full thread engagement without bottoming out: the tip runs past the insert (pressed flush with the tongue's
    # bottom face) and stops >= 0.5 short of the tip relief's end, with the tongue seated or lifted by SLOT_CLR
    for gap in (0.0, pl.SLOT_CLR):
        assert pl.BITE - gap >= hw.INSERT_LEN + 0.5
        assert pl.BITE + gap <= s.INSERT_L + hw.TIP_RELIEF_L - 0.5


def test_tongue_inserts_held(asm):
    # each tongue insert hole (and tip relief) has >= 1.5 mm of plastic all round
    back = asm["back"]
    r = s.INSERT_D / 2 + hw.INSERT_WALL
    for x in s.INSERT_X:
        for k in range(16):
            a = 2 * math.pi * k / 16
            for yy in (s.TONGUE_Y0 + 0.5, s.TONGUE_Y0 + s.INSERT_L / 2, s.TONGUE_Y0 + s.INSERT_L,
                       s.TONGUE_Y0 + s.INSERT_L + hw.TIP_RELIEF_L):
                assert inside(back, pl.to_desk_pt((x + r * math.cos(a), yy, s.INSERT_Z + r * math.sin(a)))), (x, k)
        assert not inside(back, pl.to_desk_pt((x, s.TONGUE_Y0 + s.INSERT_L + hw.TIP_RELIEF_L - 0.2, s.INSERT_Z)))
        assert inside(back, pl.to_desk_pt((x, s.TONGUE_Y0 + s.INSERT_L + hw.TIP_RELIEF_L + 0.5, s.INSERT_Z)))


def test_cable_path_clear(cable_asm):
    asm = cable_asm
    # ribbon stand-in: plug head + run inside the slab, down the plinth passage onto the base, back along the tunnel
    rib = pl.to_desk(s.power_path())
    xc = s.RIB_XC
    down = pl._board_box(xc - s.RIBBON_W / 2, xc + s.RIBBON_W / 2, s.TONGUE_Y0 - 60.0, s.TONGUE_Y0,
                         s.RIB_Z0, s.RIB_Z0 + s.RIBBON_T)
    down = down.intersect(pl._box(-200, 200, -200, 200, pl.BASE_T + 0.1, 200))
    gx = pl.groove_x()
    z0 = pl.BASE_T + 0.1
    y_sr0, y_sr1, yc = pl.sr_zone()
    run = pl._box(gx - s.RIBBON_W / 2, gx + s.RIBBON_W / 2, -10.0, y_sr0 + 1.0, z0, z0 + s.RIBBON_T)
    # last stretch to the outside, through the slot above the base's tab
    out = pl._box(gx - s.RIBBON_W / 2, gx + s.RIBBON_W / 2, y_sr1 - 1.0, pl.P_D1 + 5, z0, z0 + s.RIBBON_T)
    for name, part in asm.items():
        for seg in (rib, down, run, out):
            assert vol(seg, part) < 0.01, name


def test_strain_relief_wave(cable_asm):
    asm = cable_asm
    # the ribbon has to weave under the roof tooth and over the base's two teeth: they overlap in height by SR_BITE,
    # and each gap still passes the ribbon
    body, base = asm["plinth"], asm["base"]
    gx = pl.groove_x()
    _, _, yc = pl.sr_zone()
    zt = pl.BASE_T + pl.SR_H / 2
    roof_tooth_bottom = zt - pl.SR_BITE / 2
    base_tooth_top = zt + pl.SR_BITE / 2
    assert inside(body, cq.Vector(gx, yc, roof_tooth_bottom + 0.2))
    assert not inside(body, cq.Vector(gx, yc, roof_tooth_bottom - 0.2))
    for yt in (yc - pl.SR_PITCH, yc + pl.SR_PITCH):
        assert inside(base, cq.Vector(gx, yt, base_tooth_top - 0.2))
        assert not inside(base, cq.Vector(gx, yt, base_tooth_top + 0.2))
    assert base_tooth_top > roof_tooth_bottom
    assert roof_tooth_bottom - pl.BASE_T >= s.RIBBON_T + 0.3
    assert pl.BASE_T + pl.SR_H - base_tooth_top >= s.RIBBON_T + 0.3


def test_port_cable_path_clear(asm):
    # the socket's round cable: down the passage onto the base, back along the tunnel to the overmold
    r = pl.PORT_CABLE_D / 2
    xc = (s.CHAN_X0 + s.CHAN_X1) / 2
    zc = (s.TONGUE_Z0 + s.TONGUE_Z1) / 2
    down = pl._board_box(xc - r, xc + r, s.TONGUE_Y0 - 60.0, s.TONGUE_Y0 - 0.5, zc - r, zc + r)
    down = down.intersect(pl._box(-200, 200, -200, 200, pl.BASE_T + 0.1, 200))
    run = pl._box(pl.PORT_X - r, pl.PORT_X + r, pl.TUN_Y0 + 6, pl.port_y0(), pl.BASE_T + 0.1,
                  pl.BASE_T + 2 * r + 0.1)
    for name, part in asm.items():
        for seg in (down, run):
            assert vol(seg, part) < 0.01, name
    # the slack bay holds about 10 cm of spare cable (three passes along its length)
    bay_len = pl.port_y0() - pl.SLACK_Y0
    tx0, tx1 = pl.port_tun_x()
    bay_w = tx1 - tx0
    assert 3 * bay_len >= 60 and bay_w >= 2 * pl.PORT_CABLE_D + 2 and pl.SLACK_H >= 2 * pl.PORT_CABLE_D


def test_weight_pocket_closed(asm):
    p = asm["plinth"]
    x0, x1, y0, y1, z1 = pl.W_POCKET
    # solid roof above the pocket and walls around it
    for x in (x0 + 5, (x0 + x1) / 2, x1 - 5):
        assert inside(p, cq.Vector(x, (y0 + y1) / 2, z1 + 0.8))
    pocket = pl._box(x0, x1, y0, y1, pl.BASE_T, z1)
    for start, d in pl._screw_axes():
        cb = cq.Workplane(obj=cq.Solid.makeCylinder(pl.CBORE_D / 2 + 1.5, 60,
                                                    start + d * (pl.SCREW_L - pl.BITE), d))
        assert vol(pocket, cb) < 0.01
    gx = pl.groove_x()
    assert vol(pocket, pl._box(gx - pl.TUN_W / 2 - 1.5, gx + pl.TUN_W / 2 + 1.5, -40, 40, 0, 10)) < 0.01
    assert min(abs(pl.PORT_TUN_X0 - x1), abs(pl.PORT_TUN_X0 - x0)) >= 1.5
    assert pl.SIDE * (pl.PORT_TUN_X0 - (x1 if pl.SIDE > 0 else x0)) > 0      # the tunnel is outboard of it
    # front pocket: solid roof (the slot is above it) and clear of the tongue-screw counterbores and the sensor
    fx0, fx1, fy0, fy1, fz1 = pl.W_FRONT
    for x in (fx0 + 1, fx1 - 1):
        for y in (fy0 + 1, fy1 - 1):
            assert inside(p, cq.Vector(x, y, fz1 + 1.5)), (x, y)
    front = pl._box(fx0, fx1, fy0, fy1, pl.BASE_T, fz1)
    for start, d in pl._screw_axes():
        cb = cq.Workplane(obj=cq.Solid.makeCylinder(pl.CBORE_D / 2 + 1.5, 60,
                                                    start + d * (pl.SCREW_L - pl.BITE), d))
        assert vol(front, cb) < 0.01
    assert min(abs(fx0), abs(fx1)) > pl.SENS_BOARD[0] / 2 + 2.0 and pl.SIDE * fx1 < 0   # the side away from the passage


def test_sensor_window_light_tight(asm):
    # straight lines from points on the screen opening to the sensor pocket interior all pass through solid
    parts = list(asm.values())
    sx = pl.SENS_BOARD[0] - 2 * pl.SENS_LIP
    y0 = pl.SENS_Y0
    targets = [cq.Vector(pl.SENS_X + x, y0 + pl.SENS_POCKET_D / 2, z) for x in (-sx / 3, 0, sx / 3)
               for z in (pl.BASE_T + 1.0, pl.SENS_WIN_Z, pl.SENS_Z1 - 1.0)]
    cx, cy = b.CX, b.CY
    screen = [pl.to_desk_pt((cx + dx, cy + dy, s.Z_F)) for dx in (-50, 0, 50) for dy in (-30, 0, 30)]
    for a in screen:
        for t in targets:
            blocked = False
            for k in range(1, 60):
                pnt = a + (t - a) * (k / 60.0)
                if any(inside(part, pnt) for part in parts):
                    blocked = True
                    break
            assert blocked, (a, t)
    # the window looks forward and sits low, below the screen's bottom edge
    assert pl.SENS_WIN_Z < pl.to_desk_pt((cx, s.OY0, s.Z_F)).z


def test_center_of_mass_inside_footprint(asm):
    # PETG 1.27 g/cm3 and wood PLA 1.15 g/cm3 printed at ~40 % effective density; board 40 g; steel 7.85 g/cm3
    # filling the weight pocket at 50 % packing.
    def mass_and_com(part, rho):
        v = part.val()
        return v.Volume() * rho / 1000.0, v.Center()
    items = [mass_and_com(asm["bezel"], 1.27 * 0.4), mass_and_com(asm["back"], 1.27 * 0.4),
             mass_and_com(asm["plinth"], 1.15 * 0.4), mass_and_com(asm["base"], 1.27 * 0.4)]
    items.append((40.0, pl.to_desk_pt((b.CX, b.CY, -2.0))))
    x0, x1, y0, y1, z1 = pl.W_POCKET
    steel = (x1 - x0) * (y1 - y0) * (z1 - pl.BASE_T) / 1000.0 * 7.85 * 0.5
    items.append((steel, cq.Vector((x0 + x1) / 2, (y0 + y1) / 2, (z1 + pl.BASE_T) / 2)))
    x0, x1, y0, y1, z1 = pl.W_FRONT
    steel = (x1 - x0) * (y1 - y0) * (z1 - pl.BASE_T) / 1000.0 * 7.85 * 0.5
    items.append((steel, cq.Vector((x0 + x1) / 2, (y0 + y1) / 2, (z1 + pl.BASE_T) / 2)))
    m = sum(i[0] for i in items)
    com = sum((i[1] * i[0] for i in items), cq.Vector(0, 0, 0)) / m
    assert pl.P_D0 + 10 < com.y < pl.P_D1 - 10, com
    # a 2 N push at the screen centre (where a finger lands), backward, must not tip it over the rear feet
    tap_z = pl.to_desk_pt((b.CX, b.CY, s.Z_F)).z
    pivot = min(y for _, y in pl.feet() if y > 0) + pl.FOOT_D / 2
    assert m / 1000.0 * 9.81 * (pivot - com.y) > 2.0 * tap_z, (m, com.y, tap_z)
    # sideways: the COM sits well inside the feet
    xs = [x for x, _ in pl.feet()]
    assert min(xs) + 10 < com.x < max(xs) - 10, com


def test_four_feet_in_base(asm):
    base = asm["base"]
    f = pl.feet()
    assert len(f) == 4
    for x, y in f:
        assert not inside(base, cq.Vector(x, y, pl.FOOT_H / 2))            # recess cut
        assert inside(base, cq.Vector(x, y, pl.FOOT_H + 0.5))               # floor above it
        for dx, dy in ((pl.FOOT_D / 2 + 0.8, 0), (-pl.FOOT_D / 2 - 0.8, 0), (0, pl.FOOT_D / 2 + 0.8),
                       (0, -pl.FOOT_D / 2 - 0.8)):
            assert inside(base, cq.Vector(x + dx, y + dy, pl.FOOT_H / 2)), (x, y, dx, dy)   # solid rim around it


def test_sensor_lead_path_clear(asm):
    # lead stand-in from the P4 plug down through the tongue and plinth passage, then along the groove to the pocket
    plug = pl.to_desk(s.p4_plug())
    down = pl._board_box(s.LEAD_CX - 1.5, s.LEAD_CX + 1.5, s.TONGUE_Y0 - 60.0, s.TONGUE_Y0,
                         s.LEAD_Z0 + 0.3, s.LEAD_Z1 - 0.3).intersect(pl._box(-200, 200, -200, 200,
                                                                                pl.BASE_T + 0.6, 200))
    lf = pl.lead_foot()
    by = sum(pl.LEAD_BAND_Y) / 2
    z0, z1 = pl.BASE_T + 0.3, pl.BASE_T + 2.5
    run1 = pl._box(lf.x - 1.5, lf.x + 1.5, by - 1.5, lf.y + 1.5, z0, z1)                     # forward to the band
    rx0, rx1 = sorted((pl.SENS_X + pl.SIDE * (pl.SENS_BOARD[0] / 2 - 4.0), lf.x + pl.SIDE * 1.5))
    run2 = pl._box(rx0, rx1, by - 1.5, by + 1.5, z0, z1)       # across into the pocket
    for name, part in asm.items():
        for seg in (plug, down, run1, run2):
            assert vol(seg, part) < 0.01, name


def test_plinth_narrower_than_slab():
    # The mockup: a foot about 70 % of the screen's width, with the slab overhanging both ends
    assert pl.P_W <= 0.75 * s.OW
    # tongue slot keeps >= 3 mm of plinth wall at each end
    for x in (s.TONGUE_X0, s.TONGUE_X1):
        assert pl.P_W / 2 - abs(pl.to_desk_pt((x, 0, 0)).x) - pl.SLOT_CLR >= 3.0
