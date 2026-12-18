"""The full plinth of the parts family (docs/parts-family.md): the medium (voice) plinth with a Seeed reSpeaker Flex
XVF3800 Linear-4 + XIAO in place of the ReSpeaker Lite (fit study 2026-12-17, full plinth from phase 2). NOT TO BE
PRINTED until the Flex's photo-estimated sizes (respeaker_flex.py, marked [PHOTO] / estimate) are measured on the
real board and the echo bench test passes. Part data and sources are in respeaker_flex.py. Desk frame as in plinth.py (X right
seen from the front, Y back, Z up). Built on plinth.py and plinth_voice.py; the plain and the Lite voice plinth are
untouched (this module only changes plinth.py's globals inside flex()).

What it shows, and what had to change from the Lite voice plinth (plinth_voice.py):
- Width 116 (was 108): the mic strip is 110 long and lies across the front face, logo (port) side against the front
  wall, so the inside must be 111 across. The slab (150.65) still overhangs both ends.
- Height 40.0 (was 39.2): the core board (70.5 x 52.2) lies flat over the speaker, parts up, under the top. 0.9 of
  air between the speaker's back and the board's solder tails, then PCB, then the tallest part (the 12 V terminal
  block, an estimate: 8.5) and 1.2 to the ceiling, then a 1.6 top.
- Mic strip: 4 mics 33 apart behind 4 x d2.0 holes in the front face, at Z 29 (the Lite's were at 20.2), above the
  light sensor. A 0.6 TPU gasket with 4 holes between strip and wall; two printed pins through its M3 holes. It goes
  in from below (body upside down) along a band open to the rebate, so it must go in before the light sensor; the
  sensor sits 2.6 further back than before so its guides stay out of that band. The pins engage the strip's holes
  only 0.6 (PIN_IN), so the strip slides in over its own parts; a relief behind its FPC connector lets that pass, and
  two keeper fingers on the base press the strip against the gasket when the base goes on.
- Core board: XIAO end at the left wall (its USB-C in a port there, Z 31), FPC edge forward, jack / XMOS USB-C edge
  in pockets in the back wall. Four M3 screws up into heat-set inserts in bosses hanging from the top.
- FPC: from the strip's connector (bottom edge, centre) down the band, back through a channel under the slot, up in
  front of the board to its connector. About 9 cm of the 20 cm cable is used; the rest folds under the board.
- Speaker: same part, same height, moved 26.85 right (centre X 30) so the cable riser and the board's left part
  have room; the body's underside still clamps most of its back (X > 17.7).
- Mute switch: moved to X -8 on the back face (the speaker now sits where it was). It goes to a free XIAO pad
  (D0 / D2 / D3 next to the XIAO are free on the Flex).
"""
import contextlib
import math

import cadquery as cq

import hardware as hw
import plinth as pl
import plinth_voice as v
import respeaker_flex as fx

P_W = 116.0
P_H = 40.0
TOP_SKIN = 1.6
Z_CEIL = P_H - TOP_SKIN                      # 38.4
WALL = 2.5                                   # side and back walls round the rooms
X_IN = P_W / 2 - WALL                        # 55.5
Y_BACK_IN = pl.P_D1 - WALL                   # 55.5

# --- mic strip, across the front face ---
FRONT_T = 2.0
Y_FRONT_IN = pl.P_D0 + FRONT_T               # -33.0
GASKET_T = 0.6
Y_STRIP = Y_FRONT_IN + GASKET_T              # -32.4: the strip's port face
STRIP_ZC = 29.0                              # strip centre height (mics)
STRIP_CLR = 0.4
BAND_Y1 = Y_STRIP + fx.STRIP_T + fx.STRIP_FPC[2] + STRIP_CLR     # -28.5: back of the strip's insertion band
MIC_HOLE_D = 2.0
PIN_D = 3.0
# How the strip goes in and stays (2026-12-17, the full plinth's build): body upside down, gasket on the front wall
# over the pins, the strip slides along the band (Z) STRIP_SLIDE behind the pins' tips, then forward onto them. The
# pins only locate it (they reach PIN_IN into its 3.3 holes); two keeper fingers standing on the base come up behind
# it as the base goes on and hold it against the gasket, as the base holds the light sensor. No screws.
PIN_IN = 0.6                                 # pin engagement in the strip's holes
PIN_TIP = Y_FRONT_IN + GASKET_T + PIN_IN     # -31.8
STRIP_SLIDE = PIN_IN + 0.2                   # the strip's offset back from its seat while it slides in
SLIDE_RELIEF_CLR = 0.2
KEEPER_W = 6.0                               # finger width (X), centred on the strip's holes (bare PCB there)
KEEPER_SQUEEZE = 0.1                         # finger front face past the strip's back face (into the gasket)
KEEPER_CLR = 0.2                             # finger -> band's back wall

# --- core board, flat over the speaker, parts up; core frame turned 180 about Z ---
CORE_XC = -18.55                             # XIAO end at the left wall: its USB-C mouth 0.2 inside it
CORE_YC = 28.5                               # FPC edge at Y 2.4, jack edge at 54.6 (jack and USB-C into the back wall)
SPK_GAP = 0.9                                # speaker's back -> lowest solder tail
CORE_Z0 = v.Z_SPK_TOP + SPK_GAP - fx.core_bottom()   # 27.2: PCB bottom
BOSS_D = 7.0

# --- speaker: plinth_voice's, moved right ---
SPK_X, SPK_Y = 30.0, v.SPK_Y

# --- FPC route (x0, x1, y0, y1, z0, z1) ---
FPC_CHAN = (-8.0, 6.0, -29.0, -5.5, 14.0, 17.5)      # under the slot, between the tongue screws
FPC_RISER = (-28.0, 6.0, -6.0, None, 14.0, None)     # in front of the board, up into its room (y1, z1 filled in)

# --- mute switch, moved ---
SW_X = -8.0

# --- light sensor: the voice corner, 4 further out (the plinth is 8 wider), 2.6 further back ---
SENS_X = v.SENS_X - (P_W - pl.P_W) / 2
SENS_GAP = 5.2

BASE_SCREWS = [(52.0, -17.0), (50.0, 52.0), (-52.0, 2.0), (-52.0, 30.0), (-51.5, 51.0), (-16.0, -14.0),
               (-20.0, 52.0)]

_box, _zcyl = pl._box, pl._zcyl


@contextlib.contextmanager
def flex():
    """Switch plinth.py to the full plinth: width, height, no ballast, base screws, sensor corner and depth."""
    assert pl.SIDE == -1 and pl.REAR_EXIT == "port"
    saved = (pl.P_W, pl.P_H, pl.BALLAST, pl.BASE_SCREWS, pl.SENS_X, pl.SENS_WIN_X, pl.SENS_GAP, pl.LEAD_IN,
             pl.ACCESS_HOLES)
    pl.P_W = P_W
    pl.set_height(P_H)
    pl.BALLAST, pl.BASE_SCREWS = False, list(BASE_SCREWS)
    pl.SENS_X, pl.SENS_WIN_X, pl.SENS_GAP = SENS_X, SENS_X + pl.SENS_ELEM_DX, SENS_GAP
    pl.LEAD_IN, pl.ACCESS_HOLES = v.LEAD_IN, v.ACCESS_HOLES
    try:
        yield
    finally:
        pl.P_W = saved[0]
        pl.set_height(saved[1])
        (pl.BALLAST, pl.BASE_SCREWS, pl.SENS_X, pl.SENS_WIN_X, pl.SENS_GAP, pl.LEAD_IN,
         pl.ACCESS_HOLES) = saved[2:]


# --- placing the boards ---
def strip_to_desk(wp):
    """Strip frame -> desk: port side forward (-Y), parts side back, FPC edge down, at the front wall."""
    return (wp.rotate((0, 0, 0), (0, 1, 0), 180).rotate((0, 0, 0), (1, 0, 0), 90)
            .translate((0, Y_STRIP, STRIP_ZC)))


def core_to_desk(wp):
    return wp.rotate((0, 0, 0), (0, 0, 1), 180).translate((CORE_XC, CORE_YC, CORE_Z0))


def core_pt(x, y, z):
    """A core-frame point in the desk frame."""
    return CORE_XC - x, CORE_YC - y, CORE_Z0 + z


def core_xy():
    """Desk X, Y ranges of the core PCB."""
    return ((CORE_XC - fx.CORE_L / 2, CORE_XC + fx.CORE_L / 2), (CORE_YC - fx.CORE_W / 2, CORE_YC + fx.CORE_W / 2))


def mic_xz():
    return [(x, STRIP_ZC) for x in fx.STRIP_MICS_X]


def strip():
    return {f"strip_{k}": strip_to_desk(p) for k, p in fx.strip_parts().items()}


def core():
    return {f"core_{k}": core_to_desk(p) for k, p in fx.core_parts().items()}


def spk_box(clr=0.0, z0=None, z1=None):
    w, h, _ = v.rs.SPK
    return _box(SPK_X - w / 2 - clr, SPK_X + w / 2 + clr, SPK_Y - h / 2 - clr, SPK_Y + h / 2 + clr,
                v.Z_CONE if z0 is None else z0, v.Z_SPK_TOP if z1 is None else z1)


def speaker():
    return {f"spk_{k}": p.translate((SPK_X, SPK_Y, v.Z_CONE)) for k, p in v.rs.speaker_parts().items()}


# --- body ---
def board_room():
    (x0, x1), (y0, y1) = core_xy()
    return (-X_IN, x1 + 1.0, v.CAV_Y0, Y_BACK_IN, v.Z_SPK_TOP, Z_CEIL)


def fpc_riser():
    x0, x1, y0, _, z0, _ = FPC_RISER
    (_, _), (cy0, _) = core_xy()
    return (x0, x1, y0, cy0 + 0.01, z0, CORE_Z0 + 0.01)


def cavity():
    """Speaker room (behind the slot, up to the speaker's back), board room over it on the left, the strip's band and
    the FPC's route, less the plastic kept round the base inserts and the rear socket."""
    c = _box(-X_IN, X_IN, v.CAV_Y0, Y_BACK_IN, pl.Z_CAV, v.Z_SPK_TOP)
    c = c.union(spk_box(0.5, pl.Z_CAV, v.Z_SPK_TOP).intersect(_box(-X_IN, X_IN, v.CAV_Y0_SPK, Y_BACK_IN, -1, 99)))
    tip = SPK_Y - v.rs.SPK_EAR_SPAN / 2                      # the front ear, under the slot's back wall
    c = c.union(_box(SPK_X - v.rs.SPK_EAR_W / 2 - 1.0, SPK_X + v.rs.SPK_EAR_W / 2 + 1.0, tip - 0.8,
                     v.CAV_Y0_SPK + 0.01, pl.Z_CAV, v.Z_CONE + v.rs.SPK_EAR_Z[1] + 0.2))
    c = c.union(_box(*board_room()))
    c = c.union(_box(-X_IN, X_IN, Y_FRONT_IN, BAND_Y1, pl.Z_CAV, STRIP_ZC + fx.STRIP_W / 2 + 1.0))
    c = c.union(_box(*FPC_CHAN)).union(_box(*fpc_riser()))
    for x, y in BASE_SCREWS:
        c = c.cut(_zcyl(x, y, 2 * v.KEEP_R, pl.Z_CAV - 1, v.KEEP_Z1))
    x0, x1, y0, z1 = v.PORT_KEEP
    return c.cut(_box(x0, x1, y0, pl.P_D1, pl.Z_CAV - 1, z1))


def bosses():
    """Four bosses from the top down to the core board's top face, each with an M3 heat-set insert from below."""
    out = None
    z0 = CORE_Z0 + fx.CORE_T
    for hx, hy in fx.CORE_HOLES:
        x, y, _ = core_pt(hx, hy, 0)
        b = _zcyl(x, y, BOSS_D, z0, Z_CEIL + 0.01)
        b = b.cut(_zcyl(x, y, hw.PLINTH_INSERT_HOLE_D, z0 - 0.01, z0 + hw.PLINTH_INSERT_HOLE_L))
        b = b.cut(_zcyl(x, y, hw.TIP_RELIEF_D, z0, z0 + hw.PLINTH_INSERT_HOLE_L + hw.TIP_RELIEF_L))
        out = b if out is None else out.union(b)
    return out


def port_cut(face, yc, zc, w, h, depth, r=1.5):
    """A rounded opening (w across, h tall) through a wall: face 'left' (X = -P_W/2) or 'back' (Y = P_D1)."""
    if face == "left":
        return (cq.Workplane("YZ").workplane(offset=-P_W / 2 - 1).center(yc, zc).rect(w, h).extrude(depth + 1)
                .edges("|X").fillet(r))
    return (cq.Workplane("XZ").workplane(offset=-(pl.P_D1 + 1)).center(yc, zc).rect(w, h).extrude(depth + 1)
            .edges("|Y").fillet(r))


def slide_relief():
    """Room behind the strip's FPC connector along the band while the strip slides in, offset STRIP_SLIDE back."""
    (fx0, fx1), _, fh = fx.STRIP_FPC
    xs = sorted((-fx0, -fx1))
    c = SLIDE_RELIEF_CLR
    y1 = Y_STRIP + STRIP_SLIDE + fx.STRIP_T + fh + c
    return _box(xs[0] - 0.5, xs[1] + 0.5, BAND_Y1 - 0.01, y1, pl.Z_CAV, STRIP_ZC + fx.STRIP_W / 2 + 1.0)


def keepers():
    """The two keeper fingers on the base (desk frame): behind the strip at its holes, from the base's top face up to
    0.5 under the strip's top edge."""
    out = None
    y0 = Y_STRIP + fx.STRIP_T - KEEPER_SQUEEZE
    for x in fx.STRIP_HOLES_X:
        k = _box(x - KEEPER_W / 2, x + KEEPER_W / 2, y0, BAND_Y1 - KEEPER_CLR, pl.BASE_T - 0.01,
                 STRIP_ZC + fx.STRIP_W / 2 - 0.5)
        out = k if out is None else out.union(k)
    return out


def xiao_mouth():
    return core_pt(*fx.xiao_usb_centre())


def body():
    """The full plinth body (call inside flex())."""
    p = pl.body().cut(cavity())
    # the strip's band runs through the front rim: notch it (the base's tab fills it)
    r = pl.rebate()
    p = p.cut(_box(-X_IN, X_IN, Y_FRONT_IN, r[2] + 0.01, -1, pl.BASE_T))
    # mic holes and the strip's locating pins
    for x, z in mic_xz():
        p = p.cut(v._ycyl(x, z, MIC_HOLE_D, pl.P_D0 - 1, Y_FRONT_IN + 1))
    for x in fx.STRIP_HOLES_X:
        p = p.union(v._ycyl(x, STRIP_ZC, PIN_D, Y_FRONT_IN - 0.01, PIN_TIP))
    # the strip slides in STRIP_SLIDE behind its seat: room behind its FPC connector (the only part that then reaches
    # past the band)
    p = p.cut(slide_relief())
    p = p.union(bosses())
    # the XIAO's USB-C through the left wall
    _, yc, zc = xiao_mouth()
    p = p.cut(port_cut("left", yc, zc, v.XIAO_PORT[0], v.XIAO_PORT[1], P_W / 2 - X_IN + 0.5))
    # back wall: pockets for the jack and the XMOS USB-C that overhang the board's back edge (0.3 round them)
    for k in ("jack", "usb"):
        x0, x1, y0, y1, z0, z1 = fx.CORE_PARTS[k]
        (ax, ay, az), (bx, by, bz) = core_pt(x0, y0, z0), core_pt(x1, y1, z1)
        p = p.cut(_box(min(ax, bx) - 0.3, max(ax, bx) + 0.3, Y_BACK_IN - 0.01, max(ay, by) + 0.3,
                       az - 0.3, bz + 0.3))
    # mute switch, moved
    p = p.cut(v._ycyl(SW_X, v.SW_Z, v.SW_HOLE_D, v.CAV_Y1 - 1, pl.P_D1 + 1))
    w = v.SW_BODY[0] / 2 + v.SW_CLR
    t, d = v.SW_RIB
    for x0, x1 in ((SW_X - w - t, SW_X - w), (SW_X + w, SW_X + w + t)):
        p = p.union(_box(x0, x1, v.CAV_Y1 - d, v.CAV_Y1 + 0.01, pl.BASE_T, v.Z_SPK_TOP + 0.01))
    return p


def base():
    """The full plinth base (call inside flex()): the plain base, the speaker's recess and grille moved, and a tab
    that fills the front rim's notch."""
    b = pl.base()
    b = b.cut(spk_box(v.SPK_CLR, v.SPK_FLOOR, pl.BASE_T + 1))
    g = None
    for x, y in v.grille_xy():
        h = _zcyl(x - v.SPK_X + SPK_X, y - v.SPK_Y + SPK_Y, v.GRILLE_HOLE, -1, v.SPK_FLOOR + 0.5)
        g = h if g is None else g.union(h)
    b = b.cut(g)
    r = pl.rebate()
    c = pl.BASE_CLR
    b = b.union(_box(-X_IN + c, X_IN - c, Y_FRONT_IN + c, r[2] + c + 0.5, 0, pl.BASE_T))
    return b.union(keepers())


def mute_switch():
    return v.mute_switch().translate((SW_X - v.SW_X, 0, 0))


def gasket():
    """The strip's TPU gasket, squeezed: 0.6 thick, the strip's outline, a 3.0 hole at each mic and pin."""
    g = _box(-fx.STRIP_L / 2, fx.STRIP_L / 2, Y_FRONT_IN, Y_STRIP, STRIP_ZC - fx.STRIP_W / 2,
             STRIP_ZC + fx.STRIP_W / 2)
    for x in list(fx.STRIP_MICS_X) + list(fx.STRIP_HOLES_X):
        g = g.cut(v._ycyl(x, STRIP_ZC, 3.0 if x in fx.STRIP_MICS_X else PIN_D + 0.2, Y_FRONT_IN - 1, Y_STRIP + 1))
    return g


def fpc():
    """The FPC as a 12.5-wide, 0.3-thick ribbon, drawn as three straight runs: down from the strip's connector,
    back through the channel, up in front of the board to its connector (bends drawn square)."""
    w, t = 12.5, 0.3
    (fx0, fx1), (fy0, _), fh = fx.STRIP_FPC
    xs = sorted((-fx0, -fx1))                                   # the strip is turned 180 about Y
    xc = (xs[0] + xs[1]) / 2
    yr = Y_STRIP + fx.STRIP_T + fh / 2                          # mid-height of the strip's connector
    zc0 = STRIP_ZC + fy0                                        # its mouth (the strip's bottom edge)
    zch = (FPC_CHAN[4] + FPC_CHAN[5]) / 2
    yu = (v.CAV_Y0 + core_xy()[1][0]) / 2                      # the riser, between the slot's wall and the board
    down = _box(xc - w / 2, xc + w / 2, yr - t / 2, yr + t / 2, zch, zc0)
    back = _box(xc - w / 2, xc + w / 2, yr, yu, zch - t / 2, zch + t / 2)
    cx = CORE_XC                                                # the board's connector, centred on its x
    left = _box(cx - w / 2, xc + w / 2, yu - t / 2, yu + t / 2, zch, zch + 3.0)
    zc1 = CORE_Z0 + fx.CORE_T + 1.2
    up = _box(cx - w / 2, cx + w / 2, yu - t / 2, yu + t / 2, zch, zc1)
    (_, _), (cy0, _) = core_xy()
    into = _box(cx - w / 2, cx + w / 2, yu, cy0 + 3.0, zc1 - t / 2, zc1 + t / 2)
    return down.union(back).union(left).union(up).union(into)


def fpc_length():
    """Approximate length of the drawn route, mm."""
    (fx0, fx1), (fy0, _), fh = fx.STRIP_FPC
    zch = (FPC_CHAN[4] + FPC_CHAN[5]) / 2
    zc1 = CORE_Z0 + fx.CORE_T + 1.2
    xc = -(fx0 + fx1) / 2
    yr = Y_STRIP + fx.STRIP_T + fh / 2
    (_, _), (cy0, _) = core_xy()
    yu = (v.CAV_Y0 + cy0) / 2
    return (STRIP_ZC + fy0 - zch) + (yu - yr) + abs(xc - CORE_XC) + (zc1 - zch) + (cy0 + 3.0 - yu)


def build():
    with flex():
        return {"plinth": body(), "base": base()}


def standins():
    """Every non-printed part in place (desk frame)."""
    with flex():
        out = {}
        out.update(strip())
        out.update(core())
        out.update(speaker())
        out["gasket"] = gasket()
        out["fpc"] = fpc()
        out["mute_switch"] = mute_switch()
        out["sensor"] = pl.sensor_board_box()
        out["port"] = pl.port_box()
        out["feet"] = v.tpu_feet_desk()
        ins = scr = None
        for x, y in BASE_SCREWS:
            i_ = _zcyl(x, y, hw.PLINTH_INSERT_OD, pl.BASE_T, pl.BASE_T + hw.PLINTH_INSERT_LEN)
            s_ = _zcyl(x, y, hw.BH_HEAD_D, pl.BS_CBORE_H - hw.BH_HEAD_H, pl.BS_CBORE_H).union(
                _zcyl(x, y, 3.0, pl.BS_CBORE_H, pl.BS_CBORE_H + pl.BS_L))
            ins = i_ if ins is None else ins.union(i_)
            scr = s_ if scr is None else scr.union(s_)
        z0 = CORE_Z0 + fx.CORE_T
        for hx, hy in fx.CORE_HOLES:            # board inserts, and M3 x 8 button heads up through the board
            x, y, _ = core_pt(hx, hy, 0)
            ins = ins.union(_zcyl(x, y, hw.PLINTH_INSERT_OD, z0, z0 + hw.PLINTH_INSERT_LEN))
            scr = scr.union(_zcyl(x, y, hw.BH_HEAD_D, CORE_Z0 - hw.BH_HEAD_H, CORE_Z0)).union(
                _zcyl(x, y, 3.0, CORE_Z0, CORE_Z0 + 8.0))
        out["inserts"], out["screws"] = ins, scr
    return out


def slab_desk():
    import slab as s
    with flex():
        sl = s.build()
        return {"bezel": pl.to_desk(sl["bezel"]), "back": pl.to_desk(sl["back"])}


def export(out_dir="out/flex"):
    import os
    os.makedirs(os.path.join(out_dir, "standins"), exist_ok=True)
    for name, part in build().items():
        cq.exporters.export(part, os.path.join(out_dir, f"flex_{name}.stl"), tolerance=0.05, angularTolerance=0.1)
    for name, part in {**slab_desk(), **standins()}.items():
        cq.exporters.export(part, os.path.join(out_dir, "standins", name + ".stl"), tolerance=0.05,
                            angularTolerance=0.1)
