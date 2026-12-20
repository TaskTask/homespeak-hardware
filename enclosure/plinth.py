# Copyright (c) 2026 TaskTask LLC
# SPDX-License-Identifier: MIT
"""Plinth (two pieces) and the board -> desk transform. Desk frame: X right (seen from the front), Y toward the back,
Z up, desk at Z = 0, plinth centred on X = 0.

The slab leans back TILT degrees. Its tongue drops into an angled slot and is held by two M3x12 button-head screws
driven up from below (counterbored) into heat-set inserts in the tongue. The plinth is narrower than the slab (about 70 %), so
the slab's ends overhang it.

Two pieces, so every cable and part is enclosed:
- body: the visible part (top, four walls, the tongue slot) and every mount and channel. Its underside is a rebate
  inside a RIM-wide rim; all cavities open into the rebate, so the body prints top-down with no supports and every
  part drops in from below.
- base: a flat floor that fills the rebate, flush with the rim, held by M3 button-head screws (heads in counterbores
  with stacked bridges) into heat-set inserts in the body. The seam is on the underside only. Feet sit in the base.

Inside, the power wires (from the rear USB-C to the board's P1 header) and the light-sensor lead come down one passage
from the slot floor. The power wires run
back in a tunnel to the back face: by default to a bare panel USB-C receptacle whose plate sits flush in a recess in
the back face, held by two M2 screws from outside (REAR_EXIT "port"), or straight out through a slot with a strain-relief wave (REAR_EXIT "cable",
for a continuous flat cable). The lead turns
forward to the sensor pocket, where the VEML7700 board slides into guides behind the window and the base holds it.
"""
import math

import cadquery as cq

import board as b
import hardware as hw
import slab as s

T = math.radians(b.TILT)
P_W = 108.0                           # plinth width (the slab is 150.65)
P_D0, P_D1 = -35.0, 58.0             # plinth depth (Y); deep at the back so a tap can't tip it
P_H = 30.0
P_R, BED_CH = 4.0, 0.6
# The slab is placed by its back-bottom edge, so the tongue (and so the slot, the passage and everything inside the
# plinth) stays put when the bezel's depth changes: on 2026-12-05 the bezel grew 2.3 mm forward (5.5 mm display module,
# 0.8 mm lip). The back edge sits where it was with the original 12.6 mm slab, whose front-bottom edge was 3 mm below
# the plinth top at Y = -16; the front-bottom edge is now about 2.2 mm below the top at Y = -18.2.
_T0 = 12.6
SLAB_BACK = (0.0, -16.0 + _T0 * math.cos(T), P_H - 3.0 - _T0 * math.sin(T))
SLOT_CLR = 0.2
# Which side of the plinth the cable passage is on, seen from the front: +1 right, -1 left. It follows the slab's
# channel (at the board's USB-C end; board x runs to desk -X). Everything keyed to the passage (rear socket, tunnel,
# slack bay, ballast pockets, base screws) is laid out for SIDE = +1 and mirrored with _mx() / SIDE. The sensor
# window is keyed to the sensor board, not the passage, so it does not mirror.
SIDE = 1 if (s.CHAN_X0 + s.CHAN_X1) / 2 < b.CX else -1


def _mx(x0, x1):
    """An X range laid out for SIDE = +1, mirrored to the passage's side."""
    return (x0, x1) if SIDE > 0 else (-x1, -x0)


# M3x12 button-head screws from below into the tongue inserts (reached with the base off). BITE: how far the screw
# runs past the tongue's bottom face, so it threads through the whole insert and 1 mm on into the tip relief.
SCREW_L = 12.0
BITE = hw.INSERT_LEN + 1.0
CBORE_D, SCREW_CLR_D = 6.5, hw.M3_CLR_D   # counterbore along the screw axis, flat floor square to it

# base: fills the rebate inside the rim, its underside flush with the rim
# 4 mm so a button head in its 2 mm counterbore still has 2 mm of plastic under it
BASE_T, RIM, BASE_CLR = hw.BH_CBORE_H + hw.MIN_UNDER_HEAD, 3.0, 0.2
REBATE_R = P_R - RIM
# base screws: M3x10 button head (ISO 7380) up through the base into M3 x 5 mm OD heat-set inserts in the body. The
# head sits in a flat counterbore (stacked bridges above it, so it prints without supports); the screw passes 2 mm of
# base, the whole 6 mm insert, and 2 mm into the tip relief beyond it (1 mm short of the relief's end).
BS_L = hw.screw_len(BASE_T - hw.BH_CBORE_H, hw.PLINTH_INSERT_LEN)   # M3 x 10 for 5 x 6 inserts, M3 x 8 for 4.2 x 4
BS_CLR_D = hw.M3_CLR_D
BS_CBORE_D, BS_CBORE_H = hw.BH_CBORE_D, hw.BH_CBORE_H
BS_INSERT_D, BS_INSERT_L = hw.PLINTH_INSERT_HOLE_D, hw.PLINTH_INSERT_HOLE_L   # NS_PLINTH_INSERT
BASE_SCREWS = [(SIDE * x, y) for x, y in
               [(-48.2, -27.0), (-48.2, 48.0), (48.3, 2.0), (48.3, 30.0), (0.0, -14.0), (8.0, 48.0)]]
# the side screws sit too near the rebate's edge for a counterbore: the base grows a round lug round each (and the rim
# a matching notch), so every counterbore keeps BS_LUG_WALL of base round it
BS_LUG_WALL = 1.0
INSERT_WALL = hw.INSERT_WALL          # min solid around each insert hole

# cable passage, slot floor -> rebate: the channel's width, the tongue's full thickness (passes a USB-C plug head)
PASS_CLR = 0.3
# ribbon tunnel (ribbon 9 x 1.2 plus 0.8 a side) from the passage foot to the back
TUN_W = s.RIBBON_W + 1.6
TUN_H = 3.0
LEAD_GROOVE_H = 3.0
LEAD_BAND_Y = (-28.0, -23.0)          # lead: in front of the tongue screws, across into the sensor pocket (behind
                                      # the board's back guide)
TUN_Y0 = LEAD_BAND_Y[0]               # the ribbon tunnel starts here so the lead band can join it
Z_CAV = BASE_T - 0.01                 # cavities start at the base's top face, so none breaks through the rim

# rear exit
REAR_EXIT = "port"                    # "port": panel-mount USB-C socket (default); "cable": continuous flat cable
EXIT_CLR = 0.5                        # cable slot: ribbon + this a side; height ribbon + 0.4
SR_LEN, SR_H, SR_BITE, SR_PITCH, SR_TOOTH = 24.0, 6.0, 1.5, 7.0, 3.0   # strain relief wave (cable mode)
# rear USB-C socket (port mode): a bare solder-on panel receptacle (2026-12-06). A flat mounting plate 20.1 x 6.7
# x 1.5 (listing) with two 2 mm through-holes, the receptacle in an oval rim on its face, and a small solder PCB behind
# it. The plate sits flush in a recess in the back face, the module pushes in through the wall from outside, and two M2
# screws go through the plate's holes into self-tapping pilot holes in the wall, so they stay reachable from outside.
# From the photo (caliper checks): hole centres ~15.3 apart, module behind the plate ~10.5 x 4.5, ~13 long.
# Wires: hand-made, about 4 x 26 AWG silicone laid flat; the tunnel and slack bay are sized for a 3 mm bundle.
PORT_X = SIDE * 37.0                  # socket centre: 2 mm inboard of the passage
PORT_PLATE = (20.1, 6.7, 1.5)         # W (X), H (Z), T (Y)
PORT_HOLE_DX = 15.3                   # plate hole centres (photo estimate)
PORT_MODULE = (10.5, 4.5, 13.0)       # receptacle + solder PCB behind the plate: W (X), H (Z), L (Y) (photo estimates)
PORT_BEND = 6.0                       # wire bend room behind the module's solder pads
PORT_ZC = 7.8                         # socket centre height: the plate on the flat back face, the module above the base
PORT_CABLE_D = 3.0                    # wire bundle
PORT_CLR = 0.2                        # plate in its recess, module in its pocket (each side)
PORT_SCREW = (2.0, 8.0)               # M2 x 8 (pan or button head), self-tapped into the wall
PORT_PILOT_D = 1.6                    # self-tapping pilot for M2 in PETG/PLA
PORT_WALL = PORT_PLATE[2] + PORT_CLR  # recess depth (the plate sits flush with the back face)
PORT_TUN_X0 = SIDE * 30.0             # port-mode tunnel / slack bay inboard edge (2 mm off the weight pocket)
SLACK_Y0 = -6.0                       # slack bay for the round cable's spare length, in front of the overmold
SLACK_H = 10.0

# light sensor: a small generic VEML7700 module (not the Adafruit STEMMA QT board), outline 16.5 x 16.6
# (2026-12-04). Its lead is a 4-pin pigtail: the plug goes into P4 on the board (likely JST-SH 1.0 mm) and the wires
# are soldered to the module's VIN / GND / SCL / SDA pads. The other numbers are scaled from a photo and taken as final (2026-12-04). All parts on the top side, which faces the window. The board slides up into side guides,
# header edge down, and its bottom edge rests on the base. The two top-corner holes are not used: pins or screws
# through them run along Y, which fights the slide-in, and a screwdriver can't reach into the 12 mm-deep pocket.
SENS_BOARD = (16.5, 16.6, 1.6)        # W (X), H (Z), T (Y; standard 1.6 PCB)
SENS_X = 0.0                          # board centre (X); the voice plinth moves it to the front-left corner
SENS_ELEM_DX = 9.75 - SENS_BOARD[0] / 2   # sensing element 9.75 from the left edge (seen from the front): +1.5
SENS_ELEM_DZ = 8.3                    # ... and 8.3 up from the bottom edge
SENS_ELEM_TOL = 1.0                   # the window still sees the element if it is off by this much
SENS_PART_H = 2.4                     # tallest top-side part: the sensor chip, 2.4 above the PCB (test fit)
SENS_HEADER_Z = 2.2                   # solder pad row (VIN GND SCL SDA, 2.54 pitch) above the bottom edge
SENS_HOLES = (2.5, 2.5)               # top-corner holes: diameter, centre inset from top and side (not used)
SENS_CLR = 0.3                        # board -> guide, each side (X) and front/back (Y); 0.5 over its top edge
# front wall -> board front face (3.0): the chip still clears the wall by 0.3 with the board pushed forward in its
# guides (2026-12-08; 2.8 left only 0.1 then)
SENS_GAP = SENS_PART_H + SENS_CLR + 0.3
# The guides hold the board by its edges. Behind it (bare back face) they overlap 1.5; in front (parts side) only
# SENS_LIP, because the two capacitors at the left edge sit 1.3 in from it and the resistor network on the right 2.7 in.
SENS_LEDGE = 1.5                      # guide overlap on the back face, each side
SENS_LIP = 0.8                        # guide overlap on the parts side, each side
SENS_PARTS_IN = (1.3, 2.7)            # nearest top-side parts, in from the left / right edge (seen from the front)
SENS_POCKET_D = 12.0                  # pocket depth (Y) from the front wall: board + wire bend room
SENS_WIN_D = 2 * (SENS_ELEM_TOL + 1.0)   # 4.0: element +-1 mm, plus a 1 mm margin ("open" window)
FRONT_WALL = 1.6
# What covers the sensor in the front face (2026-12-07):
# - "slots" (default; any filament colour): a grille of SENS_SLOT_N vertical slots through the front wall, louvred
#   SENS_SLOT_ANGLE in plan so a straight-on look can't see through to the board; no supports (in print the slot ends
#   are 0.7 mm bridges).
# - "skin": the face stays closed: a SENS_SKIN_T skin, thinned from inside over a SENS_SKIN_D recess in front of the
#   chip. Needs light / white / natural PETG; dark filament blocks most of the light.
# - "open": the original 4 mm hole, if the reading through the others is too weak.
SENS_COVER = "slots"
SENS_SKIN_T, SENS_SKIN_D = 0.5, 6.0
SENS_SLOT_N, SENS_SLOT_W, SENS_SLOT_RIB, SENS_SLOT_H = 4, 0.7, 0.9, 5.0   # in the face: slot width, rib width, height
SENS_SLOT_ANGLE = 28.0                # louvre angle in plan: shifts each slot 1.6 * tan(28) = 0.85 > 0.7 across the wall
SENS_Y0 = P_D0 + FRONT_WALL           # front wall inner face
SENS_WIN_X = SENS_X + SENS_ELEM_DX
SENS_WIN_Z = BASE_T + SENS_ELEM_DZ
SENS_Z1 = BASE_T + SENS_BOARD[1] + 0.5

# ballast (closed by the base): main pocket, plus a front-left pocket under the slot that moves the centre of mass
# forward (away from the rear-foot pivot)
W_POCKET = (*_mx(-50.4, 28.0), -2.0, 44.0, 24.0)   # X0, X1, Y0, Y1, Z1 (6 mm roof; 3.6 mm side wall)
W_FRONT = (*_mx(-44.0, -32.0), -30.0, -6.0, 12.0)  # clear of the base insert, the tongue-screw counterbore, the slot
BALLAST = True                        # cut the ballast pockets (the voice variant turns them off: the plinth is stable
                                      # without ballast, 2026-12-10, and the room goes to the speaker and voice board)
FEET = [(-38.0, -24.0), (38.0, -24.0), (-38.0, 47.0), (38.0, 47.0)]
# Joint additions (parts family, 2026-12-17; joint.py). Both are off for the printed small plinth, whose body and base
# STLs stay byte-identical to the prints; the medium and full plinths turn them on, and the small plinth's optional
# new base (nightstand_plinth_base_access.stl) is built with ACCESS_HOLES on.
LEAD_IN = 0.0                         # 45-degree chamfer on the slot mouth's front edge and ends (0.6 on new plinths)
ACCESS_HOLES = False                  # a hole through the base on each tongue-screw axis: the screws and a 2 mm hex
ACCESS_D = 7.0                        # key pass with the base on (button head 5.7: 0.65 a side)
FOOT_D, FOOT_H = 10.0, 1.0


def _m(R, t):
    return cq.Matrix([[R[0][0], R[0][1], R[0][2], t[0]],
                      [R[1][0], R[1][1], R[1][2], t[1]],
                      [R[2][0], R[2][1], R[2][2], t[2]],
                      [0.0, 0.0, 0.0, 1.0]])


# board x -> -X (the board frame is seen from the back), board y -> up the tilted slab, board z -> back-down
_R = [[-1.0, 0.0, 0.0],
      [0.0, math.sin(T), math.cos(T)],
      [0.0, math.cos(T), -math.sin(T)]]


def _apply(R, p):
    return [sum(R[i][j] * p[j] for j in range(3)) for i in range(3)]


_P = (b.CX, s.OY0, s.Z_BO)                                 # slab back-bottom edge, centre (board frame)


def _place():
    """Board -> desk offset for the current SLAB_BACK."""
    return [SLAB_BACK[i] - _apply(_R, _P)[i] for i in range(3)]


_t = _place()


def set_height(h):
    """Change the plinth's height. The slab rides on the top, so it (and the slot, the passage top and the tongue
    screws) moves up with it; everything keyed to the base (sensor pocket, rear socket, tunnel) stays put. Used by the
    voice variant (plinth_voice.py); the default plinth is P_H = 30."""
    global P_H, SLAB_BACK, _t
    P_H = h
    SLAB_BACK = (0.0, -16.0 + _T0 * math.cos(T), P_H - 3.0 - _T0 * math.sin(T))
    _t = _place()


def to_desk_pt(p):
    q = _apply(_R, p)
    return cq.Vector(q[0] + _t[0], q[1] + _t[1], q[2] + _t[2])


def to_desk(wp):
    # same as _R: 180 deg about Z, then (270 - TILT) deg about X, then the offset
    sh = (wp.val().rotate(cq.Vector(0, 0, 0), cq.Vector(0, 0, 1), 180)
          .rotate(cq.Vector(0, 0, 0), cq.Vector(1, 0, 0), 270.0 - b.TILT)
          .translate(cq.Vector(*_t)))
    return cq.Workplane(obj=sh)


def desk_dir(v):
    return cq.Vector(*_apply(_R, v))


def _box(x0, x1, y0, y1, z0, z1):
    return cq.Workplane("XY").box(x1 - x0, y1 - y0, z1 - z0, centered=False).translate((x0, y0, z0))


def _board_box(x0, x1, y0, y1, z0, z1):
    return to_desk(s._box(x0, x1, y0, y1, z0, z1))


def _screw_axes():
    """(start on the tongue's bottom face, unit direction down into the plinth) per insert, desk frame."""
    down = desk_dir((0, -1, 0))
    return [(to_desk_pt((x, s.TONGUE_Y0, s.INSERT_Z)), down) for x in s.INSERT_X]


def _cyl_axis(r, length, start, d):
    return cq.Workplane(obj=cq.Solid.makeCylinder(r, length, start, d))


def _zcyl(x, y, d, z0, z1):
    return cq.Workplane("XY").workplane(offset=z0).center(x, y).circle(d / 2).extrude(z1 - z0)


def rebate():
    """Inner footprint of the base (the body's rebate), as (x0, x1, y0, y1)."""
    return (-P_W / 2 + RIM, P_W / 2 - RIM, P_D0 + RIM, P_D1 - RIM)


def lug_r():
    """Radius of the base's lug round a screw (the rim's notch is BASE_CLR bigger)."""
    return BS_CBORE_D / 2 + BS_LUG_WALL


def lug_screws():
    """Base screws whose counterbore would come within BS_LUG_WALL of the rebate's edge."""
    x0, x1, y0, y1 = rebate()
    return [(x, y) for x, y in BASE_SCREWS
            if min(x - x0, x1 - x, y - y0, y1 - y) - BASE_CLR < lug_r()]


def _rebate_box(clr, z0, z1):
    x0, x1, y0, y1 = rebate()
    r = _box(x0 + clr, x1 - clr, y0 + clr, y1 - clr, z0, z1).edges("|Z").fillet(max(REBATE_R - clr, 0.3))
    for x, y in lug_screws():
        r = r.union(_zcyl(x, y, 2 * (lug_r() + BASE_CLR - clr), z0, z1))
    return r


def groove_x():
    return to_desk_pt(((s.CHAN_X0 + s.CHAN_X1) / 2, 0, 0)).x


def lead_foot():
    """Where the lead leaves the cable passage onto the base (desk frame, Z = BASE_T)."""
    a = to_desk_pt((s.LEAD_CX, s.TONGUE_Y0, (s.LEAD_Z0 + s.LEAD_Z1) / 2))
    d = desk_dir((0, -1, 0))
    return a + d * ((BASE_T - a.z) / d.z)


def feet():
    return list(FEET)


def sensor_board_box():
    """The VEML7700 board in its guides (desk frame)."""
    w, h, t = SENS_BOARD
    y = SENS_Y0 + SENS_GAP
    return _box(SENS_X - w / 2, SENS_X + w / 2, y, y + t, BASE_T, BASE_T + h)


def sensor_notch_x():
    """X range of the rim notch under the sensor's parts room (the base's tab is BASE_CLR narrower each side)."""
    w = SENS_BOARD[0]
    return (SENS_X - w / 2 + SENS_LIP, SENS_X + w / 2 - SENS_LIP)


def sensor_slot_xs():
    """Slot centres in the face (X), centred on the sensing element."""
    pitch = SENS_SLOT_W + SENS_SLOT_RIB
    return [SENS_WIN_X + (i - (SENS_SLOT_N - 1) / 2) * pitch for i in range(SENS_SLOT_N)]


def sensor_cover_cut():
    """What is cut from the front wall over the sensor, for SENS_COVER."""
    if SENS_COVER == "open":
        return _cyl_axis(SENS_WIN_D / 2, FRONT_WALL + 2, cq.Vector(SENS_WIN_X, P_D0 - 1, SENS_WIN_Z), cq.Vector(0, 1, 0))
    if SENS_COVER == "skin":
        return _cyl_axis(SENS_SKIN_D / 2, FRONT_WALL - SENS_SKIN_T + 1.0, cq.Vector(SENS_WIN_X, SENS_Y0 + 1.0, SENS_WIN_Z),
                         cq.Vector(0, -1, 0))
    assert SENS_COVER == "slots", SENS_COVER
    a = math.radians(SENS_SLOT_ANGLE)
    w_perp = SENS_SLOT_W * math.cos(a)            # the slot's true width; SENS_SLOT_W is its width in the face
    cut = None
    ym = P_D0 + FRONT_WALL / 2
    for x in sensor_slot_xs():
        sl = (cq.Workplane("XY").box(w_perp, (FRONT_WALL + 2.0) / math.cos(a), SENS_SLOT_H)
              .rotate((0, 0, 0), (0, 0, 1), -SENS_SLOT_ANGLE).translate((x, ym, SENS_WIN_Z)))
        cut = sl if cut is None else cut.union(sl)
    return cut


def port_box():
    """Panel receptacle envelope: plate in its recess, module behind it, a stub of the wire bundle (port mode)."""
    pw, ph, pt = PORT_PLATE
    mw, mh, ml = PORT_MODULE
    zc = PORT_ZC
    y1 = P_D1 - PORT_CLR                  # plate face, flush with the back face less the recess clearance
    plate = _box(PORT_X - pw / 2, PORT_X + pw / 2, y1 - pt, y1, zc - ph / 2, zc + ph / 2)
    mod = _box(PORT_X - mw / 2, PORT_X + mw / 2, y1 - pt - ml, y1 - pt + 0.01, zc - mh / 2, zc + mh / 2)
    r = PORT_CABLE_D / 2
    wires = _box(PORT_X - r, PORT_X + r, port_y0(), y1 - pt - ml + 0.01, zc - r, zc + r)
    return plate.union(mod).union(wires)


def port_screw_xs():
    return (PORT_X - PORT_HOLE_DX / 2, PORT_X + PORT_HOLE_DX / 2)


def port_tun_x():
    """X range of the port-mode tunnel and slack bay: from PORT_TUN_X0 out to the passage's far side."""
    return tuple(sorted((PORT_TUN_X0, groove_x() + SIDE * TUN_W / 2)))


def port_y0():
    """Front end of the receptacle pocket: behind the module and its wire-bend room."""
    return P_D1 - PORT_WALL - PORT_MODULE[2] - PORT_BEND


def sr_zone():
    """Strain-relief wave zone (cable mode): (y0, y1, centre)."""
    y1 = P_D1 - RIM - 3.0
    return y1 - SR_LEN, y1, y1 - SR_LEN / 2


def body():
    p = (cq.Workplane("XY").box(P_W, P_D1 - P_D0, P_H, centered=False).translate((-P_W / 2, P_D0, 0))
         .edges("|Z").fillet(P_R).faces(">Z").edges().fillet(P_R - 0.5).faces("<Z").edges().chamfer(BED_CH))
    # rebate for the base
    p = p.cut(_rebate_box(0.0, -1, BASE_T))
    # slot for the tongue, run on up through the top so the slab's bottom edge sinks into the plinth
    c = SLOT_CLR
    p = p.cut(_board_box(s.TONGUE_X0 - c, s.TONGUE_X1 + c, s.TONGUE_Y0 - c, s.OY0 + 1.0,
                         s.TONGUE_Z0 - c, s.TONGUE_Z1 + c))
    p = p.cut(_board_box(s.OX0 - c, s.OX1 + c, s.OY0 - c, s.OY0 + 40.0, s.Z_F - c, s.Z_BO + c))
    # cable passage: the tongue's channel width, the slot's full thickness, straight down (along the slab) to the
    # rebate; the tongue covers its top
    p = p.cut(_board_box(s.CHAN_X0 - PASS_CLR, s.CHAN_X1 + PASS_CLR, s.TONGUE_Y0 - 60.0, s.TONGUE_Y0 + 0.5,
                         s.TONGUE_Z0 - c, s.TONGUE_Z1 + c))
    gx = groove_x()
    if LEAD_IN > 0:
        p = p.cut(lead_in_cut())
    # tongue screws: clearance hole below the slot floor, counterbore down into the rebate
    for start, d in _screw_axes():
        p = p.cut(_cyl_axis(SCREW_CLR_D / 2, 60, start, d))
        p = p.cut(_cyl_axis(CBORE_D / 2, 60, start + d * (SCREW_L - BITE), d))
    # light sensor: pocket (narrower than the board) + side guides, window through the front wall
    w, h, t = SENS_BOARD
    gy = SENS_Y0 + SENS_GAP
    sx = SENS_X
    p = p.cut(_box(sx - w / 2 + SENS_LIP, sx + w / 2 - SENS_LIP, SENS_Y0, gy, Z_CAV, SENS_Z1))  # in front: parts room
    p = p.cut(_box(sx - w / 2 + SENS_LEDGE, sx + w / 2 - SENS_LEDGE, gy, SENS_Y0 + SENS_POCKET_D, Z_CAV, SENS_Z1))
    c = SENS_CLR
    p = p.cut(_box(sx - w / 2 - c, sx + w / 2 + c, gy - c, gy + t + c, Z_CAV, SENS_Z1))
    # The parts room runs in front of the rebate's edge (the front wall is 1.6, the rim 3.0), so the rim would stand
    # in the way of the chip as the board slides up from below (the print of 4adab06: "it can't get over the lip").
    # Notch the rim over the parts room, down to the underside; the base's sensor tab fills it again.
    p = p.cut(_box(*sensor_notch_x(), SENS_Y0, rebate()[2] + 0.01, -1, BASE_T))
    p = p.cut(sensor_cover_cut())
    # sensor lead: turns forward out of the passage foot and across into the sensor pocket
    lx0, lx1 = sorted((sx + SIDE * (w / 2 - SENS_LEDGE - 2.0), gx))
    lf = lead_foot().x                    # and past where the lead leaves the passage
    lx0, lx1 = min(lx0, lf - 1.8), max(lx1, lf + 1.8)
    p = p.cut(_box(lx0, lx1, LEAD_BAND_Y[0], LEAD_BAND_Y[1], Z_CAV, BASE_T + LEAD_GROOVE_H))
    # ribbon tunnel back from the passage foot
    if REAR_EXIT == "cable":
        p = p.cut(_box(gx - TUN_W / 2, gx + TUN_W / 2, TUN_Y0, P_D1 - RIM, Z_CAV, BASE_T + TUN_H))
        # slot through the back rim, open to the rebate (the cable drops in from below; the base's tab closes it)
        p = p.cut(_box(gx - s.RIBBON_W / 2 - EXIT_CLR, gx + s.RIBBON_W / 2 + EXIT_CLR, P_D1 - RIM - 1, P_D1 + 1,
                       -1, BASE_T + s.RIBBON_T + 0.4))
        # strain relief: a taller run with one tooth hanging from the roof (the base brings up two more)
        y0, y1, yc = sr_zone()
        p = p.cut(_box(gx - TUN_W / 2, gx + TUN_W / 2, y0, y1, Z_CAV, BASE_T + SR_H))
        p = p.union(_box(gx - TUN_W / 2 - 0.01, gx + TUN_W / 2 + 0.01, yc - SR_TOOTH / 2, yc + SR_TOOTH / 2,
                         BASE_T + SR_H / 2 - SR_BITE / 2, BASE_T + SR_H + 0.01))
    else:
        cl = PORT_CLR
        pw, ph, pt = PORT_PLATE
        mw, mh, _ = PORT_MODULE
        zc = PORT_ZC
        yf = P_D1 - PORT_WALL             # recess floor (the plate's back face)
        # recess for the plate, flush with the back face
        p = p.cut(_box(PORT_X - pw / 2 - cl, PORT_X + pw / 2 + cl, yf, P_D1 + 1, zc - ph / 2 - cl, zc + ph / 2 + cl))
        # the module goes in through the wall from outside: its opening, then a pocket behind (open to the rebate)
        # with room for the solder pads and the wire bend
        p = p.cut(_box(PORT_X - mw / 2 - cl, PORT_X + mw / 2 + cl, yf - 3.0, yf + 0.01, zc - mh / 2 - cl,
                       zc + mh / 2 + cl))
        p = p.cut(_box(PORT_X - mw / 2 - cl, PORT_X + mw / 2 + cl, port_y0() - 0.5, yf - 3.0 + 0.01, Z_CAV,
                       zc + mh / 2 + cl))
        # M2 self-tapping pilots behind the plate's holes, 1 mm deeper than the screw reaches
        for sx in port_screw_xs():
            p = p.cut(_cyl_axis(PORT_PILOT_D / 2, PORT_SCREW[1] - pt + 1.0 + 0.01, cq.Vector(sx, yf + 0.01, zc),
                                cq.Vector(0, -1, 0)))
        # wires: tunnel from the passage foot to the pocket, with a slack bay for spare length
        tx0, tx1 = port_tun_x()
        p = p.cut(_box(tx0, tx1, TUN_Y0, port_y0(), Z_CAV, BASE_T + PORT_CABLE_D + 1.5))
        p = p.cut(_box(tx0, tx1, SLACK_Y0, port_y0(), Z_CAV, BASE_T + SLACK_H))
    # weight pocket
    if BALLAST:
        for x0, x1, wy0, wy1, wz1 in (W_POCKET, W_FRONT):
            p = p.cut(_box(x0, x1, wy0, wy1, Z_CAV, wz1))
    # heat-set inserts for the base screws, with a tip relief beyond each
    for x, y in BASE_SCREWS:
        p = p.cut(_zcyl(x, y, BS_INSERT_D, BASE_T - 0.01, BASE_T + BS_INSERT_L))
        p = p.cut(_zcyl(x, y, hw.TIP_RELIEF_D, BASE_T, BASE_T + BS_INSERT_L + hw.TIP_RELIEF_L))
    return p


def screw_lines():
    """(counterbore floor, unit direction down the screw, away from the tongue) per tongue screw, desk frame."""
    return [(start + d * (SCREW_L - BITE), d) for start, d in _screw_axes()]


def access_cut():
    """ACCESS_D holes along both tongue-screw axes, from the counterbore down out through the base (cut from the base
    only: in the body the counterbore already runs on into the rebate)."""
    c = None
    for cb, d in screw_lines():
        h = _cyl_axis(ACCESS_D / 2, 80, cb, d)
        c = h if c is None else c.union(h)
    return c


def access_xy():
    """Where each access hole's axis meets the desk (Z = 0)."""
    return [(cb.x + d.x * (-cb.z / d.z), cb.y + d.y * (-cb.z / d.z)) for cb, d in screw_lines()]


def lead_in_cut():
    """LEAD_IN x 45 degrees off the slot mouth's edges where it meets the seat cut's floor: the front edge (the back
    one runs flush on into the seat cut's back wall) and both ends. Built in the board frame, then placed."""
    c, L = SLOT_CLR, LEAD_IN
    y = s.OY0 - c                                         # the seat cut's floor
    x0, x1 = s.TONGUE_X0 - c, s.TONGUE_X1 + c
    z0, z1 = s.TONGUE_Z0 - c, s.TONGUE_Z1 + c

    # front edge: triangle in (y, z) at z = z0, along x
    front = (cq.Workplane("YZ").workplane(offset=x0 - L).polyline([(y + 0.01, z0 + 0.01), (y + 0.01, z0 - L),
                                                                     (y - L, z0 + 0.01)]).close()
             .extrude(x1 - x0 + 2 * L))
    # ends: triangle in (x, y) at x = x0 and x = x1, along z
    ends = None
    for xe, sgn in ((x0, -1), (x1, 1)):
        e = (cq.Workplane("XY").workplane(offset=z0 - L).polyline([(xe - sgn * 0.01, y + 0.01),
                                                                    (xe + sgn * L, y + 0.01),
                                                                    (xe - sgn * 0.01, y - L)]).close()
             .extrude(z1 - z0 + 2 * L))
        ends = e if ends is None else ends.union(e)
    return to_desk(front.union(ends))


def base():
    pl = _rebate_box(BASE_CLR, 0, BASE_T).faces("<Z").edges().chamfer(BED_CH)
    # tab that fills the rim notch under the sensor's parts room, flush with the underside and the front wall
    nx0, nx1 = sensor_notch_x()
    pl = pl.union(_box(nx0 + BASE_CLR, nx1 - BASE_CLR, SENS_Y0 + BASE_CLR, rebate()[2] + BASE_CLR + 0.5, 0, BASE_T))
    gx = groove_x()
    if REAR_EXIT == "cable":
        # tab that closes the cable slot below the cable, flush with the back face
        tab = _box(gx - s.RIBBON_W / 2 - EXIT_CLR + BASE_CLR, gx + s.RIBBON_W / 2 + EXIT_CLR - BASE_CLR,
                   P_D1 - RIM - 1.0, P_D1, 0, BASE_T)
        pl = pl.union(tab)
        # two strain-relief teeth either side of the roof tooth
        _, _, yc = sr_zone()
        for yt in (yc - SR_PITCH, yc + SR_PITCH):
            pl = pl.union(_box(gx - TUN_W / 2 + 0.2, gx + TUN_W / 2 - 0.2, yt - SR_TOOTH / 2, yt + SR_TOOTH / 2,
                               BASE_T - 0.01, BASE_T + SR_H / 2 + SR_BITE / 2))
    for x, y in BASE_SCREWS:
        pl = pl.cut(base_screw_hole(x, y))
    for x, y in feet():
        pl = pl.cut(_zcyl(x, y, FOOT_D, -1, FOOT_H))
    if ACCESS_HOLES:
        pl = pl.cut(access_cut())
    return pl


def base_screw_hole(x, y):
    """Button-head seat through the base: clearance hole, flat counterbore from the underside, and two stacked
    bridge layers (a slot the clearance-hole width, then a square), so the counterbore's roof prints without supports
    with the base on its underside."""
    c, dc, hc, lay = BS_CLR_D, BS_CBORE_D, BS_CBORE_H, hw.BRIDGE_LAYER
    h = _zcyl(x, y, c, -1, BASE_T + 1).union(_zcyl(x, y, dc, -1, hc))
    h = h.union(_box(x - dc / 2, x + dc / 2, y - c / 2, y + c / 2, hc - 0.01, hc + lay))
    return h.union(_box(x - c / 2, x + c / 2, y - c / 2, y + c / 2, hc - 0.01, hc + 2 * lay))


def build():
    return {"plinth": body(), "base": base()}
