# Copyright (c) 2026 TaskTask LLC
# SPDX-License-Identifier: MIT
"""7-inch slab: bezel + back cover for the Waveshare ESP32-S3-Touch-LCD-7B (board7b.py), on the unchanged plinth.

It is built in the 4.3-inch slab's board frame (slab.py / board.py: x along the slab seen from the BACK, y up the slab,
z toward the back, z = 0 at the old PCB's back face), so plinth.to_desk() places it, and everything the plinth is cut
for comes straight from slab.py: the tongue (size, the two M3 inserts, the cable channel), the slab's back face
(slab.Z_BO) and the strip of slab that sinks into the plinth top (slab.OY0, z from slab.Z_F to slab.Z_BO). The plinth
is not changed.

Layout, seen from the back (as board7b.py):
- Bezel: a solid frame FRAME wide round the cover glass. The glass sits FLUSH with the bezel's front face (nothing
  overlaps it, Ryan's call 2026-12-18): a pocket the glass's outline plus POCKET_CLR_X / _Y a side, with the glass's corner
  radius, GLASS_T + TAPE_T deep, and behind it a ledge under the glass's overhang (the 5-15 mm the glass sticks out past
  the LCD's bracket on each side). The 7B goes in from the FRONT: the bracket and the PCB pass through the ledge's
  opening and the glass lands on four pads of thin VHB tape on the ledge, which hold it. The ledge runs solid back to
  the split face. The bezel prints face down on the smooth plate (2026-12-22); the ledge, its one overhang, prints on a
  PLA support interface (docs/slab-7b.md). Six M3 heat-set inserts in the
  frame (two per side, one top, one bottom) take the back cover's screws.
- Back cover: back plate + walls, joined to the bezel at Z_SPLIT by a lap joint as on slab.py (2026-12-22): the bezel's
  outer LIP_T of wall runs on LIP_H past the split as a lip, and the back cover's wall steps in under it, so the two
  lock together edgewise before the six screws go in. The bezel prints face down (its lip on top), the back cover back
  face down (its step on top): neither has an overhang. Four standoffs reach forward to the bracket's four M3 points (board7b.PANEL_M3) and stop
  BACKUP_GAP short of them: they do nothing with the tape alone, and if the tape ever lets go, four M3 x 16 screws
  through them pull the glass back onto the ledge. The tongue hangs below it, the same as slab.py's.
- The back face stays at slab.Z_BO, so the slab's back sits where the 4.3-inch one did and the plinth joint doesn't
  move. The 7B is deeper (board7b.DEPTH), so the extra goes forward. Forward of slab.Z_F the bottom face steps up by
  STEP, just enough to clear the plinth top (the plinth top is cut only for the old slab's thickness); behind slab.Z_F
  a foot, the old slab's bottom edge, drops into that cut and fills it.
- Cables: the power lead (5 V from the plinth's rear USB-C socket to the 7B's J9 POWER header) and the light sensor's
  lead (to H1 I2C) both plug into the vertical PH2.0 headers on the PCB's left edge (seen from the back), bend over
  the PCB's edge, run down beside it and along the bare panel bracket below it, past the bracket's bottom edge, and
  into the tongue's channel at the same place as before. The headers' plugs and the wires' bend set the depth
  (board7b.DEPTH).
"""
import math

import cadquery as cq

import board as b
import board7b as d
import hardware as hw
import slab as s

T = math.radians(b.TILT)

# --- depth stack (old board frame, z toward the back) ---
Z_BO = s.Z_BO                         # back face: where the 4.3-inch slab's was (7.0)
BACK_T = 2.0
Z_BI = Z_BO - BACK_T                  # back plate inner face (5.0)
COMP_CLR = 0.5                        # tallest part on the PCB (the wires over the header plugs) -> back plate
Z_GLASS = Z_BI - COMP_CLR - d.DEPTH   # glass front face (-18.0)
Z_GLASS_BACK = Z_GLASS + d.GLASS_T
Z_PANEL = Z_GLASS + d.PANEL_Z         # panel back
Z_F = Z_GLASS                         # bezel front face: the glass is flush with it
SLAB_T = Z_BO - Z_F                   # 25.0
# the glass's pads: thin VHB tape (3M 4905, clear, 0.5) between the glass's overhang and the ledge
TAPE_T = 0.5
Z_LEDGE = Z_GLASS_BACK + TAPE_T       # ledge face (the pocket is GLASS_T + TAPE_T deep)
TAPE_W, TAPE_H, TAPE_DY = 6.0, 20.0, 30.0   # 4 pads on the side ledges, +- TAPE_DY from the glass centre
# bezel / back cover split. -3.0 leaves room for each insert (6.5) and its tip relief (2.5) in the bezel
# frame with >= 1 mm in front of it.
Z_SPLIT = -3.0
# the lap joint (2026-12-22, Ryan: lock the two together as the 4.3-inch slab's do): the bezel's outer LIP_T of wall
# runs on LIP_H past Z_SPLIT; the back cover's wall steps in LIP_T + LIP_CLR under it. LIP_CLR is slab.py's 0.2 plus 0.1
# for PETG (the lip's inner face prints as a hole's wall and comes out small). The lip stops LIP_END_GAP short of the
# back cover's shoulder, so the screws pull the inner faces together at Z_SPLIT and never load the lip's end.
LIP_T, LIP_H = s.LIP_T, s.LIP_H        # 1.2, 2.0
LIP_CLR = 0.3
LIP_END_GAP = 0.1
Z_SHOULDER = Z_SPLIT + LIP_H + LIP_END_GAP   # the back cover's full wall starts here

# --- outline ---
GLASS_CLR = 0.25                      # glass in its pocket, each side: the visible gap round the glass
PW2 = d.GLASS_W / 2 + GLASS_CLR       # pocket half sizes (96.73 x 55.59)
PH2 = d.GLASS_H / 2 + GLASS_CLR
# The glass's pocket itself is looser than GLASS_CLR (2026-12-22): Ryan's face-down bezel held the glass "too tight on
# the long axis, by less than a millimetre, and slightly too tight on the short axis", so the pocket is the glass plus
# POCKET_CLR_X / POCKET_CLR_Y a side (0.8 / 0.4 more than before overall). PW2 / PH2 (GLASS_CLR) still set the frame,
# the outline, the screws and the back cover, which don't move; the frame round the pocket is 0.4 / 0.2 thinner.
POCKET_CLR_X = 0.65                   # long axis (192.96 glass -> 194.26 pocket)
POCKET_CLR_Y = 0.45                   # short axis (110.68 glass -> 111.58 pocket)
POCKET_R = d.GLASS_R + POCKET_CLR_Y   # the pocket's corners follow the glass's
# the ledge's opening: the bracket plus PANEL_CLR a side, and a notch for the flex cables that wrap round the bracket's
# bottom edge (they stand below it, between the glass and the bracket's back)
# Ryan's first print (2026-12-21) was very tight round the bracket at 0.5, so 1.0 now: the bracket measured within
# about 0.2 by calipers, the LCD stands 0.6 past the bracket's bottom edge in the STEP, and a printed opening comes out
# small.
PANEL_CLR = 1.0
FLEX_CLR = 1.0
# the parts that stand past the PCB's top edge (board7b.TOP_PARTS: the UART switch, BOOT, RESET) get a relief in the
# opening's top edge, PARTS_CLR past their tops (they were 0.35 into the first print's opening). No button holes: they
# are reached with the back cover off.
PARTS_CLR = 1.0
# the ESP32 module's antenna end: the opening steps up round it to ANT_CLEAR past its end, the full depth of the bezel,
# so no plastic sits near the antenna (it was 0.24 from the first print's wall)
ANT_SIDE = 4.0                        # past the module's sides
ANT_CLEAR = 5.0                       # past the antenna's end
# frame round the pocket: wide enough for a screw head's counterbore (6.2) in the back cover with HEAD_WALL of plastic
# each side, over the insert in the bezel (which then has 2.1 of plastic each side)
HEAD_WALL = 1.3
FRAME = hw.BH_CBORE_D + 2 * HEAD_WALL                 # 8.8
GX = b.CX                             # glass centre (x): the slab is centred on the plinth like the old one
OW = 2 * (PW2 + FRAME)                # 208.66
CORNER_R = 14.0
FRONT_R, BACK_R, SEAM_CH = s.FRONT_R, s.BACK_R, s.SEAM_CH


def _step():
    """How far the bottom face forward of slab.Z_F must sit above slab.OY0 so it clears the plinth top by STEP_CLR (the
    plinth's top is only cut for the old slab's thickness)."""
    import plinth as pl
    z_desk = pl.to_desk_pt((GX, s.OY0, s.Z_F)).z
    need = pl.P_H + STEP_CLR - z_desk
    return math.ceil(need / math.cos(T) * 10) / 10


STEP_CLR = 0.6
STEP = _step()                        # 3.2
OYB = s.OY0 + STEP                    # bottom face of the slab forward of slab.Z_F
GCY = OYB + FRAME + PH2               # glass centre (y)
OY1 = GCY + PH2 + FRAME
OH = OY1 - OYB
OCX, OCY = GX, (OYB + OY1) / 2
PY0, PY1 = GCY - PH2, GCY + PH2       # pocket (cavity) bottom / top
PX0, PX1 = GX - PW2, GX + PW2
# the glass pocket proper (POCKET_CLR_X / _Y round the glass)
QX0, QX1 = GX - d.GLASS_W / 2 - POCKET_CLR_X, GX + d.GLASS_W / 2 + POCKET_CLR_X
QY0, QY1 = GCY - d.GLASS_H / 2 - POCKET_CLR_Y, GCY + d.GLASS_H / 2 + POCKET_CLR_Y
OX0, OX1 = GX - OW / 2, GX + OW / 2
# foot: the strip of the old slab's bottom edge that sinks into the plinth top's cut, y slab.OY0 .. OYB, z slab.Z_F ..
# Z_BO. It is the joint's seat band (joint.py): since the parts family (2026-12-17) it runs the whole flat bottom edge,
# corner to corner, as the 4.3-inch slab's bottom edge does, so it fills the cut on every plinth up to
# joint.PLINTH_W_MAX wide (it was the 108 plinth's width + 2 each side, which left gaps on the 116 full plinth). The
# lower front edge is chamfered 45 degrees so it prints without support (bezel face down).
FOOT_X0, FOOT_X1 = OX0 + CORNER_R, OX1 - CORNER_R          # 183.1 long
FOOT_R = 1.5

# --- the picture (the visible area's centre), for the stability checks ---
PIC_CX, PIC_CY = GX, GCY + d.VIS_DY

# --- back cover screws: M3 x 16 button head from the back into heat-set inserts in the bezel frame ---
SCREW_L = 16.0
INS_C = FRAME / 2                                     # insert / screw centre, out from the pocket edge
SIDE_SCREW_DY = 38.0
SCREWS = [(PX0 - INS_C, GCY - SIDE_SCREW_DY), (PX0 - INS_C, GCY + SIDE_SCREW_DY),
          (PX1 + INS_C, GCY - SIDE_SCREW_DY), (PX1 + INS_C, GCY + SIDE_SCREW_DY),
          (GX, PY1 + INS_C), (GX, PY0 - INS_C)]
HEAD_SEAT = Z_BO - hw.BH_CBORE_H      # head counterbore floor

# --- the VHB pads: two on each side ledge, centred on the glass's overhang past the ledge's opening ---
def pads():
    """(x0, x1, y0, y1) of each tape pad, in this (old board) frame."""
    out = []
    for sx in (-1, 1):
        edge = d.GLASS_W / 2
        inner = (d.BACK_X[1] if sx > 0 else -d.BACK_X[0]) + PANEL_CLR
        xc = GX + sx * (edge + inner) / 2
        for sy in (-1, 1):
            yc = GCY + sy * TAPE_DY
            out.append((xc - TAPE_W / 2, xc + TAPE_W / 2, yc - TAPE_H / 2, yc + TAPE_H / 2))
    return out


# --- backup: standoffs on the back cover to the bracket's M3 points ---
BACKUP_D = 10.5                       # standoff diameter: 3.55 of wall round the M3 hole (was 7.0, 2026-12-22)
# Ryan's first back (PETG, back face down) had the standoffs pop off: the head's counterbore goes through the 2 mm plate,
# so a 7.0 standoff joined the plate by a 0.4 ring. Now each one flares into the plate and has four ribs, all trimmed
# BACKUP_KEEP clear of the board, its leads and the antenna window.
BACKUP_FLARE_D = 20.0                 # the flare's diameter at the plate ...
BACKUP_FLARE_H = 4.75                 # ... narrowing to BACKUP_D this far from it (45 degrees)
BACKUP_RIB_T = 2.0
BACKUP_RIB_R = 12.0                   # the ribs reach this far from the axis, on the plate
BACKUP_RIB_H = 9.0                    # and this far up the standoff
BACKUP_KEEP = 1.0
BACKUP_GAP = 0.3                      # standoff tip -> the bracket's back (glass on its tape)
BACKUP_L = 16.0                       # M3 x 16 button head, head on the standoff (the back plate is counterbored)
Z_BACKUP_TIP = Z_PANEL + BACKUP_GAP
BACKUP_SEAT = Z_BI                    # the head's seat: the counterbore goes through the 2 mm back plate


def backups():
    """(x, y) of the four standoffs (the bracket's M3 points), in this (old board) frame."""
    return [to_board(x, y)[:2] for x, y in d.PANEL_M3]


def _backup_keepout():
    """Where the standoffs' flares and ribs may not go: the board, its leads (with their plugs), the flex and the antenna window,
    each grown by BACKUP_KEEP."""
    k = BACKUP_KEEP
    out = None
    for sol in [pcb(), flex(), lead("J9 POWER"), lead("H1 I2C")]:
        bb = sol.val().BoundingBox()
        b = _box(bb.xmin - k, bb.xmax + k, bb.ymin - k, bb.ymax + k, bb.zmin - k, Z_BI + 1)   # nothing over them, either
        out = b if out is None else out.union(b)
    ax0, ax1 = to_board(d.ANT_X[0], 0)[0] - ANT_MARGIN, to_board(d.ANT_X[1], 0)[0] + ANT_MARGIN
    ay0, ay1 = to_board(0, d.ANT_Y[0])[1] - ANT_MARGIN, min(to_board(0, d.ANT_Y[1])[1] + ANT_MARGIN, PY1)
    return out.union(_box(ax0 - k, ax1 + k, ay0 - k, ay1 + k, Z_BI - 20, Z_BO + 1))


def _backup_brace(x, y):
    """A standoff's flare and four ribs, before the keep-out trim."""
    r0, r1 = BACKUP_D / 2, BACKUP_FLARE_D / 2
    flare = cq.Workplane(obj=cq.Solid.makeCone(r0, r1, BACKUP_FLARE_H, cq.Vector(x, y, Z_BI - BACKUP_FLARE_H)))
    flare = flare.union(_cyl(x, y, BACKUP_FLARE_D, Z_BI - 0.01, Z_BI + 0.01))
    for ang in (0, 90, 180, 270):
        rib = (cq.Workplane("XZ").polyline([(0, Z_BI + 0.01), (BACKUP_RIB_R, Z_BI + 0.01), (BACKUP_RIB_R, Z_BI),
                                             (r0 - 0.2, Z_BI - BACKUP_RIB_H), (0, Z_BI - BACKUP_RIB_H)]).close()
               .extrude(BACKUP_RIB_T / 2, both=True)
               .rotate((0, 0, 0), (0, 0, 1), ang).translate((x, y, 0)))
        flare = flare.union(rib)
    return flare


# --- fit-check frame: the bezel's front, the pocket and the ledge only, to drop the glass into before the full print ---
FIT_WALL = 3.0                        # frame wall round the pocket
FIT_BASE = 1.0                        # ledge thickness behind the pocket
FIT_TAB = (12.0, 5.0)                 # a tab on the top (antenna) edge, so the glass goes in the right way round
# fit ring: the bezel's wall round the ledge's opening, the full depth from the ledge to the back face, RING_W wide (more
# at the top, round the reliefs): it drops over the board's back onto the glass to check the bracket, BOOT / RESET and
# the antenna before the full bezel
RING_W = 2.4


# --- antenna: the back plate is thinned over the ESP32's antenna, and no screw or insert comes near it ---
ANT_PLATE = 1.2
ANT_MARGIN = 4.0
ANT_KEEP = 25.0                       # no screw or insert within this of the antenna

# --- no service opening (Ryan, 2026-12-20): the back plate is solid behind the 7B's USB-C pair. Power comes from the
# plinth's rear USB-C up the cable channel to J9 POWER, updates go over Wi-Fi, and USB (flashing, logs) is done with
# the back cover off. See "Enclosure design rules" in docs/parts-family.md.

# --- cables (stand-ins for the clearance checks) ---
WIRE = 3.5                            # lead bundle, flat on the panel back


def _box(x0, x1, y0, y1, z0, z1):
    return cq.Workplane("XY").box(x1 - x0, y1 - y0, z1 - z0, centered=False).translate((x0, y0, z0))


def _rrect(x0, x1, y0, y1, z0, z1, r):
    w = cq.Workplane("XY").workplane(offset=z0).center((x0 + x1) / 2, (y0 + y1) / 2).rect(x1 - x0, y1 - y0) \
        .extrude(z1 - z0)
    return w.edges("|Z").fillet(r) if r > 0 else w


def _cyl(x, y, dia, z0, z1):
    return cq.Workplane("XY").workplane(offset=z0).center(x, y).circle(dia / 2).extrude(z1 - z0)


def to_board(x, y, z=0.0):
    """board7b frame (from the glass centre, z back from the glass front) -> this (old board) frame."""
    return (GX + x, GCY + y, Z_GLASS + z)


def _outline(z0, z1, inset=0.0):
    return _rrect(OX0 + inset, OX1 - inset, OYB + inset, OY1 - inset, z0, z1, max(CORNER_R - inset, 0.3))


def _foot(z0, z1):
    f = _box(FOOT_X0, FOOT_X1, s.OY0, OYB + 1.0, z0, z1).edges("|Z").fillet(FOOT_R)
    return f


def _pocket(z0, z1):
    """The bezel's glass pocket (POCKET_CLR_X / _Y round the glass)."""
    return _rrect(QX0, QX1, QY0, QY1, z0, z1, POCKET_R)


def _cavity(z0, z1):
    """The back cover's cavity: the frame's reference outline (GLASS_CLR round the glass), unchanged."""
    return _rrect(PX0, PX1, PY0, PY1, z0, z1, d.GLASS_R + GLASS_CLR)


def top_reliefs():
    """(x0, x1, y1) of the reliefs in the opening's top edge (this frame): one over the UART switch, BOOT and RESET, and
    the antenna's keep-out over the module's end."""
    sw = [v for k, v in d.TOP_PARTS.items() if k != "ESP32 module"]
    bx0 = min(v[0][0] for v in sw) - PARTS_CLR
    bx1 = max(v[0][1] for v in sw) + PARTS_CLR
    by1 = max(v[1] for v in sw) + PARTS_CLR
    mx, my, _ = d.TOP_PARTS["ESP32 module"]
    return [(GX + bx0, GX + bx1, GCY + by1),
            (GX + mx[0] - ANT_SIDE, GX + mx[1] + ANT_SIDE, GCY + max(my, d.ANT_Y[1]) + ANT_CLEAR)]


def _ledge_opening(z0, z1):
    """The ledge's opening: the bracket (board7b.BACK_X / BACK_Y) plus PANEL_CLR a side, with the flex notch at the bottom and the reliefs over the
    top-edge parts and the antenna."""
    x0, y0, _ = to_board(d.BACK_X[0] - PANEL_CLR, d.BACK_Y[0] - PANEL_CLR)
    x1, y1, _ = to_board(d.BACK_X[1] + PANEL_CLR, d.BACK_Y[1] + PANEL_CLR)
    o = _rrect(x0, x1, y0, y1, z0, z1, 1.0)
    fx0, fy0, _ = to_board(d.FLEX_X[0] - FLEX_CLR, d.FLEX_Y[0] - FLEX_CLR)
    fx1, _, _ = to_board(d.FLEX_X[1] + FLEX_CLR, 0)
    o = o.union(_box(fx0, fx1, fy0, y0 + 2.0, z0, z1))
    for rx0, rx1, ry1 in top_reliefs():
        o = o.union(_rrect(rx0, rx1, y1 - 3.0, ry1, z0, z1, 1.0))
    return o


def _channel(z0, z1):
    return _box(s.CHAN_X0, s.CHAN_X1, s.OY0 - 1.0, PY0 + 0.5, z0, z1)


def bezel():
    sh = _outline(Z_F, Z_SPLIT)
    sh = s._soft_edge(sh, "<Z", FRONT_R)
    # the lap joint's lip, its outer back edge chamfered for the seam's V reveal
    lip = _outline(Z_SPLIT - 0.01, Z_SPLIT + LIP_H)
    if SEAM_CH:
        lip = lip.faces(">Z").edges().chamfer(SEAM_CH)
    sh = sh.union(lip.cut(_outline(Z_SPLIT - 1, Z_SPLIT + LIP_H + 1, inset=LIP_T)))
    # foot, the bezel's share of it (z slab.Z_F .. Z_SPLIT), its lower front edge chamfered 45 degrees
    foot = _foot(s.Z_F, Z_SPLIT)
    ch = (cq.Workplane("YZ").polyline([(s.OY0 - 1, s.Z_F - 1), (OYB, s.Z_F - 1), (OYB, s.Z_F), (s.OY0, s.Z_F + STEP),
                                       (s.OY0 - 1, s.Z_F + STEP)]).close()
          .extrude(OW + 10).translate((OX0 - 5, 0, 0)))
    sh = sh.union(foot.cut(ch))
    # the glass pocket from the front face back to the ledge, then the ledge's opening on through the split
    sh = sh.cut(_pocket(Z_F - 1, Z_LEDGE))
    sh = sh.cut(_ledge_opening(Z_LEDGE - 0.01, Z_SPLIT + 1))
    # heat-set inserts for the back cover screws, from the split face, with a tip relief beyond
    for x, y in SCREWS:
        sh = sh.cut(_cyl(x, y, hw.INSERT_HOLE_D, Z_SPLIT - hw.INSERT_HOLE_L, Z_SPLIT + 0.01))
        sh = sh.cut(_cyl(x, y, hw.TIP_RELIEF_D, Z_SPLIT - hw.INSERT_HOLE_L - hw.TIP_RELIEF_L, Z_SPLIT))
    # cable channel notch through the bottom wall and the foot, open through the lip so the leads lay in from the back
    # (the back cover's wall closes it from behind, as on slab.py)
    sh = sh.cut(_channel(s.CHAN_Z0, Z_SPLIT + LIP_H + 1.0))
    return sh


def back():
    sh = _outline(Z_SHOULDER, Z_BO)
    sh = s._soft_edge(sh, ">Z", BACK_R)
    if SEAM_CH:
        sh = sh.faces("<Z").edges().chamfer(SEAM_CH)
    # the lap joint: the wall steps in LIP_T + LIP_CLR from Z_SPLIT to the shoulder, under the bezel's lip
    sh = sh.union(_outline(Z_SPLIT, Z_SHOULDER + 0.01, inset=LIP_T + LIP_CLR))
    # the back cover's share of the foot (z Z_SPLIT .. Z_BO), cut back to OYB where the lip's bottom run lies on it (the
    # lip slides along the foot's top face; a clearance below the lip would leave a slot open at the foot's ends)
    sh = sh.union(_foot(Z_SPLIT, Z_BO))
    sh = sh.cut(_box(FOOT_X0 - 1, FOOT_X1 + 1, OYB, OYB + LIP_T + LIP_CLR, Z_SPLIT - 0.1, Z_SHOULDER))
    sh = sh.cut(_cavity(Z_SPLIT - 1, Z_BI))
    # thin the back plate over the antenna (from inside)
    ax0, ax1 = to_board(d.ANT_X[0], 0)[0] - ANT_MARGIN, to_board(d.ANT_X[1], 0)[0] + ANT_MARGIN
    ay0, ay1 = to_board(0, d.ANT_Y[0])[1] - ANT_MARGIN, min(to_board(0, d.ANT_Y[1])[1] + ANT_MARGIN, PY1)
    sh = sh.cut(_box(ax0, ax1, ay0, ay1, Z_BI - 0.1, Z_BO - ANT_PLATE))
    # backup standoffs to the bracket's M3 points, with a clearance hole and the head's counterbore through the plate
    keep = _backup_keepout()
    for x, y in backups():
        sh = sh.union(_cyl(x, y, BACKUP_D, Z_BACKUP_TIP, Z_BI + 0.01))
        sh = sh.union(_backup_brace(x, y).cut(keep))
        sh = sh.cut(_cyl(x, y, hw.M3_CLR_D, Z_BACKUP_TIP - 0.1, Z_BO + 0.1))
        sh = sh.cut(_cyl(x, y, hw.BH_CBORE_D, BACKUP_SEAT, Z_BO + 0.1))
    # screws: clearance holes through the wall, button heads in counterbores in the back face
    for x, y in SCREWS:
        sh = sh.cut(_cyl(x, y, hw.M3_CLR_D, Z_SPLIT - 0.1, Z_BO + 0.1))
        sh = sh.cut(_cyl(x, y, hw.BH_CBORE_D, HEAD_SEAT, Z_BO + 0.1))
    # tongue, as slab.py's (the plinth's slot is cut for it): 0.2 below the bezel's foot, joined to the back cover above
    # the lap joint
    t = _box(s.TONGUE_X0, s.TONGUE_X1, s.TONGUE_Y0, s.TONGUE_Y1 - s.TONGUE_GAP, s.TONGUE_Z0, s.TONGUE_Z1)
    t = t.edges("|Y").fillet(1.0)
    t = t.union(_box(s.TONGUE_X0, s.TONGUE_X1, s.TONGUE_Y1 - s.TONGUE_GAP - 0.01, s.TONGUE_Y1 + 0.5, Z_SPLIT + 0.01,
                     s.TONGUE_Z1))
    sh = sh.union(t)
    sh = sh.cut(_box(s.CHAN_X0, s.CHAN_X1, s.TONGUE_Y0 - 1, PY0 + 0.5, s.CHAN_Z0, s.CHAN_Z1))
    if s.TONGUE_CHAN_OPEN:
        sh = sh.cut(_box(s.CHAN_X0, s.CHAN_X1, s.TONGUE_Y0 - 1, s.TONGUE_Y1, s.TONGUE_Z0 - 1, s.CHAN_Z0 + 0.01))
    for x in s.INSERT_X:
        sh = sh.cut(cq.Workplane(obj=cq.Solid.makeCylinder(s.INSERT_D / 2, s.INSERT_L + 0.01,
                                                          cq.Vector(x, s.TONGUE_Y0 - 0.01, s.INSERT_Z),
                                                          cq.Vector(0, 1, 0))))
        sh = sh.cut(cq.Workplane(obj=cq.Solid.makeCylinder(hw.TIP_RELIEF_D / 2, s.INSERT_L + hw.TIP_RELIEF_L,
                                                          cq.Vector(x, s.TONGUE_Y0 - 0.01, s.INSERT_Z),
                                                          cq.Vector(0, 1, 0))))
    return sh


# --- stand-ins (old board frame) for the checks and renders ---

def glass():
    x0, y0, z0 = to_board(-d.GLASS_W / 2, -d.GLASS_H / 2, 0)
    return _rrect(x0, x0 + d.GLASS_W, y0, y0 + d.GLASS_H, z0, z0 + d.GLASS_T, d.GLASS_R)


def panel():
    """The LCD + bracket, as the outermost of the measured and the STEP outlines (board7b.BACK_X / BACK_Y)."""
    x0, y0, _ = to_board(d.BACK_X[0], d.BACK_Y[0])
    x1, y1, _ = to_board(d.BACK_X[1], d.BACK_Y[1])
    return _box(x0, x1, y0, y1, Z_GLASS_BACK, Z_PANEL)


def flex():
    x0, y0, z0 = to_board(d.FLEX_X[0], d.FLEX_Y[0], d.FLEX_Z[0])
    x1, y1, z1 = to_board(d.FLEX_X[1], d.FLEX_Y[1], d.FLEX_Z[1])
    return _box(x0, x1, y0, y1, z0, z1)


def pcb():
    """The PCB and the low parts on its back, as one block, plus the header row."""
    x0, y0, _ = to_board(d.PCB_X0, d.PCB_Y0)
    x1, y1, _ = to_board(d.PCB_X1, d.PCB_Y1)
    blk = _box(x0, x1, y0, y1, Z_PANEL, Z_GLASS + d.PARTS_Z)
    hy = [v for r in d.HDR_Y.values() for v in r]
    hx0, hy0, _ = to_board(d.HDR_X[0], min(hy))
    hx1, hy1, _ = to_board(d.HDR_X[1], max(hy))
    blk = blk.union(_box(hx0, hx1, hy0, hy1, Z_GLASS + d.PCB_Z_BACK, Z_GLASS + d.HDR_Z))
    for (px0, px1), py1, (pz0, pz1) in d.TOP_PARTS.values():
        bx0, by0, bz0 = to_board(px0, d.PCB_Y1 - 3.0, pz0)
        bx1, by1, bz1 = to_board(px1, py1, pz1)
        blk = blk.union(_box(bx0, bx1, by0, by1, bz0, bz1))
    return blk


def tape():
    out = None
    for x0, x1, y0, y1 in pads():
        f = _box(x0, x1, y0, y1, Z_GLASS_BACK, Z_LEDGE)
        out = f if out is None else out.union(f)
    return out


def header_plug(name):
    """The plug in one of the PH2.0 headers, standing PLUG_PROUD past it, and the wires bending over above it toward the
    PCB's left edge (seen from the back), within DEPTH."""
    hx0, hy0, _ = to_board(d.HDR_X[0], d.HDR_Y[name][0])
    hx1, hy1, _ = to_board(d.HDR_X[1], d.HDR_Y[name][1])
    zh = Z_GLASS + d.HDR_Z
    plug = _box(hx0, hx1, hy0, hy1, zh, zh + d.PLUG_PROUD)
    xl = to_board(d.PCB_X0, 0)[0] - 1.0 - WIRE
    bend = _box(xl, hx1, (hy0 + hy1) / 2 - WIRE / 2, (hy0 + hy1) / 2 + WIRE / 2, zh + d.PLUG_PROUD - 0.01,
                Z_GLASS + d.DEPTH)
    return plug.union(bend)


def lead(name):
    """One lead from its header to the tongue's channel: up out of the plug and over the PCB's left edge, down beside
    the PCB, along below it (behind the bracket), then down past the panel's bottom edge into the channel."""
    plug = header_plug(name)
    xl = to_board(d.PCB_X0, 0)[0] - 1.0 - WIRE                # lane just outside the PCB's left edge
    _, hy, _ = to_board(0, sum(d.HDR_Y[name]) / 2)
    _, py0, _ = to_board(0, d.PCB_Y0)
    y_run = py0 - 3.0 - WIRE                                  # along, below the PCB
    z0, z1 = s.CHAN_Z0 + 0.4, s.CHAN_Z0 + 0.4 + 1.6           # flat, in the channel's z range
    xc = (s.CHAN_X0 + s.CHAN_X1) / 2 + (-2.5 if "POWER" in name else 2.5)
    turn = _box(xl, xl + WIRE, hy - WIRE / 2, hy + WIRE / 2, z0, Z_GLASS + d.DEPTH)
    down = _box(xl, xl + WIRE, y_run, hy + WIRE / 2, z0, z1)
    along = _box(xl, xc + WIRE / 2, y_run, y_run + WIRE, z0, z1)
    drop = _box(xc - WIRE / 2, xc + WIRE / 2, s.TONGUE_Y0 - 0.5, y_run + WIRE, z0, z1)
    return plug.union(turn).union(down).union(along).union(drop)


def fit_frame(bz=None):
    """The fit check: the bezel's front cut down to the pocket and FIT_BASE of ledge behind it, FIT_WALL round the
    pocket, plus a tab on the top edge. Same orientation and pocket as the bezel (it prints face down too, its ledge on
    the same PLA support interface)."""
    bz = bezel() if bz is None else bz
    band = _rrect(QX0 - FIT_WALL, QX1 + FIT_WALL, QY0 - FIT_WALL, QY1 + FIT_WALL, Z_F - 1, Z_LEDGE + FIT_BASE,
                  POCKET_R + FIT_WALL)
    f = bz.intersect(band)
    tw, th = FIT_TAB
    tab = _box(GX - tw / 2, GX + tw / 2, QY1 + FIT_WALL - 1.0, QY1 + FIT_WALL + th, Z_F, Z_LEDGE + FIT_BASE)
    return f.union(tab.edges("|Z").fillet(1.5))


# --- joint test: the lap joint at one corner (top left seen from the back, with a side screw), both halves ---
JT_LEG = 40.0                          # along each edge from the corner
JT_DEPTH = hw.INSERT_HOLE_L + hw.TIP_RELIEF_L + 1.0   # bezel piece, in front of the split: the insert and its relief


def joint_test(bz=None, bk=None):
    """(bezel piece, back piece): the top-left corner of each, JT_LEG along both edges, the bezel cut JT_DEPTH in front of
    the split (its lip, one insert) and the back cover whole (the stepped wall, the screw's hole and counterbore). In
    the slab's frame; enclosure.py lays them out for printing."""
    bz = bezel() if bz is None else bz
    bk = back() if bk is None else bk
    box = _box(OX0 - 1, OX0 + JT_LEG, OY1 - JT_LEG, OY1 + 1, Z_SPLIT - JT_DEPTH, Z_BO + 1)
    return bz.intersect(box), bk.intersect(box)


def fit_ring(bz=None):
    """The fit ring: the bezel's wall round the ledge's opening, from the ledge face to the back face, RING_W wide (and
    wider over the top reliefs). Printed with its back face down; it drops over the board's back and sits on the glass."""
    bz = bezel() if bz is None else bz
    x0, y0, _ = to_board(d.BACK_X[0] - PANEL_CLR, d.BACK_Y[0] - PANEL_CLR)
    x1, y1, _ = to_board(d.BACK_X[1] + PANEL_CLR, d.BACK_Y[1] + PANEL_CLR)
    fx0, fy0, _ = to_board(d.FLEX_X[0] - FLEX_CLR, d.FLEX_Y[0] - FLEX_CLR)
    fx1, _, _ = to_board(d.FLEX_X[1] + FLEX_CLR, 0)
    z0, z1, w = Z_LEDGE - 0.01, Z_SPLIT + 1, RING_W
    band = _rrect(x0 - w, x1 + w, y0 - w, y1 + w, z0, z1, 1.0 + w)
    band = band.union(_rrect(fx0 - w, fx1 + w, fy0 - w, y0, z0, z1, 1.0))
    for rx0, rx1, ry1 in top_reliefs():
        band = band.union(_rrect(rx0 - w, rx1 + w, y1 - 1.0, ry1 + w, z0, z1, 1.0))
    return bz.intersect(band)


def build():
    return {"bezel": bezel(), "back": back()}


def standins():
    return {"glass": glass(), "panel": panel(), "pcb": pcb(), "flex": flex(), "tape": tape(),
            "lead_power": lead("J9 POWER"), "lead_i2c": lead("H1 I2C")}
