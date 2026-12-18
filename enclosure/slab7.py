"""7-inch slab: bezel + back cover for the Waveshare ESP32-S3-Touch-LCD-7B (board7b.py), on the unchanged plinth.

It is built in the 4.3-inch slab's board frame (slab.py / board.py: x along the slab seen from the BACK, y up the slab,
z toward the back, z = 0 at the old PCB's back face), so plinth.to_desk() places it, and everything the plinth is cut
for comes straight from slab.py: the tongue (size, the two M3 inserts, the cable channel), the slab's back face
(slab.Z_BO) and the strip of slab that sinks into the plinth top (slab.OY0, z from slab.Z_F to slab.Z_BO). The plinth
is not changed.

Layout, seen from the back (as board7b.py):
- Bezel: a solid frame FRAME wide round the cover glass, with a GLASS_LIP_T lip in front of the glass's black border
  (the opening is the visible area less OPEN_MARGIN a side) and a close-fit pocket for the glass behind it. The glass
  goes in face down; the LCD panel and the PCB on its back stand up out of the pocket. Six M3 heat-set inserts in the
  frame (two per side, one top, one bottom) take the back cover's screws.
- Back cover: back plate + walls, with a lap joint to the bezel at Z_SPLIT. Four clamp fingers reach forward past the
  LCD panel's sides and press the glass's overhang (the 12-15 mm the glass sticks out past the panel at each side)
  into the bezel lip through a strip of foam tape: the glass is held from behind with no screw on the board, and the
  foam takes up the glass's thickness tolerance. The tongue hangs below it, the same as slab.py's.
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
COMP_CLR = 0.5                        # tallest part on the PCB -> back plate
GLASS_LIP_T = 0.8                     # lip in front of the glass's border, as on the 4.3-inch bezel
Z_GLASS = Z_BI - COMP_CLR - d.DEPTH   # glass front face (-12.5 for DEPTH 17)
Z_GLASS_BACK = Z_GLASS + d.GLASS_T
Z_PANEL = Z_GLASS + d.PANEL_Z         # panel back
Z_F = Z_GLASS - GLASS_LIP_T           # bezel front face (-13.3)
SLAB_T = Z_BO - Z_F
# bezel / back cover split, and the lap joint (as slab.py): the bezel's outer LIP_T continues to Z_SPLIT + LIP_H. -3.0
# leaves room for each insert (6.5) and its tip relief (2.5) in the bezel frame with >= 1 mm in front of it.
Z_SPLIT = -3.0
LIP_T, LIP_H, LIP_CLR = s.LIP_T, s.LIP_H, s.LIP_CLR
Z_LAP = Z_SPLIT + LIP_H

# --- outline ---
GLASS_CLR = 0.25                      # glass in its pocket, each side
PW2 = d.GLASS_W / 2 + GLASS_CLR       # pocket half sizes (96.73 x 55.63)
PH2 = d.GLASS_H / 2 + GLASS_CLR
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
OX0, OX1 = GX - OW / 2, GX + OW / 2
# foot: the strip of the old slab's bottom edge that sinks into the plinth top's cut, y slab.OY0 .. OYB, z slab.Z_F ..
# Z_BO. It is the joint's seat band (joint.py): since the parts family (2026-12-17) it runs the whole flat bottom edge,
# corner to corner, as the 4.3-inch slab's bottom edge does, so it fills the cut on every plinth up to
# joint.PLINTH_W_MAX wide (it was the 108 plinth's width + 2 each side, which left gaps on the 116 full plinth). The
# lower front edge is chamfered 45 degrees so it prints without support (bezel face down).
FOOT_X0, FOOT_X1 = OX0 + CORNER_R, OX1 - CORNER_R          # 183.1 long
FOOT_R = 1.5

# --- opening: the visible area less OPEN_MARGIN a side (the lip hides the black border; the active area is ~0.35
# inside the visible area, so the picture isn't clipped) ---
OPEN_MARGIN, OPEN_BEVEL, OPEN_R = 0.2, 0.6, 0.9
OPEN_W, OPEN_H = d.VIS_W - 2 * OPEN_MARGIN, d.VIS_H - 2 * OPEN_MARGIN
OPEN_CX, OPEN_CY = GX, GCY + d.VIS_DY

# --- back cover screws: M3 x 16 button head from the back into heat-set inserts in the bezel frame ---
SCREW_L = 16.0
INS_C = FRAME / 2                                     # insert / screw centre, out from the pocket edge
SIDE_SCREW_DY = 38.0
SCREWS = [(PX0 - INS_C, GCY - SIDE_SCREW_DY), (PX0 - INS_C, GCY + SIDE_SCREW_DY),
          (PX1 + INS_C, GCY - SIDE_SCREW_DY), (PX1 + INS_C, GCY + SIDE_SCREW_DY),
          (GX, PY1 + INS_C), (GX, PY0 - INS_C)]
HEAD_SEAT = Z_BO - hw.BH_CBORE_H      # head counterbore floor

# --- clamp fingers on the back cover, pressing the glass overhang through foam tape ---
FOAM_T, FOAM_SQUEEZE = 1.0, 0.4       # 1 mm foam tape (EVA / closed-cell), squeezed 0.4
FINGER_PANEL_CLR, FINGER_EDGE_IN = 1.0, 0.6
FINGER_DY = 36.0                      # +- from the glass centre, toward the ends of the side overhangs
FINGER_H = 12.0                       # along y
Z_FINGER = Z_GLASS_BACK + FOAM_T - FOAM_SQUEEZE        # finger tip (the foam's back face)


def finger_x(side):
    """x span (from the glass centre) of the fingers on one side (-1 left, +1 right, seen from the back): over the
    glass's overhang, between the panel's edge and the glass's edge. The panel is off centre, so the sides differ."""
    if side > 0:
        return (d.PANEL_X[1] + FINGER_PANEL_CLR, d.GLASS_W / 2 - FINGER_EDGE_IN)
    return (-d.GLASS_W / 2 + FINGER_EDGE_IN, d.PANEL_X[0] - FINGER_PANEL_CLR)


def fingers():
    """(x0, x1, y0, y1) of each finger, in this (old board) frame."""
    out = []
    for sx in (-1, 1):
        fx0, fx1 = finger_x(sx)
        for sy in (-1, 1):
            fy = GCY + sy * FINGER_DY
            out.append((GX + fx0, GX + fx1, fy - FINGER_H / 2, fy + FINGER_H / 2))
    return out


# --- antenna: the back plate is thinned over the ESP32's antenna, and no screw or insert comes near it ---
ANT_PLATE = 1.2
ANT_MARGIN = 4.0
ANT_KEEP = 25.0                       # no screw or insert within this of the antenna

# --- service opening in the back plate behind the 7B's "UART1" USB-C (logs and USB flashing; it is safe to plug a
# computer in there with J9 powered, see docs/boards.md): a right-angle USB-C plug goes in through it, drops to the
# port's level beside the PCB and slides sideways into the port. USB-C is reversible, so an angled plug of either hand
# turns its cable toward the back.
SERVICE_PORT = True
SERVICE_X = (d.PCB_X1 + 0.5, d.PCB_X1 + 24.5)          # from the glass centre: right of the PCB's right edge
SERVICE_H = 13.0                                        # along y, centred on the port
SERVICE_R = 4.0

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
    return _rrect(PX0, PX1, PY0, PY1, z0, z1, 0.5)


def _channel(z0, z1):
    return _box(s.CHAN_X0, s.CHAN_X1, s.OY0 - 1.0, PY0 + 0.5, z0, z1)


def bezel():
    outer = _outline(Z_F, Z_SPLIT)
    outer = s._soft_edge(outer, "<Z", FRONT_R)
    lip = _outline(Z_SPLIT, Z_LAP)
    if SEAM_CH:
        lip = lip.faces(">Z").edges().chamfer(SEAM_CH)
    lip = lip.cut(_outline(Z_SPLIT - 1, Z_LAP + 1, inset=LIP_T))
    sh = outer.union(lip)
    # foot, the bezel's share of it (z slab.Z_F .. Z_LAP), its lower front edge chamfered 45 degrees
    foot = _foot(s.Z_F, Z_LAP)
    ch = (cq.Workplane("YZ").polyline([(s.OY0 - 1, s.Z_F - 1), (OYB, s.Z_F - 1), (OYB, s.Z_F), (s.OY0, s.Z_F + STEP),
                                       (s.OY0 - 1, s.Z_F + STEP)]).close()
          .extrude(OW + 10).translate((OX0 - 5, 0, 0)))
    sh = sh.union(foot.cut(ch))
    # the cavity: glass pocket from the glass front back through the split
    sh = sh.cut(_pocket(Z_GLASS, Z_LAP + 1))
    # opening through the lip, bevelled at the front
    win = (cq.Workplane("XY").workplane(offset=Z_F - 1).center(OPEN_CX, OPEN_CY)
           .rect(OPEN_W, OPEN_H).extrude(GLASS_LIP_T + 2).edges("|Z").fillet(OPEN_R))
    sh = sh.cut(win)
    sh = sh.faces("<Z").edges(cq.selectors.BoxSelector(
        (OPEN_CX - OPEN_W / 2 - 0.1, OPEN_CY - OPEN_H / 2 - 0.1, Z_F - 0.1),
        (OPEN_CX + OPEN_W / 2 + 0.1, OPEN_CY + OPEN_H / 2 + 0.1, Z_F + 0.1))).chamfer(OPEN_BEVEL)
    # heat-set inserts for the back cover screws, from the split face, with a tip relief beyond
    for x, y in SCREWS:
        sh = sh.cut(_cyl(x, y, hw.INSERT_HOLE_D, Z_SPLIT - hw.INSERT_HOLE_L, Z_SPLIT + 0.01))
        sh = sh.cut(_cyl(x, y, hw.TIP_RELIEF_D, Z_SPLIT - hw.INSERT_HOLE_L - hw.TIP_RELIEF_L, Z_SPLIT))
    # cable channel notch through the bottom wall and the foot, open through the lip so the leads lay in from the back
    # (the back cover's wall closes it from behind, as on slab.py)
    sh = sh.cut(_channel(s.CHAN_Z0, Z_LAP + 1.0))
    return sh


def back():
    full = _outline(Z_LAP, Z_BO)
    full = s._soft_edge(full, ">Z", BACK_R)
    if SEAM_CH:
        full = full.faces("<Z").edges().chamfer(SEAM_CH)
    low = _outline(Z_SPLIT, Z_LAP + 0.01, inset=LIP_T + LIP_CLR)
    sh = full.union(low)
    # the back cover's share of the foot (z Z_LAP .. Z_BO)
    sh = sh.union(_foot(Z_LAP, Z_BO))
    sh = sh.cut(_pocket(Z_SPLIT - 1, Z_BI))
    # thin the back plate over the antenna (from inside)
    ax0, ax1 = to_board(d.ANT_X[0], 0)[0] - ANT_MARGIN, to_board(d.ANT_X[1], 0)[0] + ANT_MARGIN
    ay0, ay1 = to_board(0, d.ANT_Y[0])[1] - ANT_MARGIN, min(to_board(0, d.ANT_Y[1])[1] + ANT_MARGIN, PY1)
    sh = sh.cut(_box(ax0, ax1, ay0, ay1, Z_BI - 0.1, Z_BO - ANT_PLATE))
    if SERVICE_PORT:
        sx0, sx1 = to_board(SERVICE_X[0], 0)[0], to_board(SERVICE_X[1], 0)[0]
        sy = to_board(0, sum(d.USB_Y["UART1"]) / 2)[1]
        sh = sh.cut(_rrect(sx0, sx1, sy - SERVICE_H / 2, sy + SERVICE_H / 2, Z_BI - 1.0, Z_BO + 1.0, SERVICE_R))
    # clamp fingers: from the back plate forward to the foam on the glass overhang
    for fx0, fx1, fy0, fy1 in fingers():
        sh = sh.union(_box(fx0, fx1, fy0, fy1, Z_FINGER, Z_BI + 0.01).edges("|Z").fillet(1.0))
    # screws: clearance holes through the wall, button heads in counterbores in the back face
    for x, y in SCREWS:
        sh = sh.cut(_cyl(x, y, hw.M3_CLR_D, Z_SPLIT - 0.1, Z_BO + 0.1))
        sh = sh.cut(_cyl(x, y, hw.BH_CBORE_D, HEAD_SEAT, Z_BO + 0.1))
    # tongue, as slab.py's (the plinth's slot is cut for it): 0.2 below the bezel's foot, joined to the back cover above
    # the lap joint
    t = _box(s.TONGUE_X0, s.TONGUE_X1, s.TONGUE_Y0, s.TONGUE_Y1 - s.TONGUE_GAP, s.TONGUE_Z0, s.TONGUE_Z1)
    t = t.edges("|Y").fillet(1.0)
    t = t.union(_box(s.TONGUE_X0, s.TONGUE_X1, s.TONGUE_Y1 - s.TONGUE_GAP - 0.01, s.TONGUE_Y1 + 0.5, Z_LAP + 0.01,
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
    return _box(x0, x0 + d.GLASS_W, y0, y0 + d.GLASS_H, z0, z0 + d.GLASS_T)


def panel():
    x0, y0, _ = to_board(d.PANEL_X[0], d.PANEL_Y[0])
    x1, y1, _ = to_board(d.PANEL_X[1], d.PANEL_Y[1])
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
    return blk.union(_box(hx0, hx1, hy0, hy1, Z_GLASS + d.PCB_Z_BACK, Z_GLASS + d.HDR_Z))


def foam():
    out = None
    for fx0, fx1, fy0, fy1 in fingers():
        f = _box(fx0, fx1, fy0, fy1, Z_GLASS_BACK, Z_FINGER)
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


def build():
    return {"bezel": bezel(), "back": back()}


def standins():
    return {"glass": glass(), "panel": panel(), "pcb": pcb(), "flex": flex(), "foam": foam(),
            "lead_power": lead("J9 POWER"), "lead_i2c": lead("H1 I2C")}
