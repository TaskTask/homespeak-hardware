# Copyright (c) 2026 TaskTask LLC
# SPDX-License-Identifier: MIT
"""Slab: bezel (front, with a thin lip over the glass's border) + back cover, in the board frame (see board.py).

Layout (board frame, seen from the back, USB-C edge at x = PCB_W, on the right):
- The board sits centred left/right with an 11 mm bay inside each short side, room for sideways connector plugs
  (P1 is on the USB-C edge, below the receptacle: its plug sits in that bay); it keeps the bezel symmetric. The
  board's own USB-C stays empty: power comes in on P1 (since 2026-12-08).
- An 11 mm bay below the board carries the P1 power lead (flat, in front of the PCB plane) and the P4 sensor lead
  inward to one shared channel in the tongue. The tongue, and so the plinth, is narrower than the slab.
- Bezel: front plate + walls to z = 0, plus a 1.2 mm lap-joint lip to z = 2 (as on the marina stand).
- Back cover: back plate (z 5.0-7.0, 0.5 mm over the 4.5 mm switches) + walls; posts clamp the PCB around its holes;
  flexure tabs over BOOT/RST; four M3x10 screws from the back into bezel bosses; the tongue hangs below it.
"""
import math

import cadquery as cq

import board as b
import bezel_test_plate as tp
import hardware as hw

CLR, WALL = 0.3, 2.4
SIDE_BAY, BOTTOM_BAY = 11.0, 11.0
LIP_T, LIP_H, LIP_CLR = 1.2, 2.0, 0.2
FRONT_T = tp.FRONT_T
# Light seal (2026-12-05): a GLASS_LIP_T lip in front of the glass's border, so the backlight's edge can't glow round
# the glass; the glass sits GLASS_LIP_T behind the bezel face, against the lip, in a close-fit pocket (GLASS_CLR a
# side) behind it. GLASS_LIP_W: the least the lip may overlap the glass on any side (it was the overlap all round).
# Opening (2026-12-09, the measured black border, board.DISP_BORDER): the lit area plus OPEN_MARGIN a side, offset
# with it (board.LIT_DY toward the top), so the black border is hidden: the lip now overlaps the glass by 4.5 at the
# sides, 3.5 at the top and 8.0 at the bottom (was 1.2 all round, which left 3-7 mm of black border showing).
# OPEN_BEVEL: 45-degree chamfer on the opening's front edge, leaving a GLASS_LIP_T - OPEN_BEVEL land at the glass, so
# the deeper lip doesn't shade the picture's edge from an angle. Front-down it is a 45-degree overhang: no supports.
GLASS_LIP_T, GLASS_LIP_W, GLASS_CLR = 0.8, 1.2, 0.2
OPEN_MARGIN, OPEN_BEVEL = 0.5, 0.6
OPEN_W, OPEN_H = b.LIT_W + 2 * OPEN_MARGIN, b.LIT_H + 2 * OPEN_MARGIN          # 96.5 x 55.7 (lit 95.5 x 54.7)
OPEN_CX, OPEN_CY = b.CX + b.LIT_DX, b.CY + b.LIT_DY                            # 2.25 above the glass centre
POCKET_W, POCKET_H = b.DISP_W + 2 * GLASS_CLR, b.DISP_H + 2 * GLASS_CLR        # 105.9 x 67.6
Z_F = b.Z_GLASS - GLASS_LIP_T          # bezel front face
Z_SPLIT = 0.0                         # bezel / back cover split = PCB back face
BACK_T = 2.0
Z_BI = b.SW_H + 0.5                   # back plate inner face, 0.5 mm over the switches
Z_BO = Z_BI + BACK_T                  # back face
SLAB_T = Z_BO - Z_F
# Plan corners R12 (2026-12-08, was R2.5): with the screw bosses moved off the corners (BOSS_SHIFT) it could go to
# about R13.5 before the back cover's screw-head pockets drop below 1.2 mm of wall.
CORNER_R, BED_CH = 12.0, 0.6
# Edge styling (2026-12-08). FRONT_R / BACK_R: round-over of the bezel's front perimeter edge / the back cover's back perimeter edge
# (0 = the plain BED_CH chamfer). Both edges print on the bed, so the round's lowest part becomes a 45-degree chamfer
# tangent to it (see _soft_edge): no overhang steeper than 45 degrees. SEAM_CH: a chamfer on each side of the lap
# joint's outer edge, so the bezel / back seam reads as a deliberate V reveal. OPEN_R: corner radius of the glass
# opening through the lip, at the glass (the pocket behind it stays square: the module's corners are square). It was
# R3; with only OPEN_MARGIN round the lit area that would clip the lit corners by 0.4, so R0.9 (0.33 clear of the lit
# corner). The bevel opens it to about R1.5 at the bezel face.
FRONT_R, BACK_R, SEAM_CH = 3.0, 1.0, 0.5
OPEN_R = 0.9
INNER_R_MAX = 8.0

# inner cavity and outline
IX0, IX1 = -CLR - SIDE_BAY, b.PCB_W + CLR + SIDE_BAY
IY0, IY1 = -CLR - BOTTOM_BAY, b.PCB_H + CLR
OX0, OX1, OY0, OY1 = IX0 - WALL, IX1 + WALL, IY0 - WALL, IY1 + WALL
OW, OH = OX1 - OX0, OY1 - OY0
OCX, OCY = (OX0 + OX1) / 2, (OY0 + OY1) / 2

# Power (2026-12-08, the dry fit): the bare solder-on USB-C male at the board's USB-C stuck out 9.4 into the 11.3
# side bay and didn't fit once wired. The board is now powered through its P1 header (board.P1_*): a 1.25 mm 4-pin
# plug, its lead (or two ~26 AWG silicone wires) from P1 5V / GND along the bays to the shared channel and on down to
# the rear receptacle. The board's own USB-C stays empty. The side bays keep their 11 mm (the slab outline is
# unchanged); the USB-side one holds the P1 plug (P1 is on that edge, below the receptacle: board.P1_*, from a
# photo, 2026-12-08). The test fit of the cable in the printed slab confirmed it fits as is.
# Lead stand-in inside the slab: WIRE_W x WIRE_T, flat, in front of the PCB plane.
WIRE_W, WIRE_T = 3.5, 1.5
WIRE_Z0 = -3.2                              # z -3.2 .. -1.7: in front of the PCB front face (-1.6)
# Envelope of the power wires in the channel and the plinth (sized for the old 4-wire flat run; generous for two)
RIBBON_W, RIBBON_T = 9.0, 1.2
RIB_Z0 = -3.0
# shared channel down through the bezel's bottom wall and the tongue: ribbon below, sensor lead on top of it
CHAN_X0, CHAN_X1 = b.USB_X - 29.0, b.USB_X - 16.0     # near the USB-C end
CHAN_Z0, CHAN_Z1 = -3.4, 1.2
BEZEL_NOTCH_OPEN = True                     # the bezel's channel notch runs out through the lip (see bezel())
RIB_XC = (CHAN_X0 + CHAN_X1) / 2 + 1.0

# light-sensor lead: from the P4 plug down into the shared channel, above the ribbon
LEAD_XC = sum(b.P4_X) / 2
LEAD_W, LEAD_Z0, LEAD_Z1 = 4.0, -1.3, 0.9   # lead stand-in
LEAD_CX = CHAN_X0 + 1.0 + LEAD_W / 2        # where it lies in the channel (its inboard side)

# screws: bezel bosses with 2.6 mm pilots, M3x10 from the back, heads recessed in the back plate
BOSS_D, PILOT_D, CLEAR_D, HEAD_D = 7.0, 2.6, 3.4, 6.2
SCREW_L = 10.0
HEAD_SEAT = Z_BI                            # head pocket floor
# All four sit in the cavity's corners, 0.5 into both walls so they merge with them (until 2026-12-08 the lower pair
# were at CX -+ 22, inboard, and the upper pair 5.5 in from the side walls at y = PCB_H - 8). That leaves every edge
# a P1 plug could be on free from corner to corner, and a 4.5 mm lane between each boss and the board's side edge
# for a lead coming down a side bay.
# BOSS_SHIFT moves them off the slab's corners for a larger CORNER_R: the top pair inward along the top wall (above
# the board's top corners, which are 11.3 in from the side walls), the bottom pair up the side bays (below every P1
# position on a short edge). Neither move touches the lanes by the board's side edges or the bottom bay.
BOSS_SHIFT = 4.0
_BX, _BY = BOSS_D / 2 - 0.5, BOSS_D / 2 - 0.5


def _bosses():
    k = BOSS_SHIFT
    return [(IX0 + _BX + k, IY1 - _BY), (IX1 - _BX - k, IY1 - _BY), (IX0 + _BX, IY0 + _BY + k),
            (IX1 - _BX, IY0 + _BY + k)]


BOSSES = _bosses()
SKIN = 0.6                                  # material left in front of the pilot hole

# PCB clamp posts on the back cover
POST_D, PEG_REL_D = 6.0, 3.2

# BOOT/RST flexure tabs
TAB_W, TAB_L, TAB_SLOT, PIN_D = 5.5, 8.0, 0.8, 1.5

# tongue (part of the back cover)
TONGUE_X1 = CHAN_X1 + 3.0                   # 3 mm wall beside the channel; symmetric about the board centre
TONGUE_X0 = 2 * b.CX - TONGUE_X1
TONGUE_Z0, TONGUE_Z1 = -5.0, Z_BO
TONGUE_D = 10.0
TONGUE_GAP = 0.2
TONGUE_Y1 = OY0                              # top of the tongue = slab bottom face
TONGUE_Y0 = OY0 - TONGUE_D
INSERT_D, INSERT_L = hw.INSERT_HOLE_D, hw.INSERT_HOLE_L   # M3 x 5 mm OD heat-set inserts (hardware.py)
INSERT_X = (b.CX - 27.0, b.CX + 27.0)      # >= 2 mm of wall from the channel
INSERT_Z = (TONGUE_Z0 + TONGUE_Z1) / 2
TONGUE = (TONGUE_X1 - TONGUE_X0, TONGUE_D, TONGUE_Z1 - TONGUE_Z0)
TONGUE_CHAN_OPEN = True                     # channel open on the tongue's front face (see back())


def _box(x0, x1, y0, y1, z0, z1):
    return cq.Workplane("XY").box(x1 - x0, y1 - y0, z1 - z0, centered=False).translate((x0, y0, z0))


def _rrect(w, h, z0, z1, r, cx=OCX, cy=OCY):
    s = cq.Workplane("XY").workplane(offset=z0).center(cx, cy).rect(w, h).extrude(z1 - z0)
    return s.edges("|Z").fillet(r) if r > 0 else s


def _soft_edge(w, face, r):
    """Round over the outer edge loop of w's face (">Z" or "<Z", the face that prints on the bed) with radius r. Below
    the point where the round's slope passes 45 degrees, a chamfer tangent to it takes over, so the edge prints
    without support (and the chamfer doubles as the elephant's-foot break)."""
    bb = w.val().BoundingBox()
    fil = w.faces(face).edges().fillet(r)
    ch = w.faces(face).edges().chamfer(r * (2 - math.sqrt(2)))
    zt = r * (1 - 1 / math.sqrt(2))
    z0, z1 = (bb.zmin - 1, bb.zmin + zt) if face == "<Z" else (bb.zmax - zt, bb.zmax + 1)
    return fil.union(ch.intersect(_box(bb.xmin - 1, bb.xmax + 1, bb.ymin - 1, bb.ymax + 1, z0, z1)))


def _inner_r():
    # the cavity's corners follow the outline (an even wall) up to INNER_R_MAX; past that the wall thickens into the
    # corner, so a P1 plug and its lead at the top of a short edge keep their room
    return min(max(CORNER_R - WALL, 1.5), INNER_R_MAX)


def _cyl(x, y, d, z0, z1):
    return cq.Workplane("XY").workplane(offset=z0).center(x, y).circle(d / 2).extrude(z1 - z0)


def bezel():
    outer = _rrect(OW, OH, Z_F, Z_SPLIT, CORNER_R)
    outer = _soft_edge(outer, "<Z", FRONT_R) if FRONT_R else outer.faces("<Z").edges().chamfer(BED_CH)
    inner = _rrect(OW - 2 * WALL, OH - 2 * WALL, Z_F + FRONT_T, Z_SPLIT + 1, _inner_r())
    s = outer.cut(inner)
    # lap-joint lip: outer LIP_T of the wall continues to z = LIP_H
    lip = _rrect(OW, OH, Z_SPLIT, Z_SPLIT + LIP_H, CORNER_R)
    if SEAM_CH:
        lip = lip.faces(">Z").edges().chamfer(SEAM_CH)
    lip = lip.cut(
        _rrect(OW - 2 * LIP_T, OH - 2 * LIP_T, Z_SPLIT - 1, Z_SPLIT + LIP_H + 1, CORNER_R - LIP_T))
    s = s.union(lip)
    # opening through the lip, then the close-fit pocket for the display module behind it
    win = (cq.Workplane("XY").workplane(offset=Z_F - 1).center(OPEN_CX, OPEN_CY)
           .rect(OPEN_W, OPEN_H).extrude(FRONT_T + 2).edges("|Z").fillet(OPEN_R))
    s = s.cut(win)
    s = s.cut(cq.Workplane("XY").workplane(offset=b.Z_GLASS).center(b.CX, b.CY)
              .rect(POCKET_W, POCKET_H).extrude(FRONT_T).edges("|Z").fillet(tp.WIN_R))
    s = s.faces("<Z").edges(cq.selectors.BoxSelector(
        (OPEN_CX - OPEN_W / 2 - 0.1, OPEN_CY - OPEN_H / 2 - 0.1, Z_F - 0.1),
        (OPEN_CX + OPEN_W / 2 + 0.1, OPEN_CY + OPEN_H / 2 + 0.1, Z_F + 0.1))).chamfer(OPEN_BEVEL)
    # pegs + standoffs (as the test plate)
    for x, y in b.hole_centers():
        s = s.union(_cyl(x, y, tp.STANDOFF_D, Z_F + FRONT_T - 0.01, b.Z_PCB_FRONT))
        s = s.union(_cyl(x, y, tp.PEG_D, b.Z_PCB_FRONT - 0.01, tp.PEG_PROUD))
    # screw bosses with pilots
    for x, y in BOSSES:
        s = s.union(_cyl(x, y, BOSS_D, Z_F + FRONT_T - 0.01, Z_SPLIT))
        s = s.cut(_cyl(x, y, PILOT_D, Z_F + SKIN, Z_SPLIT + 1))
    # notch in the bottom wall for the shared cable channel; it sits inside the plinth slot. It runs on up through the
    # lap-joint lip (BEZEL_NOTCH_OPEN), so the cables lay in from the back with the board in the bezel: until
    # 2026-12-08 the notch stopped at CHAN_Z1 and left a 1.2 x 0.8 strip of lip across it, closing it into a small
    # box the wires had to be threaded through (the dry fit). The back cover's wall fills the gap from behind
    # once it goes on, so the slab stays closed there.
    s = s.cut(_box(CHAN_X0, CHAN_X1, OY0 - 1, IY0 + 0.5, CHAN_Z0,
                   Z_SPLIT + LIP_H + 1.0 if BEZEL_NOTCH_OPEN else CHAN_Z1))
    return s


def back():
    # walls: inner part (inside the lip, with clearance) from z 0..LIP_H, full wall from LIP_H..Z_BO
    full = _rrect(OW, OH, Z_SPLIT + LIP_H, Z_BO, CORNER_R)
    full = _soft_edge(full, ">Z", BACK_R) if BACK_R else full.faces(">Z").edges().chamfer(BED_CH)
    if SEAM_CH:
        full = full.faces("<Z").edges().chamfer(SEAM_CH)
    inset = LIP_T + LIP_CLR
    low = _rrect(OW - 2 * inset, OH - 2 * inset, Z_SPLIT, Z_SPLIT + LIP_H + 0.01, max(CORNER_R - inset, 0.3))
    s = full.union(low)
    s = s.cut(_rrect(OW - 2 * WALL, OH - 2 * WALL, Z_SPLIT - 1, Z_BI, _inner_r()))
    # PCB clamp posts around the holes, relieved for the peg tips
    for x, y in b.hole_centers():
        s = s.union(_cyl(x, y, POST_D, Z_SPLIT + 0.0, Z_BI + 0.01))
        s = s.cut(_cyl(x, y, PEG_REL_D, Z_SPLIT - 0.1, tp.PEG_PROUD + 0.5))
    # screw posts down to the bezel bosses, clearance holes, recessed heads
    for x, y in BOSSES:
        s = s.union(_cyl(x, y, BOSS_D, Z_SPLIT, Z_BI + 0.01))
        s = s.cut(_cyl(x, y, CLEAR_D, Z_SPLIT - 0.1, Z_BO + 0.1))
        s = s.cut(_cyl(x, y, HEAD_D, HEAD_SEAT, Z_BO + 0.1))
    # BOOT/RST flexure tabs: U slot, hinge on the +y side, pinhole in the middle
    for y0, y1 in (b.BOOT_Y, b.RST_Y):
        cx, cy = sum(b.SW_X) / 2, (y0 + y1) / 2
        u = _box(cx - TAB_W / 2 - TAB_SLOT, cx + TAB_W / 2 + TAB_SLOT, cy - TAB_L / 2 - TAB_SLOT, cy + TAB_L / 2,
                 Z_BI - 0.1, Z_BO + 0.1).cut(
            _box(cx - TAB_W / 2, cx + TAB_W / 2, cy - TAB_L / 2, cy + TAB_L / 2 + 1, Z_BI - 1, Z_BO + 1))
        s = s.cut(u).cut(_cyl(cx, cy, PIN_D, Z_BI - 0.1, Z_BO + 0.1))
    # tongue under the slab, with the ribbon channel and two insert holes
    # 0.2 mm below the bezel's bottom wall; it joins the back cover only above the lap joint
    t = _box(TONGUE_X0, TONGUE_X1, TONGUE_Y0, TONGUE_Y1 - TONGUE_GAP, TONGUE_Z0, TONGUE_Z1)
    t = t.edges("|Y").fillet(1.0)
    t = t.union(_box(TONGUE_X0, TONGUE_X1, TONGUE_Y1 - TONGUE_GAP - 0.01, TONGUE_Y1 + 0.5, Z_SPLIT + LIP_H + 0.01,
                     TONGUE_Z1))
    s = s.union(t)
    s = s.cut(_box(CHAN_X0, CHAN_X1, TONGUE_Y0 - 1, IY0 + 0.5, CHAN_Z0, CHAN_Z1))
    if TONGUE_CHAN_OPEN:
        # open the channel through the tongue's front face, so the cables drop in sideways as the back cover goes
        # on (no plug has to thread through a closed tunnel); the plinth slot's front wall closes it again
        s = s.cut(_box(CHAN_X0, CHAN_X1, TONGUE_Y0 - 1, TONGUE_Y1, TONGUE_Z0 - 1, CHAN_Z0 + 0.01))
    for x in INSERT_X:
        s = s.cut(cq.Workplane(obj=cq.Solid.makeCylinder(INSERT_D / 2, INSERT_L + 0.01,
                                                         cq.Vector(x, TONGUE_Y0 - 0.01, INSERT_Z),
                                                         cq.Vector(0, 1, 0))))
        # screw-tip relief past the insert
        s = s.cut(cq.Workplane(obj=cq.Solid.makeCylinder(hw.TIP_RELIEF_D / 2, INSERT_L + hw.TIP_RELIEF_L,
                                                         cq.Vector(x, TONGUE_Y0 - 0.01, INSERT_Z),
                                                         cq.Vector(0, 1, 0))))
    return s


def p1_plug(edge=None, pos=None):
    """P1 plug envelope: on the PCB back face, 1 mm onto the board, its end P1_PLUG_L past the edge."""
    edge, pos = edge or b.P1_EDGE, b.P1_POS if pos is None else pos
    w, l, h = b.P1_W, b.P1_PLUG_L, b.P1_H
    if edge == "bottom":
        return _box(pos - w / 2, pos + w / 2, -l, 1.0, 0.05, h)
    if edge == "usb":
        return _box(b.PCB_W - 1.0, b.PCB_W + l, pos - w / 2, pos + w / 2, 0.05, h)
    assert edge == "boot", edge
    return _box(-l, 1.0, pos - w / 2, pos + w / 2, 0.05, h)


def power_path(edge=None, pos=None):
    """Stand-in for the P1 plug + its lead inside the slab, for clearance checks: from the plug's end the wires turn
    forward past the PCB plane, run flat along the bays (down a side bay between the board and the corner boss, then
    along the bottom bay) and drop into the shared channel."""
    edge, pos = edge or b.P1_EDGE, b.P1_POS if pos is None else pos
    w, l, h = b.P1_W, b.P1_PLUG_L, b.P1_H
    ww, z0, z1 = WIRE_W, WIRE_Z0, WIRE_Z0 + WIRE_T
    by0 = IY0 + 0.5                                       # along the bottom bay
    plug = p1_plug(edge, pos)
    if edge == "bottom":
        turn = _box(pos - w / 2, pos + w / 2, by0, -l + 0.01, z0, h)
        x0, x1 = min(pos - w / 2, RIB_XC - ww / 2), max(pos + w / 2, RIB_XC + ww / 2)
        run = _box(x0, x1, by0, by0 + ww, z0, z1)
    else:
        if edge == "usb":
            tx0, tx1 = b.PCB_W + l - 0.01, IX1 - 0.3          # wires leave the plug's end ...
            sx0 = b.PCB_W + CLR + 0.2                          # ... and come back under it to the lane by the board
        else:
            tx0, tx1 = IX0 + 0.3, -l + 0.01
            sx0 = -CLR - 0.2 - ww
        turn = _box(tx0, tx1, pos - w / 2, pos + w / 2, z0, h).union(
            _box(min(sx0, tx0), max(sx0 + ww, tx1), pos - w / 2, pos + w / 2, z0, z1))
        side = _box(sx0, sx0 + ww, by0, pos + w / 2, z0, z1)
        x0, x1 = min(sx0, RIB_XC - ww / 2), max(sx0 + ww, RIB_XC + ww / 2)
        run = _box(x0, x1, by0, by0 + ww, z0, z1).union(side)
    drop = _box(RIB_XC - ww / 2, RIB_XC + ww / 2, TONGUE_Y0 - 0.5, by0 + 0.01, z0, z1)
    return plug.union(turn).union(run).union(drop)


def p1_positions(edge):
    """The positions P1 could physically take along an edge (connector centre), as (lo, hi) ranges: clear of the
    corners' mounting holes, and on the USB-C edge clear of the receptacle itself."""
    k = b.P1_EDGE_KEEP
    if edge == "bottom":
        return [(k, b.PCB_W - k)]
    hw_ = b.P1_W / 2
    if edge == "usb":
        return [(k, b.USB_Y - b.USB_W / 2 - hw_), (b.USB_Y + b.USB_W / 2 + hw_, b.PCB_H - k)]
    return [(k, b.PCB_H - k)]


def p4_plug():
    """P4 plug envelope (on the PCB back face, sticking down past the bottom edge) plus the lead below it."""
    plug = _box(b.P4_X[0], b.P4_X[1], -b.P4_PLUG_L, 1.0, 0.05, b.P4_H)
    # lead leaves the plug's end, drops to just above the ribbon and slides into the channel
    x0 = min(b.P4_X[0] + 1.0, LEAD_CX - LEAD_W / 2)
    x1 = max(b.P4_X[1] - 1.0, LEAD_CX + LEAD_W / 2)
    bend = _box(x0, x1, IY0 + 0.5, -b.P4_PLUG_L + 0.01, LEAD_Z0, 2.5)
    drop = _box(LEAD_CX - LEAD_W / 2, LEAD_CX + LEAD_W / 2, TONGUE_Y0 - 0.5, IY0 + 0.51, LEAD_Z0, LEAD_Z1)
    return plug.union(bend).union(drop)


def build():
    return {"bezel": bezel(), "back": back()}
