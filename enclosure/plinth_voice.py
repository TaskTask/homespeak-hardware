# Copyright (c) 2026 TaskTask LLC
# SPDX-License-Identifier: MIT
"""Voice plinth: the two-piece plinth (plinth.py) grown to hold a Seeed ReSpeaker Lite (XIAO ESP32-S3 on its back)
and Seeed's enclosed 4 ohm speaker, so the screen can be a Home Assistant voice satellite. Part dimensions and their
sources are in respeaker.py. Desk frame as in plinth.py (X right seen from the front, Y back, Z up).

Everything the plain plinth has stays: the tongue slot, the light-sensor pocket behind louvred front slots, the rear
USB-C socket, its tunnel and slack bay, the cable passage, the base on M3 button heads into 5 mm heat-set inserts.
The ballast pockets go (the plain plinth is stable without ballast, 2026-12-10).

Mics on the front face (Ryan, 2026-12-10): the board stands upright just behind the front face, long axis across,
mic side forward, so the mics face the bed instead of hiding under the backward-leaning screen.

Why 39.2 tall (was 30): the board is 34.0 tall standing up. Its bottom edge sits in a 0.8 groove in the base (floor
3.2 up), its top edge 0.6 into a groove in the top with 0.4 to spare, and 1.6 of top is left over the groove:
3.2 + 34.0 + 0.4 + 1.6 = 39.2.

Layout (seen from the front; drawn for the slab's channel on the left, SIDE = -1, as built):
- Board: mic face 2.2 behind a 2.0 front wall (Y -30.8), centre 9.5 right of centre and 20.2 up. XIAO end on the
  right, its USB-C against the right wall, which is solid (Ryan, 2026-12-20: no board USB-C reachable from outside;
  flash over Wi-Fi, or with the base off and the board out). XMOS end (USB-C, jack, speaker connector) on the left.
- Mics: 71 apart at 20.2 up, each behind a 2.0 hole in the front face, sealed by a printed collar and a TPU seal
  ring (on the PCB).
- RGB LED (and the small red LED): sealed like a mic, by a collar and a TPU seal ring round both, so no light gets into
  the board room (or on to the sensor). No window by default (it would shine at the bed); LED_WINDOW = "skin" or
  "slot" opens one.
- Mute: a toggle switch on the back face (lever down = muted, "MUTE" engraved under it), wired to the XIAO's D3
  (GPIO4) and GND, so the ESP32 owns mute and Home Assistant sees it. The board's own Mute and Usr buttons are
  covered (recesses only); they still work with the plinth open.
- Light sensor: moved from the middle to the front-left corner, beside the board's XMOS end (the board takes the
  middle). Same pocket, guides, rim notch and louvres; the lead drops straight down the cable passage into it.
- Power: one rear USB-C. 5 V and GND are soldered to the XIAO's 5V and GND pads (they feed the ReSpeaker through the
  header) and run back through a channel to the rear socket. A USB-C pigtail into the ReSpeaker's own USB-C (the
  first design) no longer fits: the plug and its 15 mm would sit where the sensor now is.
- Speaker: as before: cone down in a recess in the base, firing at the desk through a grille, behind the slot. The
  body's underside clamps its back.
- Board mount: no screws. The PCB's long edges sit in grooves (top and base); two end blocks locate it across.
  Assembly: body upside down, board dropped into the top's groove, base on.
"""
import contextlib
import math

import cadquery as cq

import hardware as hw
import plinth as pl
import respeaker as rs

# --- heights ---
Z_BOARD0 = 3.2                        # PCB bottom edge: the floor of a 0.8 groove in the base (base top at 4.0)
BASE_GROOVE = pl.BASE_T - Z_BOARD0    # 0.8
TOP_CAPTURE = 0.6                     # PCB top edge into the top's groove
TOP_GROOVE_CLR = 0.4                  # PCB top edge -> groove roof
TOP_SKIN = 1.6                        # top over the groove
BZ = Z_BOARD0 + rs.PCB_W / 2          # 20.2: board centre height
Z_CEIL = Z_BOARD0 + rs.PCB_W - TOP_CAPTURE          # 36.6: the board room's ceiling
Z_GROOVE1 = Z_BOARD0 + rs.PCB_W + TOP_GROOVE_CLR    # 37.6
P_H = Z_GROOVE1 + TOP_SKIN                          # 39.2

# --- board, upright behind the front face ---
FRONT_T = 2.0                         # front wall in front of the board
Y_FRONT_IN = pl.P_D0 + FRONT_T        # -33.0
MIC_GAP = 2.2                         # front wall -> mic face: mic 1.28 + 0.32 to the collar as the board drops in
YM = Y_FRONT_IN + MIC_GAP             # -30.8: the board's mic-side face
Y_PCB_B = YM + rs.PCB_T               # -29.2: its XMOS-side face
BOARD_X = 9.5                         # board centre X (the XIAO end 0.5 short of the right wall's inside, 51.0)
GROOVE_CLR = 0.15                     # PCB in its grooves, front and back
END_CLR = 0.3                         # PCB end -> end block
# the board drops in through the base's rebate: the front rim (3.0) is notched behind a skin over its width, so the
# buttons (2.59 proud of the mic face) pass; a tab on the base fills the notch again, like the sensor's
RIM_SKIN = 1.5

# board room: in front of the slot, from the front wall to behind the XIAO
CAV_X = 51.5                          # side walls 2.5
BOARD_CAV = (-33.4, CAV_X, Y_FRONT_IN, -21.8)        # x0, x1, y0, y1 (z: base top -> Z_CEIL)

# --- speaker: cone down in the base's recess, behind the slot ---
SPK_FLOOR = 1.6                       # base floor under the speaker (the grille)
SPK_FOAM = 1.0                        # TPU gasket on the speaker's face, squeezed (0.6 plate + 0.8 lip, free)
Z_CONE = SPK_FLOOR + SPK_FOAM
Z_SPK_TOP = Z_CONE + rs.SPK[2]        # 24.6: the body's underside clamps here
SPK_X, SPK_Y = 3.15, 22.0             # speaker centre
SPK_CLR = 0.4                         # speaker in its base recess, each side
GRILLE_D, GRILLE_HOLE, GRILLE_PITCH = 34.0, 2.4, 3.4
FEET_H = 5.0                          # foot height (the speaker fires into this gap): the TPU feet below
CAV_Y1 = 55.5                         # back wall 2.5
CAV_Y0 = -1.0                         # behind the slot (2.4+ of wall to the slot's back face)
CAV_Y0_SPK = -3.3                     # below the speaker's top: room for the speaker's front face

# wire channels through the solid under the slot, from the board room to the speaker room (x0, x1, z0, z1)
PWR_CHAN = (31.5, 39.5, 7.0, 11.0)    # XIAO 5V / GND -> rear socket, and the mute pair -> the mute switch (clear of
                                      # the right tongue screw's driver path)
SPK_CHAN = (-22.5, -16.5, 12.0, 20.0)  # speaker lead -> the board's speaker connector

# --- acoustic and light openings in the front face ---
MIC_HOLE_D = 2.0
COLLAR_OD, COLLAR_ID, COLLAR_H = 9.5, 6.0, 0.6   # a TPU seal ring (below) between each collar and the PCB
COLLAR_CH = 0.4                                  # chamfer round each collar's face: the seal's lip rides up on to it
FOAM_T = MIC_GAP - COLLAR_H                      # 1.6: the seal ring's height once squeezed

# --- soft parts, printed in TPU 95A, black (Ryan, 2026-12-10), instead of foam and stick-on feet ---
# Seal rings: solid TPU 95A hardly squeezes, so each ring is a flat base glued to the PCB round a mic (or the LEDs)
# with a thin conical lip standing off it. The ring travels with the board as it drops in (a ring on the collar would
# have to let the 1.28 mic pass through it), its lip tip 0.2 clear of the wall, then rides up the collar's chamfer and
# is squeezed 0.4 against the collar's face. Printed flat, base down, no supports.
SEAL_R = (3.0, 4.5)                   # base ring: inner, outer radius (clear of the mic body and the LED pair)
SEAL_BASE_T = 0.6
SEAL_H = 2.0                          # PCB face -> lip tip, free (squeezed to FOAM_T)
SEAL_LIP = (0.6, 4.5, 3.9)            # wall (radial), outer radius at its root, at its tip
# Speaker gasket: a flat plate on the speaker's face with a lip round the grille, squeezed by the body's clamp
GASKET_T = 0.6
GASKET_LIP = (19.0, 0.7, 0.8)         # radius (inner edge), wall, height free (squeezed to SPK_FOAM - GASKET_T)
# Feet: a puck with a peg pressed into the base's 10 x 1.0 foot recess; the speaker fires into the gap they leave
TPU_FOOT = (11.5, 5.0)                # puck d, height (the gap under the base)
TPU_PEG = (pl.FOOT_D + 0.2, pl.FOOT_H - 0.1)       # 0.2 interference in the recess
# LEDs: a third collar and seal ring, like the mics', round both (they fit in 3.6 across); closed by default
LED_WINDOW = "none"                   # "none" (closed: no glow at the bed), "skin" (0.4 skin), "slot" (open)
LED_SLOT = (1.6, 4.4)                 # X, Z
# Mute and Usr buttons: covered (the mute switch is on the back now); the board's own buttons still work with it out
BTN_RECESS = (5.6, 4.2, 0.7)          # over each button (4.6 x 3.2, 2.59 tall: 0.39 past the gap): X, Z, depth;
                                      # run down to the underside so the button passes as the board drops in

# XIAO USB-C: no opening in the right wall (Ryan, 2026-12-20, docs/parts-family.md "Enclosure design rules")
XIAO_GAP_Z = 13.0                     # the right end block's gap round the XIAO's USB-C receptacle (Z)
XIAO_SWEEP = 0.6                      # blind relief in the right wall's inside: the receptacle's mouth (0.16 past the
                                      # wall's face) passes down it as the board drops into its groove, and sits in it

# --- mute switch on the back face (Ryan, 2026-12-10): position = state, lever DOWN = muted ---
# MTS-102: the common SPDT on-on mini toggle (6 mm bushing), used as SPST (common lug + one end lug) between the XIAO's
# D3 (GPIO4, internal pull-up) and GND. Nut-mounted through the back wall; two ribs either side of its body stop it
# turning. Sizes (typical MTS-102 datasheet; check yours): body 7.8 x 12.8 (X, Z) x 9.6 deep, lugs 4.5 more, bushing
# M6 x 0.75, 6.0 long, lever 10 long; nut 2.0 thick, 8.0 across flats, with a lock washer 0.5.
SW_X, SW_Z = 37.0, 14.3               # back face, right half: between the pillar (27, 51.5) and the screw (48.2, 48)
SW_BODY = (7.8, 9.6, 12.8)            # X, Y (behind the wall), Z
SW_LUG_L = 4.5
SW_BUSH = (6.0, 6.0)                  # thread d, length past the body
SW_NUT = (8.0, 2.0, 0.5)              # across flats, thickness, lock washer
SW_LEVER = (2.4, 10.0)                # d, length past the bushing
SW_HOLE_D = 6.4
SW_CLR = 0.2                          # body between its ribs, each side
SW_RIB = (1.6, 6.0)                   # thickness (X), depth (Y) off the wall's inside
SW_LABEL = ("MUTE", 3.5, 0.6)         # engraved under the switch (lever down = muted): text, height, depth
SW_LABEL_Z = 5.6

# light sensor: the plain pocket, moved to the front-left corner (plinth.SENS_X), beside the board's XMOS end
SENS_X = -42.9                        # pocket -51.45 .. -34.35: 2.55 of side wall, 0.95 to the board room

# current from the rear socket (5 V), worst case at once. Estimates: the screen board's and the XU316's draw aren't
# published; the amp at 5 V into 4 ohm can't deliver more than about 3 W (5 V peak: 5^2 / (2 x 4)), so the speaker's
# 5 W rating is never reached: about 0.8 A at full volume (85 % efficient), less for speech.
POWER_BUDGET_A = {"screen board (ESP32-S3, 4.3 in backlight full)": 0.5, "ReSpeaker XU316 + codec": 0.2,
                  "XIAO ESP32-S3, Wi-Fi peaks": 0.35, "amplifier, full volume, 4 ohm": 0.8}

# base screws for the voice body (SIDE = -1 layout): the plain plinth's, with those in the speaker's and the board's
# way moved
BASE_SCREWS = [(48.2, -17.0), (48.2, 48.0), (-48.3, 2.0), (-48.3, 30.0), (-8.0, -14.0), (-23.0, 50.5), (27.0, 51.5)]
# the column round each seat is sized for the 5 x 6 insert whatever NS_PLINTH_INSERT says (a 4.2 x 4 seat just has a
# smaller hole in the same column: a shorter column would float free of the walls)
KEEP_R = max(hw.PLINTH_INSERT_HOLE_D, hw.INSERT_HOLE_D) / 2 + hw.INSERT_WALL + 0.5
KEEP_Z1 = pl.BASE_T + max(hw.PLINTH_INSERT_HOLE_L, hw.INSERT_HOLE_L) + hw.TIP_RELIEF_L + 1.0
PILLARS = [(27.0, 51.5)]              # inserts away from a wall: their boss runs up to the speaker room's ceiling
PORT_KEEP = (-47.0, -27.0, 44.0, 14.5)          # x0, x1, y0, z1: solid round the rear socket's pocket and pilots


_PLAIN = (pl.P_H, pl.BALLAST, list(pl.BASE_SCREWS), pl.SENS_X, pl.LEAD_IN, pl.ACCESS_HOLES)
# the medium plinth of the parts family (docs/parts-family.md): the joint's slot lead-in and the base's access holes
LEAD_IN = 0.6
ACCESS_HOLES = True


def _set(h, ballast, screws, sens_x, lead_in=0.0, access=False):
    pl.set_height(h)
    pl.BALLAST, pl.BASE_SCREWS = ballast, list(screws)
    pl.SENS_X = sens_x
    pl.SENS_WIN_X = sens_x + pl.SENS_ELEM_DX
    pl.LEAD_IN, pl.ACCESS_HOLES = lead_in, access


def _saved():
    return (pl.P_H, pl.BALLAST, pl.BASE_SCREWS, pl.SENS_X, pl.LEAD_IN, pl.ACCESS_HOLES)


@contextlib.contextmanager
def plain():
    """The plain plinth's settings, even inside voice() (restored on exit)."""
    saved = _saved()
    _set(*_PLAIN)
    try:
        yield
    finally:
        _set(*saved)


@contextlib.contextmanager
def voice():
    """Switch plinth.py to the voice body: its height, no ballast, its base screws, the sensor in the corner."""
    assert pl.SIDE == -1, "the voice layout is drawn for the slab's channel on the left"
    assert pl.REAR_EXIT == "port", "the voice plinth needs the rear USB-C socket"
    saved = _saved()
    _set(P_H, False, BASE_SCREWS, SENS_X, LEAD_IN, ACCESS_HOLES)
    try:
        yield
    finally:
        _set(*saved)


_box, _zcyl = pl._box, pl._zcyl


def _ycyl(x, z, d, y0, y1):
    return cq.Workplane("XZ").workplane(offset=-y0).center(x, z).circle(d / 2).extrude(-(y1 - y0))


def to_desk(wp):
    """Board (rel) frame -> desk: mic side forward, rel x to desk -X (XIAO end right), rel y up, mic face at YM."""
    return (wp.rotate((0, 0, 0), (1, 0, 0), 90).rotate((0, 0, 0), (0, 0, 1), 180)
            .translate((BOARD_X, YM, BZ)))


def at(rel_xy):
    """A board-frame (x, y) as desk (X, Z) on the board's face."""
    return (BOARD_X - rel_xy[0], BZ + rel_xy[1])


def pcb_x():
    return (BOARD_X - rs.PCB_L / 2, BOARD_X + rs.PCB_L / 2)


def mic_xz():
    return [at(m) for m in rs.MICS]


def collar_xz():
    """Every collar + seal ring: the two mics and the LEDs."""
    return mic_xz() + [led_xz()]


def led_xz():
    """Centre of the two LEDs, desk X, Z."""
    return at(((rs.LED_RGB[0] + rs.LED_RED[0]) / 2, (rs.LED_RGB[1] + rs.LED_RED[1]) / 2))


def xiao_usb_mouth():
    """(x, y, z) of the XIAO's USB-C mouth centre."""
    x, z = at((rs.XIAO_X[0] - rs.XIAO_USB_OUT, 0.0))
    return x, Y_PCB_B + rs.xiao_usb_z(), z


def spk_conn_xyz():
    """Top of the board's speaker connector (its plug goes in from behind), desk."""
    (x0, x1), (y0, y1), h = rs.SPK_CONN
    x, z = at(((x0 + x1) / 2, (y0 + y1) / 2))
    return x, Y_PCB_B + h, z


def spk_box(clr=0.0, z0=None, z1=None):
    w, h, d = rs.SPK
    return _box(SPK_X - w / 2 - clr, SPK_X + w / 2 + clr, SPK_Y - h / 2 - clr, SPK_Y + h / 2 + clr,
                Z_CONE if z0 is None else z0, Z_SPK_TOP if z1 is None else z1)


def ear_pocket():
    """Room for the speaker's front ear (it reaches under the slot's back wall)."""
    tip = SPK_Y - rs.SPK_EAR_SPAN / 2
    return _box(SPK_X - rs.SPK_EAR_W / 2 - 1.0, SPK_X + rs.SPK_EAR_W / 2 + 1.0, tip - 0.8, CAV_Y0_SPK + 0.01,
                pl.Z_CAV, Z_CONE + rs.SPK_EAR_Z[1] + 1.0)


def chan_box(ch):
    x0, x1, z0, z1 = ch
    return _box(x0, x1, BOARD_CAV[3] - 0.5, CAV_Y0 + 0.5, z0, z1)


def cavity():
    """The board room at the front, the speaker room behind the slot, the wire channels between, less the plastic
    kept round the base inserts and the rear socket."""
    bx0, bx1, by0, by1 = BOARD_CAV
    c = _box(bx0, bx1, by0, by1, pl.Z_CAV, Z_CEIL)
    c = c.union(_box(-CAV_X, CAV_X, CAV_Y0, CAV_Y1, pl.Z_CAV, Z_SPK_TOP))
    c = c.union(spk_box(0.5, pl.Z_CAV, Z_SPK_TOP).intersect(_box(-CAV_X, CAV_X, CAV_Y0_SPK, CAV_Y1, -1, 99)))
    c = c.union(ear_pocket())
    for ch in (PWR_CHAN, SPK_CHAN):
        c = c.union(chan_box(ch))
    for x, y in BASE_SCREWS:
        c = c.cut(_zcyl(x, y, 2 * KEEP_R, pl.Z_CAV - 1, Z_SPK_TOP + 1 if (x, y) in PILLARS else KEEP_Z1))
    x0, x1, y0, z1 = PORT_KEEP
    return c.cut(_box(x0, x1, y0, pl.P_D1, pl.Z_CAV - 1, z1))


def end_blocks():
    """Blocks beyond each end of the PCB, from the front wall to just short of its back face: they locate it across.
    At the XIAO end they leave the XIAO's USB-C free."""
    x0, x1 = pcb_x()
    y0, y1 = Y_FRONT_IN - 0.01, Y_PCB_B - 0.1
    left = _box(x0 - END_CLR - 0.8, x0 - END_CLR, y0, y1, pl.BASE_T, Z_CEIL + 0.01)
    _, _, zc = xiao_usb_mouth()
    hz = XIAO_GAP_Z / 2
    right = _box(x1 + END_CLR, CAV_X + 0.1, y0, y1, pl.BASE_T, zc - hz).union(
        _box(x1 + END_CLR, CAV_X + 0.1, y0, y1, zc + hz, Z_CEIL + 0.01))
    return left.union(right)


def rim_notches():
    """Notches in the rim (x0, x1, y0, y1) the board's parts drop through: across its front for the buttons and mics,
    and at the right for the XIAO's USB-C mouth. The base fills each with a tab, flush with the underside."""
    x0, x1 = pcb_x()
    r = pl.rebate()
    _, yc, _ = xiao_usb_mouth()
    hw_ = rs.XIAO_USB[1] / 2 + 0.4
    return [(x0 - END_CLR, x1 + END_CLR, pl.P_D0 + RIM_SKIN, r[2] + 1.0),
            (r[1] - 1.0, CAV_X + XIAO_SWEEP, yc - hw_, yc + hw_)]


def body():
    """Voice plinth body (call inside voice())."""
    p = pl.body().cut(cavity())
    for nx0, nx1, ny0, ny1 in rim_notches():
        p = p.cut(_box(nx0, nx1, ny0, ny1, -1, pl.BASE_T))
    # the top's groove for the PCB's top edge
    x0, x1 = pcb_x()
    p = p.cut(_box(x0 - END_CLR, x1 + END_CLR, YM - GROOVE_CLR, Y_PCB_B + GROOVE_CLR, Z_CEIL - 0.01, Z_GROOVE1))
    # on the front wall's inside: mic collars, the LED's light collar, the end blocks
    for x, z in collar_xz():
        p = p.union(collar(x, z))
    p = p.union(end_blocks())
    # through the front face: mic holes, the LED window; recesses over the buttons
    for x, z in mic_xz():
        p = p.cut(_ycyl(x, z, MIC_HOLE_D, pl.P_D0 - 1, Y_FRONT_IN + 1))
    x, z = led_xz()
    sw, sh = LED_SLOT
    if LED_WINDOW == "slot":
        p = p.cut(_box(x - sw / 2, x + sw / 2, pl.P_D0 - 1, Y_FRONT_IN + 1, z - sh / 2, z + sh / 2))
    elif LED_WINDOW == "skin":
        p = p.cut(_box(x - sw / 2, x + sw / 2, pl.P_D0 + 0.4, Y_FRONT_IN + 1, z - sh / 2, z + sh / 2))
    else:
        assert LED_WINDOW == "none", LED_WINDOW
    bw, bh, bd = BTN_RECESS
    for bx, bz in (at(rs.BTN_MUTE), at(rs.BTN_USR)):
        p = p.cut(_box(bx - bw / 2, bx + bw / 2, Y_FRONT_IN - bd, Y_FRONT_IN + 1, pl.Z_CAV, bz + bh / 2))
    # the mute switch: its hole through the back wall, ribs either side of its body, the label under it
    p = p.cut(_ycyl(SW_X, SW_Z, SW_HOLE_D, CAV_Y1 - 1, pl.P_D1 + 1))
    p = p.union(sw_ribs())
    p = p.cut(sw_label())
    # the relief the XIAO's USB-C mouth drops down and sits in (blind: the right wall stays solid outside it)
    _, yc, zc = xiao_usb_mouth()
    uw, uh = rs.XIAO_USB[1], rs.XIAO_USB[0]
    p = p.cut(_box(CAV_X - 0.1, CAV_X + XIAO_SWEEP, yc - uw / 2 - 0.4, yc + uw / 2 + 0.4, pl.Z_CAV, zc + uh / 2 + 0.4))
    return p


def collar(x, z):
    """A collar on the front wall's inside, its face's outer edge chamfered (the seal's lip rides up on to it)."""
    c = (cq.Workplane("XZ").workplane(offset=-(Y_FRONT_IN - 0.01)).center(x, z).circle(COLLAR_OD / 2)
         .extrude(-(COLLAR_H + 0.01)).faces(">Y").edges().chamfer(COLLAR_CH))
    return c.cut(_ycyl(x, z, COLLAR_ID, Y_FRONT_IN - 1, Y_FRONT_IN + COLLAR_H + 1))


def sw_ribs():
    """Two ribs off the back wall's inside, either side of the switch's body, from the base's top to the ceiling."""
    w = SW_BODY[0] / 2 + SW_CLR
    t, d = SW_RIB
    return (_box(SW_X - w - t, SW_X - w, CAV_Y1 - d, CAV_Y1 + 0.01, pl.BASE_T, Z_SPK_TOP + 0.01)
            .union(_box(SW_X + w, SW_X + w + t, CAV_Y1 - d, CAV_Y1 + 0.01, pl.BASE_T, Z_SPK_TOP + 0.01)))


def sw_label():
    """'MUTE' engraved in the back face under the switch, reading the right way from behind."""
    txt, h, d = SW_LABEL
    t = cq.Workplane("XZ").text(txt, h, d + 1.0, halign="center", valign="center", kind="bold")
    # the XZ plane's normal is -Y: turn it to face +Y (seen from behind, X runs right to left)
    t = t.rotate((0, 0, 0), (0, 0, 1), 180)
    bb = t.val().BoundingBox()
    return t.translate((SW_X - (bb.xmin + bb.xmax) / 2, pl.P_D1 - d - bb.ymin, SW_LABEL_Z - (bb.zmin + bb.zmax) / 2))


def mute_switch(lever_down=True):
    """The MTS-102 in place (desk frame): body and lugs inside, bushing, washer, nut and lever outside."""
    bx, by, bz = SW_BODY
    sw = _box(SW_X - bx / 2, SW_X + bx / 2, CAV_Y1 - by, CAV_Y1, SW_Z - bz / 2, SW_Z + bz / 2)
    for dz in (-4.7, 0.0, 4.7):
        sw = sw.union(_box(SW_X - 1.0, SW_X + 1.0, CAV_Y1 - by - SW_LUG_L, CAV_Y1 - by, SW_Z + dz - 0.25,
                           SW_Z + dz + 0.25))
    bd, bl = SW_BUSH
    sw = sw.union(_ycyl(SW_X, SW_Z, bd - 0.1, CAV_Y1, CAV_Y1 + bl))
    af, nt, wt = SW_NUT
    nut = (cq.Workplane("XZ").workplane(offset=-(pl.P_D1 + wt)).center(SW_X, SW_Z)
           .polygon(6, af / math.cos(math.pi / 6)).extrude(-nt))
    sw = sw.union(_ycyl(SW_X, SW_Z, af + 1.0, pl.P_D1, pl.P_D1 + wt)).union(nut)
    ld, ll = SW_LEVER
    a = math.radians(-18.0 if lever_down else 18.0)
    lever = (_ycyl(0, 0, ld, 0, ll).rotate((0, 0, 0), (1, 0, 0), math.degrees(a))
             .translate((SW_X, CAV_Y1 + bl, SW_Z)))
    return sw.union(lever)


def grille_xy():
    pts = []
    r = GRILLE_D / 2 - GRILLE_HOLE / 2
    n = int(r / GRILLE_PITCH) + 1
    for j in range(-2 * n, 2 * n + 1):
        y = j * GRILLE_PITCH * math.sqrt(3) / 2
        for i in range(-n - 1, n + 2):
            x = (i + (j % 2) / 2) * GRILLE_PITCH
            if math.hypot(x, y) <= r:
                pts.append((SPK_X + x, SPK_Y + y))
    return pts


def base():
    """Voice plinth base (call inside voice())."""
    b = pl.base()
    # the speaker's recess (its foam gasket and the bottom of its body), with the grille in its floor
    b = b.cut(spk_box(SPK_CLR, SPK_FLOOR, pl.BASE_T + 1))
    g = None
    for x, y in grille_xy():
        h = _zcyl(x, y, GRILLE_HOLE, -1, SPK_FLOOR + 0.5)
        g = h if g is None else g.union(h)
    b = b.cut(g)
    # tabs that fill the rim's notches the board drops through, flush with the underside
    c = pl.BASE_CLR
    (fx0, fx1, fy0, _), (rx0, rx1, ry0, ry1) = rim_notches()
    r = pl.rebate()
    b = b.union(_box(fx0 + c, fx1 - c, fy0 + c, r[2] + c + 0.5, 0, pl.BASE_T))
    b = b.union(_box(r[1] - c - 0.5, rx1 - c, ry0 + c, ry1 - c, 0, pl.BASE_T))
    # the groove for the PCB's bottom edge
    x0, x1 = pcb_x()
    return b.cut(_box(x0 - END_CLR, x1 + END_CLR, YM - GROOVE_CLR, Y_PCB_B + GROOVE_CLR, Z_BOARD0, pl.BASE_T + 1))


def build():
    with voice():
        return {"plinth": body(), "base": base()}


# --- stand-ins (desk frame) for checks and renders ---
def board():
    """The ReSpeaker Lite and XIAO in place, one solid per part."""
    return {k: to_desk(v) for k, v in rs.board_parts().items()}


def speaker():
    return {k: v.translate((SPK_X, SPK_Y, Z_CONE)) for k, v in rs.speaker_parts().items()}


def seal_ring(free=True):
    """A TPU seal ring at the origin, its base on z = 0 and its lip up (as printed); squeezed to FOAM_T if not free."""
    r0, r1 = SEAL_R
    w, ro0, ro1 = SEAL_LIP
    h = SEAL_H if free else FOAM_T
    ro_tip = ro0 + (ro1 - ro0) * (h - SEAL_BASE_T) / (SEAL_H - SEAL_BASE_T) if free else ro1
    ring = cq.Workplane("XY").circle(r1).circle(r0).extrude(SEAL_BASE_T)
    lip = (cq.Workplane("XY").workplane(offset=SEAL_BASE_T - 0.01).circle(ro0).workplane(offset=h - SEAL_BASE_T + 0.01)
           .circle(ro_tip).loft())
    lip = lip.cut(cq.Workplane("XY").workplane(offset=SEAL_BASE_T - 0.02).circle(ro0 - w)
                  .workplane(offset=h - SEAL_BASE_T + 0.04).circle(ro_tip - w).loft())
    return ring.union(lip)


def seal_on_board(x, z, free=False):
    """A seal ring in place on the PCB's mic face at desk (x, z), lip toward the front wall."""
    return seal_ring(free).rotate((0, 0, 0), (1, 0, 0), 90).translate((x, YM, z))


def foam():
    """The TPU seal rings (squeezed, on the PCB round the mics and the LEDs) and the speaker's gasket (squeezed)."""
    rings = None
    for x, z in collar_xz():
        r = seal_on_board(x, z)
        rings = r if rings is None else rings.union(r)
    w, h, _ = rs.SPK
    gasket = _box(SPK_X - w / 2, SPK_X + w / 2, SPK_Y - h / 2, SPK_Y + h / 2, SPK_FLOOR, Z_CONE).cut(
        _zcyl(SPK_X, SPK_Y, rs.SPK_CONE_D + 1.0, 0, 10))
    return {"foam_mic": rings, "foam_spk": gasket}


def wires():
    """Power pair (XIAO 5V/GND -> rear socket) and the speaker lead, as 3 mm bundles along their channels: from the
    board room through the solid under the slot into the speaker room."""
    out = {}
    for n, (x0, x1, z0, z1), y1 in (("wire_pwr", PWR_CHAN, CAV_Y0 + 3.0), ("wire_spk", SPK_CHAN, CAV_Y0_SPK - 0.3)):
        xc, zc = (x0 + x1) / 2, (z0 + z1) / 2
        if n == "wire_pwr":
            xc = x0 + 2.0                                          # the left of its channel: the mute pair on the right
        out[n] = _box(xc - 1.5, xc + 1.5, BOARD_CAV[3] - 1.0, y1, zc - 1.5, zc + 1.5)
    # the mute pair (D3 + GND pads -> the switch's lugs), a 2 mm bundle along the right of the power channel, then
    # straight back under the switch's lugs
    x0, x1, z0, z1 = PWR_CHAN
    xm, zm = x1 - 1.5, (z0 + z1) / 2
    out["wire_mute"] = _box(xm - 1.0, xm + 1.0, BOARD_CAV[3] - 1.0, CAV_Y1 - SW_BODY[1] - SW_LUG_L - 0.5, zm - 1.0,
                            zm + 1.0)
    return out


def mute_pads():
    """The ReSpeaker's through-hole pads for the switch (desk X, Z; soldered from the board's back, Y_PCB_B): XIAO_D3
    and the GND beside the Usr button, on the bottom-edge breakout row (Seeed's pinout photo, measured)."""
    return {"D3": at((-32.65, -15.2)), "GND": at((-26.5, -15.2))}


def tpu_foot():
    """A TPU foot as printed: puck on the bed, peg up."""
    d, h = TPU_FOOT
    pd, ph = TPU_PEG
    return (cq.Workplane("XY").circle(d / 2).extrude(h).faces("<Z").edges().chamfer(0.4)
            .union(cq.Workplane("XY").workplane(offset=h - 0.01).circle(pd / 2).extrude(ph + 0.01)))


def tpu_feet_desk():
    """The four TPU feet in place under the base (desk frame)."""
    out = None
    for x, y in pl.feet():
        f = tpu_foot().translate((x, y, -TPU_FOOT[1]))          # puck under the base, peg up into its recess
        out = f if out is None else out.union(f)
    return out


def tpu_gasket(free=True):
    """The speaker's TPU gasket as printed: plate on the bed, lip up (fit it lip down, on the grille)."""
    w, h, _ = rs.SPK
    g = cq.Workplane("XY").rect(w, h).extrude(GASKET_T).cut(_zcyl(0, 0, rs.SPK_CONE_D + 1.0, -1, 5))
    r, t, lh = GASKET_LIP
    lh = lh if free else SPK_FOAM - GASKET_T
    return g.union(_zcyl(0, 0, 2 * (r + t), GASKET_T - 0.01, GASKET_T + lh).cut(_zcyl(0, 0, 2 * r, -1, 5)))


TPU_NAMES = {"feet": "voice_tpu_feet", "seals": "voice_tpu_seal_rings", "gasket": "voice_tpu_speaker_gasket"}


def tpu_parts():
    """The TPU 95A parts laid out for printing, flat, no supports: 4 feet, 3 seal rings, the speaker's gasket."""
    sp = TPU_FOOT[0] + 4.0
    feet = None
    for i in range(4):
        f = tpu_foot().translate(((i % 2) * sp, (i // 2) * sp, 0))
        feet = f if feet is None else feet.union(f)
    seals = None
    for i in range(3):
        r = seal_ring().translate((i * (2 * SEAL_R[1] + 4.0), 0, 0))
        seals = r if seals is None else seals.union(r)
    return {TPU_NAMES["feet"]: feet, TPU_NAMES["seals"]: seals, TPU_NAMES["gasket"]: tpu_gasket()}


# --- export ---
PRINT_NAMES = {"plinth": "nightstand_plinth_medium", "base": "nightstand_plinth_medium_base"}


def print_parts():
    """Body upside down (top on the bed, every cavity opens upward), base on its underside, as plinth.py's."""
    pp = build()
    pt = pp["plinth"].rotate((0, 0, 0), (1, 0, 0), 180)
    pt = pt.translate((0, 0, -pt.val().BoundingBox().zmin))
    return {PRINT_NAMES["plinth"]: pt, PRINT_NAMES["base"]: pp["base"]}


def standins():
    """Every non-printed part in place (desk frame), for renders: boards, speaker, foam, wires, inserts, screws."""
    import hardware as hw_
    with voice():
        out = {f"board_{k}": v for k, v in board().items()}
        out.update({f"spk_{k}": v for k, v in speaker().items()})
        out.update(foam())
        out.update(wires())
        out["mute_switch"] = mute_switch()
        out["feet"] = tpu_feet_desk()
        out["sensor"] = pl.sensor_board_box()
        out["port"] = pl.port_box()
        ins = None
        for x, y in BASE_SCREWS:
            i_ = _zcyl(x, y, hw_.PLINTH_INSERT_OD, pl.BASE_T, pl.BASE_T + hw_.PLINTH_INSERT_LEN)
            ins = i_ if ins is None else ins.union(i_)
        out["inserts"] = ins
        bs = None
        for x, y in BASE_SCREWS:
            s_ = _zcyl(x, y, hw_.BH_HEAD_D, pl.BS_CBORE_H - hw_.BH_HEAD_H, pl.BS_CBORE_H).union(
                _zcyl(x, y, 3.0, pl.BS_CBORE_H, pl.BS_CBORE_H + pl.BS_L))
            bs = s_ if bs is None else bs.union(s_)
        out["base_screws"] = bs
    return out


def export(out_dir="out/voice", with_standins=True):
    import os
    import shutil
    if os.path.isdir(os.path.join(out_dir, "standins")):
        shutil.rmtree(os.path.join(out_dir, "standins"))
    os.makedirs(out_dir, exist_ok=True)
    for name, part in {**print_parts(), **tpu_parts()}.items():
        cq.exporters.export(part, os.path.join(out_dir, name + ".stl"), tolerance=0.05, angularTolerance=0.1)
    if with_standins:
        sd = os.path.join(out_dir, "standins")
        os.makedirs(sd, exist_ok=True)
        with voice():
            asm = slab_desk()
        for name, part in {**asm, **standins()}.items():
            cq.exporters.export(part, os.path.join(sd, name + ".stl"), tolerance=0.05, angularTolerance=0.1)


def slab_desk():
    """The slab's bezel and back cover in place on the voice plinth (desk frame); call inside voice()."""
    import slab as s
    sl = s.build()
    return {"bezel": pl.to_desk(sl["bezel"]), "back": pl.to_desk(sl["back"])}
