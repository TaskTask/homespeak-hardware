# Copyright (c) 2026 TaskTask LLC
# SPDX-License-Identifier: MIT
import math
import os, sys
import cadquery as cq
import pytest

sys.path.insert(0, os.path.dirname(os.path.dirname(os.path.abspath(__file__))))
import board as b  # noqa: E402
import slab as s  # noqa: E402


@pytest.fixture(scope="module")
def parts():
    return s.build()


def inside(part, x, y, z):
    return part.val().isInside(cq.Vector(x, y, z))


def overlap(a, c):
    return a.intersect(c).val().Volume() if a.intersect(c).solids().size() else 0.0


def test_slab_thin_enough():
    assert s.SLAB_T <= 22.0


def test_parts_do_not_overlap(parts):
    assert overlap(parts["bezel"], parts["back"]) < 0.01


def test_lap_joint_engages(parts):
    # the bezel lip covers the back cover's inset wall from outside
    y = s.OCY
    assert inside(parts["bezel"], s.OX0 + s.LIP_T / 2, y, s.Z_SPLIT + s.LIP_H / 2)
    assert inside(parts["back"], s.OX0 + s.LIP_T + s.LIP_CLR + 0.3, y, s.Z_SPLIT + s.LIP_H / 2)


def test_button_tabs_clearance(parts):
    for y0, y1 in (b.BOOT_Y, b.RST_Y):
        cx, cy = sum(b.SW_X) / 2, (y0 + y1) / 2 + 1.5      # beside the pinhole
        gap = s.Z_BI - b.SW_H
        assert abs(gap - 0.5) <= 0.1
        assert inside(parts["back"], cx, cy, s.Z_BI + 0.1)          # tab material over the switch
        assert not inside(parts["back"], cx, cy, b.SW_H + 0.05)     # nothing touching the switch
        # the tab is free on three sides: slot beside it
        assert not inside(parts["back"], cx - s.TAB_W / 2 - s.TAB_SLOT / 2, cy, s.Z_BI + 1.0)


def test_screws_bite(parts):
    for x, y in s.BOSSES:
        tip = s.HEAD_SEAT - s.SCREW_L
        bite = s.Z_SPLIT - tip
        assert bite >= 4.5, bite
        assert tip >= s.Z_F + s.SKIN - 1e-6                     # never pokes through the front face
        assert inside(parts["bezel"], x + s.PILOT_D / 2 + 0.6, y, s.Z_SPLIT - 1.0)   # boss wall around the pilot
        assert not inside(parts["bezel"], x, y, tip + 0.2)                            # pilot reaches the tip


def test_screw_bosses_clear_board_and_leads(parts):
    pcb = s._box(-s.CLR, b.PCB_W + s.CLR, -s.CLR, b.PCB_H + s.CLR, b.Z_PCB_FRONT, 0)
    for x, y in s.BOSSES:
        boss = s._cyl(x, y, s.BOSS_D, s.Z_F, s.Z_BI)
        assert overlap(boss, pcb) < 0.01
        assert overlap(boss, s.power_path()) < 0.01
        assert overlap(boss, s.p4_plug()) < 0.01
    # every edge is free: the top pair sit above the board's top corners, wholly above the highest P1 plug on a short
    # edge (no lead runs higher); the bottom pair leave a lane >= 4 mm wide beside the board's side edge for a lead
    # coming down a side bay, and sit below the lowest P1 plug on a short edge
    p1_top = b.PCB_H - b.P1_EDGE_KEEP + b.P1_W / 2
    p1_bot = b.P1_EDGE_KEEP - b.P1_W / 2
    for x, y in s.BOSSES:
        if y > b.CY:
            assert y - s.BOSS_D / 2 >= p1_top + 0.5
            assert x + s.BOSS_D / 2 <= -s.CLR - 0.5 or x - s.BOSS_D / 2 >= b.PCB_W + s.CLR + 0.5
        else:
            assert y + s.BOSS_D / 2 <= p1_bot - 0.5
            assert x + s.BOSS_D / 2 <= -s.CLR - 4.0 or x - s.BOSS_D / 2 >= b.PCB_W + s.CLR + 4.0


def _outline_sdf(x, y):
    """Distance from (x, y) inside the slab's plan outline to its edge."""
    qx = abs(x - s.OCX) - (s.OW / 2 - s.CORNER_R)
    qy = abs(y - s.OCY) - (s.OH / 2 - s.CORNER_R)
    return s.CORNER_R - math.hypot(max(qx, 0), max(qy, 0)) - min(max(qx, qy), 0)


def test_corner_radius_leaves_screw_walls(parts):
    # the large plan corners (2026-12-08): every boss stays inside the outline, and each screw-head pocket in the back
    # cover keeps >= 1.2 mm (three perimeters) of wall to the outside, also at the rounded back edge
    assert s.CORNER_R >= 10.0
    for x, y in s.BOSSES:
        d = _outline_sdf(x, y)
        assert d - s.BOSS_D / 2 >= 1.0, (x, y, d)
        assert d - s.HEAD_D / 2 >= 1.2, (x, y, d)
        # just under the back face, past the round-over's 45-degree foot, the pocket wall is still there
        ux, uy = s.OCX - x, s.OCY - y
        n = math.hypot(ux, uy)
        px, py = x - ux / n * (s.HEAD_D / 2 + 0.3), y - uy / n * (s.HEAD_D / 2 + 0.3)
        assert inside(parts["back"], px, py, s.Z_BO - 0.3)
        assert not inside(parts["back"], x, y, s.Z_BO - 0.3)


def test_soft_edges_print_without_support(parts):
    # front and back perimeter edges are rounded, with a 45-degree chamfer foot on the bed face; the lap joint shows a
    # V reveal; the glass opening's corners are rounded
    bez, bk = parts["bezel"], parts["back"]
    y = s.OCY
    r, foot = s.FRONT_R, s.FRONT_R * (2 - math.sqrt(2))
    assert 2.0 <= r <= 3.5 and 0.5 <= s.BACK_R <= 1.5
    # the bed face starts `foot` in from the outline; its 45-degree chamfer meets the round tangentially
    assert not inside(bez, s.OX0 + foot - 0.05, y, s.Z_F + 0.02)
    assert inside(bez, s.OX0 + foot + 0.05, y, s.Z_F + 0.02)
    # the round: off the outline at the middle of the arc, back to full width at r
    mid = r - r / math.sqrt(2)
    assert not inside(bez, s.OX0 + mid - 0.05, y, s.Z_F + mid - 0.05)
    assert inside(bez, s.OX0 + 0.05, y, s.Z_F + r + 0.05)
    # back edge, same scheme
    fb = s.BACK_R * (2 - math.sqrt(2))
    assert not inside(bk, s.OX0 + fb - 0.05, y, s.Z_BO - 0.02)
    assert inside(bk, s.OX0 + fb + 0.05, y, s.Z_BO - 0.02)
    assert inside(bk, s.OX0 + 0.05, y, s.Z_BO - s.BACK_R - 0.05)
    # seam reveal: both parts chamfered at the joint's outer edge
    assert s.SEAM_CH > 0
    zs = s.Z_SPLIT + s.LIP_H
    assert not inside(bez, s.OX0 + 0.1, y, zs - 0.15)
    assert inside(bez, s.OX0 + 0.1, y, zs - s.SEAM_CH - 0.1)
    assert not inside(bk, s.OX0 + 0.1, y, zs + 0.15)
    assert inside(bk, s.OX0 + 0.1, y, zs + s.SEAM_CH + 0.1)
    # glass opening: small rounded corners at the glass (the lip's land), the lit corners still clear by >= 0.3
    zg = b.Z_GLASS - 0.05
    lcx, lcy, lw, lh = b.lit_rect()
    assert s.OPEN_R - (s.OPEN_R - s.OPEN_MARGIN) * math.sqrt(2) >= 0.3
    d = 0.29 / math.sqrt(2)
    for sx in (-1, 1):
        for sy in (-1, 1):
            assert inside(bez, s.OPEN_CX + sx * (s.OPEN_W / 2 - 0.1), s.OPEN_CY + sy * (s.OPEN_H / 2 - 0.1), zg)
            for z in (s.Z_F + 0.05, zg):
                assert not inside(bez, lcx + sx * (lw / 2 + d), lcy + sy * (lh / 2 + d), z)


def test_side_plug_clearance():
    assert s.SIDE_BAY >= 8.0 + s.CLR


def test_p1_plug_and_lead_fit(parts):
    # the measured P1 position: plug and lead clear both slab parts and stay inside the slab
    env = s.power_path()
    assert overlap(env, parts["bezel"]) < 0.01
    assert overlap(env, parts["back"]) < 0.01
    assert b.P1_H <= s.Z_BI - 0.5                         # the plug clears the back plate
    assert s.IX1 - (b.PCB_W + b.P1_PLUG_L) >= 2.0         # a plug on a short edge leaves 2 mm for the wires to turn


def test_p1_measured_position(parts):
    # P1 from a photo of the back (2026-12-08): side-entry header on the USB-C edge, below the receptacle, plug
    # going in from the right. Its plug sits in the USB-side bay, the wires have room to turn at its end, it is well
    # above the bottom corner boss and the R12 corner, and the lead runs down the lane by the board to the channel.
    assert b.P1_EDGE == "usb"
    lo, hi = b.P1_HOUSING_Y
    assert abs(b.P1_POS - (lo + hi) / 2) < 0.2 and hi < b.USB_Y - b.USB_W / 2       # centred on it, below the USB-C
    assert any(a <= b.P1_POS <= z for a, z in s.p1_positions("usb"))
    # the header housing itself (on the board, 4 tall) clears the back cover: posts, plate and walls
    housing = s._box(b.PCB_W - b.P1_HOUSING_D, b.PCB_W, lo, hi, 0.05, b.P1_H)
    assert overlap(housing, parts["back"]) < 0.01 and overlap(housing, parts["bezel"]) < 0.01
    # turn room past the (generous) plug envelope; a real MX1.25 plug ends 3-4 mm out, leaving ~7 mm
    assert s.IX1 - (b.PCB_W + b.P1_PLUG_L) >= 2.0
    bx, by = min(s.BOSSES, key=lambda p: (-p[0], p[1]))                              # bottom boss, USB side
    assert b.P1_POS - b.P1_W / 2 - (by + s.BOSS_D / 2) >= 15.0                       # far above it
    # the plug and its turn sit on the straight part of the side wall, clear of the cavity's rounded corners
    r = s._inner_r()
    assert b.P1_POS - b.P1_W / 2 >= s.IY0 + r and b.P1_POS + b.P1_W / 2 <= s.IY1 - r
    # the lane between the board's edge and that boss takes the lead (two 26 AWG wires, or the 4-pin lead)
    assert bx - s.BOSS_D / 2 - (b.PCB_W + s.CLR) >= s.WIRE_W + 0.5
    env = s.power_path()
    assert env.val().BoundingBox().xmax < s.IX1                                      # inside the side wall
    for part in parts.values():
        assert overlap(env, part) < 0.01
    assert overlap(env, s.p4_plug()) < 0.01                                          # passes the sensor lead


# P1's position is from a photo (2026-12-08). Sweep the plug and its lead over every position it could physically
# take on the bottom edge and both short edges (connector centre, mm along the edge from the bottom / BOOT-end corner,
# board seen from the back): it fits at every one, so an error in the photo reading can't matter.
P1_FITS = {"bottom": [(10.5, b.PCB_W - 10.5)],
           "usb": [(10.5, b.USB_Y - b.USB_W / 2 - b.P1_W / 2), (b.USB_Y + b.USB_W / 2 + b.P1_W / 2, b.PCB_H - 10.5)],
           "boot": [(10.5, b.PCB_H - 10.5)]}


@pytest.mark.parametrize("edge", ["bottom", "usb", "boot"])
def test_p1_fits_anywhere_it_can_be(parts, edge):
    assert P1_FITS[edge] == s.p1_positions(edge)          # every edge covered end to end (no boss in the way)
    for lo, hi in P1_FITS[edge]:
        n = max(2, int((hi - lo) / 4.0) + 1)
        for i in range(n):
            pos = lo + (hi - lo) * i / (n - 1)
            env = s.power_path(edge, pos)
            for name, part in parts.items():
                assert overlap(env, part) < 0.01, (edge, pos, name)


def test_no_board_usb_plug_allowance():
    # the board's own USB-C stays empty: no plug model left in the slab
    assert not hasattr(s, "PLUG_L") and not hasattr(s, "ribbon_path")


def test_insert_holes_in_tongue(parts):
    for x in s.INSERT_X:
        xr = x + s.INSERT_D / 2 - 0.1                                                     # outside the tip relief
        assert not inside(parts["back"], xr, s.TONGUE_Y0 + s.INSERT_L - 0.3, s.INSERT_Z)  # hole
        assert inside(parts["back"], xr, s.TONGUE_Y0 + s.INSERT_L + 0.3, s.INSERT_Z)      # its floor
        # >= 2 mm of wall around the 4 mm hole in z
        assert (s.INSERT_Z - s.INSERT_D / 2) - s.TONGUE_Z0 >= 2.0
        assert s.TONGUE_Z1 - (s.INSERT_Z + s.INSERT_D / 2) >= 2.0
        assert min(abs(x - s.CHAN_X0), abs(x - s.CHAN_X1)) - s.INSERT_D / 2 >= 2.0


def test_board_clamped(parts):
    # back-cover posts touch the PCB back face around each hole; standoffs touch the front
    for x, y in b.hole_centers():
        assert inside(parts["back"], x + 2.4, y, 0.1)
        assert inside(parts["bezel"], x + 2.4, y, b.Z_PCB_FRONT - 0.1)


def test_p4_plug_and_lead_clear(parts):
    env = s.p4_plug()
    assert overlap(env, parts["bezel"]) < 0.01
    assert overlap(env, parts["back"]) < 0.01
    for x, y in s.BOSSES:
        assert overlap(env, s._cyl(x, y, s.BOSS_D, s.Z_F, s.Z_BI)) < 0.01


def test_tongue_channel_open_at_front(parts):
    # the cables drop into the tongue's channel from its front face as the back cover goes on (no plug threads
    # through a closed tunnel); the tongue keeps solid either side of it for the inserts
    y = s.TONGUE_Y0 + s.TONGUE_D / 2
    xc = (s.CHAN_X0 + s.CHAN_X1) / 2
    assert s.TONGUE_CHAN_OPEN
    assert not inside(parts["back"], xc, y, s.TONGUE_Z0 + 0.3)
    assert not inside(parts["back"], xc, y, s.CHAN_Z1 - 0.3)
    assert inside(parts["back"], s.CHAN_X0 - 1.0, y, s.TONGUE_Z0 + 0.5)
    assert inside(parts["back"], s.CHAN_X1 + 1.0, y, s.TONGUE_Z0 + 0.5)
    assert inside(parts["back"], xc, y, s.CHAN_Z1 + 0.5)            # back of the channel stays closed


def test_bezel_channel_notch_open_at_back(parts):
    # The dry fit (2026-12-08): a thin strip of the lap-joint lip closed the bezel's channel notch into a small
    # box. The notch now runs out through the lip, so with the board in the bezel the cables lay in from the back.
    xc = (s.CHAN_X0 + s.CHAN_X1) / 2
    assert s.BEZEL_NOTCH_OPEN
    for z in (s.CHAN_Z1 + 0.1, s.Z_SPLIT + s.LIP_H / 2, s.Z_SPLIT + s.LIP_H - 0.1):
        for y in (s.OY0 + 0.1, s.OY0 + s.LIP_T / 2, s.OY0 + s.LIP_T - 0.1):
            assert not inside(parts["bezel"], xc, y, z)
    # the lip stays whole either side of the notch, and the bezel's wall in front of the channel is untouched
    assert inside(parts["bezel"], s.CHAN_X0 - 1.0, s.OY0 + s.LIP_T / 2, s.Z_SPLIT + s.LIP_H / 2)
    assert inside(parts["bezel"], s.CHAN_X1 + 1.0, s.OY0 + s.LIP_T / 2, s.Z_SPLIT + s.LIP_H / 2)
    assert inside(parts["bezel"], xc, s.OY0 + s.WALL / 2, s.CHAN_Z0 - 0.3)
    # the back cover closes the gap from behind: solid above the channel, across the lip's height
    assert inside(parts["back"], xc, s.OY0 + 0.5, s.Z_SPLIT + s.LIP_H + 0.5)
    assert inside(parts["back"], xc, s.OY0 + s.LIP_T + s.LIP_CLR + 0.3, s.CHAN_Z1 + 0.3)


def test_glass_seat_and_light_lip(parts):
    # The test fit (2026-12-05): the 5.5 mm display module stood 1.5 mm proud at the old 4.0. Now the module sits
    # against a 0.8 mm lip that overlaps its inactive border by 1.2 mm, in a pocket 0.2 mm a side, and the PCB lands
    # on the standoffs.
    bez = parts["bezel"]
    assert b.DISP_T == 5.5
    module = s._box(b.CX - b.DISP_W / 2, b.CX + b.DISP_W / 2, b.CY - b.DISP_H / 2, b.CY + b.DISP_H / 2,
                    b.Z_GLASS, b.Z_PCB_FRONT)
    assert overlap(module, bez) < 0.01
    zl = s.Z_F + s.GLASS_LIP_T / 2                                    # in the lip
    zp = b.Z_GLASS + 0.5                                              # in the pocket, beside the module
    for sx in (-1, 1):
        for sy in (-1, 1):
            # lip in front of the module's border, 0.2 in from its edges and at its corners
            for x, y in ((b.CX + sx * (b.DISP_W / 2 - 0.2), b.CY + sy * 10),
                         (b.CX + sx * 10, b.CY + sy * (b.DISP_H / 2 - 0.2)),
                         (b.CX + sx * (b.DISP_W / 2 - 0.2), b.CY + sy * (b.DISP_H / 2 - 0.2))):
                assert inside(bez, x, y, zl), (x, y)
    # the lip reaches GLASS_LIP_W over the border all round, and the glass bears on its back face
    for x, y in ((b.CX - b.DISP_W / 2 + s.GLASS_LIP_W - 0.2, b.CY), (b.CX + b.DISP_W / 2 - s.GLASS_LIP_W + 0.2, b.CY),
                 (b.CX, b.CY - b.DISP_H / 2 + s.GLASS_LIP_W - 0.2), (b.CX, b.CY + b.DISP_H / 2 - s.GLASS_LIP_W + 0.2)):
        assert inside(bez, x, y, b.Z_GLASS - 0.1)
        assert not inside(bez, x, y, b.Z_GLASS + 0.1)
    assert abs(s.GLASS_LIP_T - (b.Z_GLASS - s.Z_F)) < 1e-9 and 0.6 <= s.GLASS_LIP_T <= 1.0
    assert 1.0 <= s.GLASS_LIP_W <= 1.5
    # close-fit pocket: wall GLASS_CLR beyond the module on all four sides
    for x, y in ((b.CX - b.DISP_W / 2 - s.GLASS_CLR - 0.1, b.CY), (b.CX + b.DISP_W / 2 + s.GLASS_CLR + 0.1, b.CY),
                 (b.CX, b.CY - b.DISP_H / 2 - s.GLASS_CLR - 0.1), (b.CX, b.CY + b.DISP_H / 2 + s.GLASS_CLR + 0.1)):
        assert inside(bez, x, y, zp)
    assert s.GLASS_CLR <= 0.25
    # Opening vs the measured black border (2026-12-09). The border's bottom (8.5, the ribbon edge) is the y = 0 /
    # P4 edge, toward the plinth; the lit area sits above the glass centre, and the opening with it.
    assert b.LIT_W == pytest.approx(95.5) and b.LIT_H == pytest.approx(54.7)
    assert b.LIT_DX == 0.0 and b.LIT_DY == pytest.approx(2.25) and s.OPEN_CY > b.CY
    assert min(b.P4_X) > 0 and s.TONGUE_Y1 < 0 < b.CY                     # P4 edge and tongue are at the bottom (y = 0)
    lcx, lcy, lw, lh = b.lit_rect()
    lit = {"left": lcx - lw / 2, "right": lcx + lw / 2, "bottom": lcy - lh / 2, "top": lcy + lh / 2}
    opn = {"left": s.OPEN_CX - s.OPEN_W / 2, "right": s.OPEN_CX + s.OPEN_W / 2,
           "bottom": s.OPEN_CY - s.OPEN_H / 2, "top": s.OPEN_CY + s.OPEN_H / 2}
    glass = {"left": b.CX - b.DISP_W / 2, "right": b.CX + b.DISP_W / 2,
             "bottom": b.CY - b.DISP_H / 2, "top": b.CY + b.DISP_H / 2}
    out = {"left": -1, "right": 1, "bottom": -1, "top": 1}
    for side, sg in out.items():
        border = sg * (lit[side] - glass[side])
        assert border == pytest.approx(-b.DISP_BORDER[side]), side          # lit area = glass less the border
        assert sg * (opn[side] - lit[side]) >= 0.3, side                    # opening clears the lit area
        over = sg * (glass[side] - opn[side])
        assert over >= s.GLASS_LIP_W and over >= 3.0, side                  # lip covers the black border
        assert b.DISP_BORDER[side] - over <= 0.5 + 1e-9, side               # at most 0.5 of it shows
        horiz = side in ("left", "right")
        pt = (lambda v: (v, lcy)) if horiz else (lambda v: (lcx, v))
        # open 0.3 beyond the lit edge through the whole lip; solid just beyond the opening at the glass (the land)
        # and in front of the border at the bezel face, beyond the bevel
        for z in (s.Z_F + 0.05, s.Z_F + s.GLASS_LIP_T / 2, zl + 0.3, b.Z_GLASS - 0.05):
            assert not inside(bez, *pt(lit[side] + sg * 0.3), z), (side, z)
        assert inside(bez, *pt(opn[side] + sg * 0.1), b.Z_GLASS - 0.05), side
        assert inside(bez, *pt(opn[side] + sg * (s.OPEN_BEVEL + 0.1)), s.Z_F + 0.05), side
        # 45-degree bevel on the front edge: open at the face up to OPEN_BEVEL beyond the opening, a land behind it
        assert not inside(bez, *pt(opn[side] + sg * (s.OPEN_BEVEL - 0.1)), s.Z_F + 0.05), side
        assert inside(bez, *pt(opn[side] + sg * 0.1), s.Z_F + s.OPEN_BEVEL + 0.05), side
        assert not inside(bez, *pt(opn[side] + sg * 0.2), s.Z_F + 0.3), side   # 45 deg: 0.2 out at 0.3 deep is open
        assert inside(bez, *pt(opn[side] + sg * 0.2), s.Z_F + 0.5), side
    assert 0.4 <= s.OPEN_BEVEL <= s.GLASS_LIP_T - 0.2                          # land >= 0.2 (one layer) at the glass
    # the PCB's front face lands on the standoffs (they reach exactly to it)
    for x, y in b.hole_centers():
        assert inside(bez, x + s.tp.STANDOFF_D / 2 - 0.3, y, b.Z_PCB_FRONT - 0.1)
        assert not inside(bez, x + s.tp.STANDOFF_D / 2 - 0.3, y, b.Z_PCB_FRONT + 0.1)


def test_mirrored_board_layout(parts):
    # The test fit (2026-12-05): seen from the back, the USB-C is on the right, BOOT/RST on the left, P4 on the
    # bottom edge near the USB-C end. The cable channel sits at the USB-C end, and the switch tabs over the switches.
    assert b.USB_X == b.PCB_W and max(b.SW_X) < b.CX and min(b.P4_X) > b.CX
    assert abs(b.USB_X - b.P4_X[1] - 12.5) < 1e-9
    assert min(s.CHAN_X0, s.CHAN_X1) > b.CX
    assert s.CHAN_X0 - 1.0 <= s.LEAD_CX <= s.CHAN_X1
    # the P1 plug and lead stay inside the slab, clear of both parts
    rib = s.power_path()
    assert rib.val().BoundingBox().xmax < s.IX1 and rib.val().BoundingBox().xmin > b.CX
    for part in parts.values():
        assert overlap(rib, part) < 0.01
        assert overlap(s.p4_plug(), part) < 0.01
