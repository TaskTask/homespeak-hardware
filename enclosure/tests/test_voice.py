"""Voice plinth (plinth_voice.py): the ReSpeaker Lite stands behind the front face with its mics sealed to holes in it,
the LEDs are sealed in, the board drops into its grooves past everything, the speaker is clamped over its grille, the
XIAO can be flashed from outside, every screw is reachable, and the plain plinth's checks still hold at the new
height with the sensor in its new corner."""
import math
import os
import sys

import cadquery as cq
import pytest

sys.path.insert(0, os.path.dirname(os.path.dirname(os.path.abspath(__file__))))
sys.path.insert(0, os.path.dirname(os.path.abspath(__file__)))
import board as b  # noqa: E402
import enclosure as e  # noqa: E402
import hardware as hw  # noqa: E402
import plinth as pl  # noqa: E402
import plinth_voice as v  # noqa: E402
import respeaker as rs  # noqa: E402
import slab as s  # noqa: E402
import test_assembly as ta  # noqa: E402
import test_plinth as tp  # noqa: E402


@pytest.fixture(scope="module")
def vx():
    """Everything in place, with plinth.py switched to the voice body for the whole module."""
    with v.voice():
        asm = e.assembly()
        asm["plinth"], asm["base"] = v.body(), v.base()
        inside_parts = v.board()
        inside_parts.update(v.speaker())
        inside_parts.update(v.foam())
        inside_parts.update(v.wires())
        inside_parts["mute_switch"] = v.mute_switch()
        yield asm, inside_parts


def vol(a, c):
    i = a.intersect(c)
    return i.val().Volume() if i.solids().size() else 0.0


def inside(part, p):
    return part.val().isInside(p if isinstance(p, cq.Vector) else cq.Vector(*p))


BOARD_PARTS = [n for n in rs.board_parts()]


def test_plain_plinth_untouched():
    # outside the voice context the plain plinth is as it was: 30 tall, ballast pockets, six base screws, sensor centred
    def plain_ok():
        return (pl.P_H == 30.0 and pl.BALLAST and len(pl.BASE_SCREWS) == 6 and pl.SENS_X == 0.0
                and pl.SENS_WIN_X == pl.SENS_ELEM_DX)
    assert plain_ok()
    t = math.radians(b.TILT)
    assert pl.SLAB_BACK == pytest.approx((0.0, -16.0 + 12.6 * math.cos(t), 27.0 - 12.6 * math.sin(t)))
    with v.voice():
        assert pl.P_H == v.P_H and not pl.BALLAST and pl.SENS_X == v.SENS_X
        with v.plain():
            assert plain_ok()
        assert pl.P_H == v.P_H
    assert plain_ok()


def test_size(vx):
    asm, _ = vx
    bb = asm["plinth"].val().BoundingBox()
    assert (bb.xlen, bb.ylen) == pytest.approx((pl.P_W, pl.P_D1 - pl.P_D0)) and bb.zlen == pytest.approx(v.P_H)
    assert asm["plinth"].solids().size() == 1 and asm["base"].solids().size() == 1
    # grown only by what the upright board needs: groove floor + board + clearance + skin over the top's groove
    assert v.P_H == pytest.approx(v.Z_BOARD0 + rs.PCB_W + v.TOP_GROOVE_CLR + v.TOP_SKIN)
    assert v.P_H <= 40.0 and v.TOP_SKIN >= 1.5 and v.P_H - v.Z_CEIL >= 2.4


def test_nothing_collides(vx):
    asm, parts = vx
    names = list(asm)
    for i, na in enumerate(names):
        for nc in names[i + 1:]:
            assert vol(asm[na], asm[nc]) < 0.01, (na, nc)
    others = dict(parts)
    others.update({"sensor": pl.sensor_board_box(), "port": pl.port_box()})
    for n, part in others.items():
        for na in names:
            assert vol(part, asm[na]) < 0.01, (n, na)
    # the board, the speaker, the wires, the sensor and the socket keep clear of each other (foam is meant to touch)
    board = None
    for n in BOARD_PARTS:
        board = parts[n] if board is None else board.union(parts[n])
    groups = {"board": board, "speaker": parts["speaker"], "sensor": others["sensor"], "port": others["port"],
              "wire_pwr": parts["wire_pwr"], "wire_spk": parts["wire_spk"], "wire_mute": parts["wire_mute"],
              "mute_switch": parts["mute_switch"]}
    gn = list(groups)
    for i, na in enumerate(gn):
        for nc in gn[i + 1:]:
            assert vol(groups[na], groups[nc]) < 0.01, (na, nc)


def test_board_upright_behind_front_face(vx):
    asm, parts = vx
    bb = parts["pcb"].val().BoundingBox()
    # mic side forward, standing, long axis across, mic face MIC_GAP behind the front wall
    assert bb.xlen == pytest.approx(rs.PCB_L, abs=0.01) and bb.zlen == pytest.approx(rs.PCB_W, abs=0.01)
    assert bb.ymin == pytest.approx(v.YM) and bb.ymax == pytest.approx(v.Y_PCB_B)
    assert v.YM - v.MIC_GAP == pytest.approx(pl.P_D0 + v.FRONT_T)
    for n in ("mic0", "mic1", "mute", "usr", "led"):
        assert parts[n].val().BoundingBox().ymax <= v.YM + 1e-6, n               # mic-side parts face forward
    for n in ("xiao", "usb", "jack", "spk_conn"):
        assert parts[n].val().BoundingBox().ymin >= v.Y_PCB_B - 1e-6, n          # the rest face back
    # all of it in front of the slot and the tongue
    for n in BOARD_PARTS:
        for sn in ("bezel", "back"):
            assert vol(parts[n], asm[sn]) < 0.01


def test_board_held(vx):
    asm, parts = vx
    body, base = asm["plinth"], asm["base"]
    x0, x1 = v.pcb_x()
    ym, yb = v.YM, v.Y_PCB_B
    for x in [x0 + 2 + k * (x1 - x0 - 4) / 8 for k in range(9)]:
        # top edge in the top's groove: captured TOP_CAPTURE, groove walls in front and behind, roof clear of the edge
        z = v.Z_CEIL + 0.3
        assert inside(body, (x, ym - v.GROOVE_CLR - 0.3, z)) and inside(body, (x, yb + v.GROOVE_CLR + 0.3, z))
        assert not inside(body, (x, (ym + yb) / 2, v.Z_GROOVE1 - 0.1))
        assert inside(body, (x, (ym + yb) / 2, v.Z_GROOVE1 + 0.1))
        # bottom edge in the base's groove, on its floor
        z = v.Z_BOARD0 + 0.3
        assert inside(base, (x, ym - v.GROOVE_CLR - 0.3, z)) and inside(base, (x, yb + v.GROOVE_CLR + 0.3, z))
        assert inside(base, (x, (ym + yb) / 2, v.Z_BOARD0 - 0.1))
    assert v.TOP_CAPTURE >= 0.5 and v.BASE_GROOVE >= 0.6 and v.GROOVE_CLR <= 0.2 and v.TOP_GROOVE_CLR <= 0.5
    # the grooves grip only the PCB's edge strips: nothing on either face within them
    for n in BOARD_PARTS:
        if n == "pcb":
            continue
        pb = parts[n].val().BoundingBox()
        assert pb.zmax <= v.Z_CEIL - 0.1 and pb.zmin >= pl.BASE_T + 0.1, n
    # end blocks locate it across, END_CLR off each end; the right one leaves the XIAO's USB-C free
    yc = (ym + yb) / 2
    _, _, zu = v.xiao_usb_mouth()
    for z in [pl.BASE_T + 1 + k * (v.Z_CEIL - pl.BASE_T - 2) / 10 for k in range(11)]:
        assert inside(body, (x0 - v.END_CLR - 0.4, yc, z))
        assert not inside(body, (x0 - v.END_CLR + 0.1, yc, z))
        if abs(z - zu) > v.XIAO_PORT[1] / 2 + 0.2:
            assert inside(body, (x1 + v.END_CLR + 0.4, yc, z))
        assert not inside(body, (x1 + v.END_CLR - 0.1, yc, z))


def test_board_drops_in(vx):
    # assembly: body upside down, the board lowered mic side forward into the top's groove. Every board part, swept
    # from where it sits down past the underside, clears the body (the foam rings just get brushed).
    asm, parts = vx
    body = asm["plinth"]
    for n in BOARD_PARTS:
        bb = parts[n].val().BoundingBox()
        sweep = pl._box(bb.xmin, bb.xmax, bb.ymin, bb.ymax, -1.0, bb.zmax)
        assert vol(sweep, body) < 0.01, n
    # the mics pass the collars with room to spare
    assert v.MIC_GAP - v.COLLAR_H - rs.MIC_BODY[2] >= 0.3
    # the TPU seal rings ride on the board: free, their lips pass the front wall (0.15+ clear) and touch nothing but
    # their own collar, whose chamfer lifts the lip as far as it is then squeezed
    walls = body
    for x, z in v.collar_xz():
        walls = walls.cut(v._ycyl(x, z, v.COLLAR_OD + 0.4, v.Y_FRONT_IN - 0.02, v.Y_FRONT_IN + v.COLLAR_H + 0.02))
    for x, z in v.collar_xz():
        r = v.seal_on_board(x, z, free=True)
        bb = r.val().BoundingBox()
        assert bb.ymin >= v.Y_FRONT_IN + 0.15
        assert vol(pl._box(bb.xmin, bb.xmax, bb.ymin, bb.ymax, -1.0, bb.zmax), walls) < 0.01, (x, z)
    squeeze = v.SEAL_H - v.FOAM_T
    assert 0.3 <= squeeze <= v.COLLAR_CH + 0.05


def test_tpu_parts(vx):
    # the soft parts are TPU 95A, printed flat with no supports: feet, seal rings, the speaker's gasket
    asm, parts = vx
    base = asm["base"]
    tp_ = v.tpu_parts()
    assert set(tp_) == set(v.TPU_NAMES.values())
    for n, p in tp_.items():
        bb = p.val().BoundingBox()
        assert bb.zmin == pytest.approx(0.0, abs=1e-6), n
    assert tp_[v.TPU_NAMES["feet"]].solids().size() == 4 and tp_[v.TPU_NAMES["seals"]].solids().size() == 3
    # no overhang past 45 degrees: the rings' lips lean in less than 1:1, the gasket's lip and the feet are straight
    w, ro0, ro1 = v.SEAL_LIP
    assert abs(ro0 - ro1) <= (v.SEAL_H - v.SEAL_BASE_T) and w >= 0.5 and ro1 - w > v.SEAL_R[0]
    # seal rings: round each mic and the LED pair, base ring clear of the mic body, lip on the collar's flat face
    mw, md, _ = rs.MIC_BODY
    assert v.SEAL_R[0] >= math.hypot(mw, md) / 2 + 0.6
    assert v.COLLAR_ID / 2 <= ro1 - w and ro1 <= v.COLLAR_OD / 2 - v.COLLAR_CH
    assert vol(parts["foam_mic"], asm["plinth"]) < 0.01
    # feet: 10-12 across, 5 tall (the speaker's gap: 4-6), pegs pressed into the base's recesses (0.2 interference),
    # clear of the base screws' heads
    d, h = v.TPU_FOOT
    assert 10.0 <= d <= 12.0 and 4.0 <= h <= 6.0 and h == pytest.approx(v.FEET_H)
    feet = v.tpu_feet_desk()
    pd, ph = v.TPU_PEG
    interference = math.pi * ((pd / 2) ** 2 - (pl.FOOT_D / 2) ** 2) * ph * 4
    assert vol(feet, base) == pytest.approx(interference, rel=0.05)
    assert feet.val().BoundingBox().zmin == pytest.approx(-h)
    for fx, fy in pl.feet():
        for sx, sy in v.BASE_SCREWS:
            assert math.hypot(fx - sx, fy - sy) >= d / 2 + hw.BH_HEAD_D / 2 + 0.5, (fx, fy, sx, sy)
    # gasket: the speaker's face, a lip outside the grille's holes; squeezed to the clamp's gap
    r, t, lh = v.GASKET_LIP
    assert r >= v.GRILLE_D / 2 + 1.0 and r + t <= min(rs.SPK[:2]) / 2 - 1.0
    assert v.GASKET_T + lh - v.SPK_FOAM >= 0.3


def test_mics_sealed_to_front_holes(vx):
    asm, parts = vx
    body = asm["plinth"]
    w, d, h = rs.MIC_BODY
    yf = v.Y_FRONT_IN
    for x, z in v.mic_xz():
        # open from the mic forward through the front face
        for y in (v.YM - h - 0.2, yf - 0.5, pl.P_D0 + 0.1):
            assert not inside(body, (x, y, z))
        # collar round the hole, foam ring between it and the PCB, both round the mic
        rc = (v.COLLAR_ID + v.COLLAR_OD) / 4
        for k in range(12):
            a = 2 * math.pi * k / 12
            assert inside(body, (x + rc * math.cos(a), yf + v.COLLAR_H / 2, z + rc * math.sin(a)))
        assert v.COLLAR_ID / 2 >= math.hypot(w, d) / 2 + 0.6
        # the hole looks forward, below the screen's bottom edge: nothing of the slab in front of it
        for k in range(1, 40):
            for n in ("bezel", "back"):
                assert not inside(asm[n], (x, pl.P_D0 - k * 2.0, z)), n
        assert z < pl.to_desk_pt((b.CX, s.OY0, s.Z_F)).z - 5.0
    (xa, za), (xb, zb) = v.mic_xz()
    assert abs(xa - xb) == pytest.approx(71.0, abs=0.01) and za == zb


def test_led_light_sealed(vx):
    asm, parts = vx
    body = asm["plinth"]
    x, z = v.led_xz()
    # both LEDs inside a collar + foam ring like the mics'; no window by default
    for lx, lz in (v.at(rs.LED_RGB), v.at(rs.LED_RED)):
        assert math.hypot(lx - x, lz - z) + 1.0 <= v.COLLAR_ID / 2
    rc = (v.COLLAR_ID + v.COLLAR_OD) / 4
    for k in range(12):
        a = 2 * math.pi * k / 12
        assert inside(body, (x + rc * math.cos(a), v.Y_FRONT_IN + v.COLLAR_H / 2, z + rc * math.sin(a)))
    assert v.LED_WINDOW == "none"
    assert inside(body, (x, pl.P_D0 + 1.0, z))
    # the LED's height stays inside the foam ring's thickness
    assert v.FOAM_T >= 1.2 + 0.3                       # the red LED is 1.2 tall
    # far from the sensor, and the sensor's pocket is walled off from the board room
    assert abs(x - pl.SENS_WIN_X) >= 40.0
    w = pl.SENS_BOARD[0]
    for zz in (pl.BASE_T + 1, pl.SENS_WIN_Z, pl.SENS_Z1 - 0.5):
        for yy in (pl.SENS_Y0 + 0.5, pl.SENS_Y0 + pl.SENS_GAP, pl.SENS_Y0 + pl.SENS_GAP + 2.0):
            assert inside(body, (pl.SENS_X + w / 2 + pl.SENS_CLR + 0.5, yy, zz)), (yy, zz)


def test_buttons(vx):
    asm, _ = vx
    body = asm["plinth"]
    mx, mz = v.at(rs.BTN_MUTE)
    ux, uz = v.at(rs.BTN_USR)
    front_of_button = v.YM - rs.BTN[2]
    # both covered now (mute is the switch on the back), each in a recess deep enough for it, run down to the
    # underside so it passes as the board drops in
    for x, z in ((mx, mz), (ux, uz)):
        assert inside(body, (x, pl.P_D0 + 0.3, z)) and inside(body, (x, v.Y_FRONT_IN - v.BTN_RECESS[2] - 0.3, z))
        assert not inside(body, (x, v.Y_FRONT_IN - v.BTN_RECESS[2] + 0.2, z))
    assert v.Y_FRONT_IN - v.BTN_RECESS[2] <= front_of_button - 0.25
    assert v.FRONT_T - v.BTN_RECESS[2] >= 1.2


def test_sensor_in_front_left_corner(vx):
    asm, parts = vx
    body = asm["plinth"]
    w = pl.SENS_BOARD[0]
    # beside the board's XMOS end, clear of it and of the side wall, louvres well clear of the mic holes
    x0, _ = v.pcb_x()
    assert pl.SENS_X + w / 2 + pl.SENS_CLR <= v.BOARD_CAV[0] - 0.9
    assert pl.SENS_X - w / 2 - pl.SENS_CLR >= -pl.P_W / 2 + 2.5
    for xm, zm in v.mic_xz():
        for xs in pl.sensor_slot_xs():
            assert math.hypot(xs - xm, pl.SENS_WIN_Z - zm) >= 10.0
    # the jack's overhang at the XMOS end keeps 0.9+ of wall to the pocket
    jb = parts["jack"].val().BoundingBox()
    assert jb.xmin - (pl.SENS_X + w / 2 + pl.SENS_CLR) >= 0.9
    # the louvres are open, in the front face
    for xs in pl.sensor_slot_xs():
        assert not inside(body, (xs, pl.P_D0 + pl.FRONT_WALL / 2, pl.SENS_WIN_Z))


def test_front_face_openings(vx):
    # the front face is closed but for the mic holes and the sensor's louvres
    asm, _ = vx
    body = asm["plinth"]
    holes = [(x, z, v.MIC_HOLE_D / 2) for x, z in v.mic_xz()]
    bad = []
    for i in range(80):
        x = -pl.P_W / 2 + pl.P_R + 0.5 + i * (pl.P_W - 2 * pl.P_R - 1) / 79
        for j in range(30):
            z = 1.0 + j * (v.P_H - pl.P_R - 1.0) / 29                 # below the top edge's round
            if any(math.hypot(x - hx, z - hz) <= r + 0.2 for hx, hz, r in holes):
                continue
            if (min(abs(x - xs) for xs in pl.sensor_slot_xs()) <= 1.0
                    and abs(z - pl.SENS_WIN_Z) <= pl.SENS_SLOT_H / 2 + 0.2):
                continue
            if not inside(body, (x, pl.P_D0 + 0.3, z)):
                bad.append((round(x, 1), round(z, 1)))
    assert not bad, bad


def test_speaker_clamped_over_grille(vx):
    asm, parts = vx
    body, base = asm["plinth"], asm["base"]
    w, h, d = rs.SPK
    # cone down on its compressed gasket in the base's recess; the body's underside clamps its top
    assert v.Z_CONE == pytest.approx(v.SPK_FLOOR + v.SPK_FOAM)
    assert inside(base, (v.SPK_X, v.SPK_Y + h / 2 - 2, v.SPK_FLOOR - 0.2))
    assert not inside(base, (v.SPK_X - w / 2 - v.SPK_CLR + 0.1, v.SPK_Y, v.SPK_FLOOR + 0.2))
    assert inside(base, (v.SPK_X - w / 2 - v.SPK_CLR - 0.3, v.SPK_Y, v.SPK_FLOOR + 0.2))
    for dx, dy in ((-15, -20), (15, -20), (-15, 20), (15, 20), (0, 0)):
        assert inside(body, (v.SPK_X + dx, v.SPK_Y + dy, v.Z_SPK_TOP + 0.2))
        assert not inside(body, (v.SPK_X + dx, v.SPK_Y + dy, v.Z_SPK_TOP - 0.2))
    # behind the board, under nothing but the body
    assert v.SPK_Y - h / 2 >= v.BOARD_CAV[3] + 15.0
    # grille: open holes under the cone, a decent open area, clear of the feet
    pts = v.grille_xy()
    area = len(pts) * math.pi * (v.GRILLE_HOLE / 2) ** 2
    assert len(pts) >= 60 and area >= 0.3 * math.pi * (rs.SPK_CONE_D / 2) ** 2
    for x, y in pts:
        assert not inside(base, (x, y, 0.8))
        assert math.hypot(x - v.SPK_X, y - v.SPK_Y) <= rs.SPK_CONE_D / 2
        for fx, fy in pl.feet():
            assert math.hypot(x - fx, y - fy) >= pl.FOOT_D / 2 + 1.0
    # fires down at the desk, through the gap the feet leave, away from the mics (which face forward)
    assert v.FEET_H >= 4.0


def test_xiao_flashable_from_outside(vx):
    asm, parts = vx
    body = asm["plinth"]
    x, y, z = v.xiao_usb_mouth()
    py, pz, _ = v.XIAO_PORT
    assert pz >= 12.4 and py >= 6.5 + 1.5                         # a typical USB-C overmold (12.4 x 6.5) passes
    assert pl.P_W / 2 - x <= 4.0                                  # the plug's 6.6 mm metal reaches the receptacle
    for k in range(12):
        px = x + 0.1 + k * (pl.P_W / 2 + 1 - x) / 11
        for dy, dz in ((0, 0), (3.0, 5.5), (-3.0, -5.5), (3.0, -5.5), (-3.0, 5.5)):
            assert not inside(body, (px, y + dy, z + dz)), (px, dy, dz)
    # the port sits in front of the slot, low on the right side, clear of the front-right base screw's boss
    assert y + py / 2 <= v.BOARD_CAV[3] + 2.5 and pl.P_D0 + 5 <= y - py / 2


def test_wire_channels(vx):
    # the power pair (XIAO 5V / GND, back to the rear socket) and the speaker lead have channels through the solid
    # under the slot, clear of the tongue screws' driver paths and of the slot
    asm, parts = vx
    body = asm["plinth"]
    for n in ("wire_pwr", "wire_spk", "wire_mute"):
        assert vol(parts[n], body) < 0.01, n
        for start, d in pl._screw_axes():
            t = (0.0 - start.z) / d.z
            foot = start + d * t
            drv = pl._cyl_axis(2.5, t, start, d)
            assert vol(drv, parts[n]) < 0.01, n
            assert foot.z == pytest.approx(0.0)
    # the speaker lead reaches the connector, the power pair the XIAO (lengths with 30 mm to spare)
    sx, sy, sz = v.spk_conn_xyz()
    lead = (abs(sx - (v.SPK_CHAN[0] + v.SPK_CHAN[1]) / 2) + abs(v.SPK_Y - sy) + 30.0)
    assert lead <= 150.0
    # the current budget from the rear socket (5 V / 3 A supply)
    assert sum(v.POWER_BUDGET_A.values()) <= 3.0 * 0.8


def test_mute_switch(vx):
    # a toggle on the back face, lever down = muted, clear of the rear USB-C socket, held by its nut and kept from
    # turning by ribs, put in from inside, the plinth's height unchanged
    asm, parts = vx
    body, base = asm["plinth"], asm["base"]
    y_out = pl.P_D1
    # its hole is open through the back wall; the wall round it is solid where the washer and nut bear
    assert not inside(body, (v.SW_X, y_out - 0.1, v.SW_Z)) and not inside(body, (v.SW_X, v.CAV_Y1 + 0.1, v.SW_Z))
    r = v.SW_NUT[0] / 2 + 0.5
    for a in range(0, 360, 30):
        p = (v.SW_X + r * math.cos(math.radians(a)), y_out - 0.3, v.SW_Z + r * math.sin(math.radians(a)))
        assert inside(body, p), a
    # the bushing takes the wall, the lock washer and the nut, with a thread to spare
    assert (y_out - v.CAV_Y1) + v.SW_NUT[2] + v.SW_NUT[1] + 0.5 <= v.SW_BUSH[1]
    # ribs either side of the body, solid, close round it
    w = v.SW_BODY[0] / 2 + v.SW_CLR
    for sx in (-1, 1):
        assert inside(body, (v.SW_X + sx * (w + v.SW_RIB[0] / 2), v.CAV_Y1 - v.SW_RIB[1] / 2, v.SW_Z))
    # inside the speaker room below its ceiling, above the base; the height stays as it was
    bb = parts["mute_switch"].val().BoundingBox()
    assert bb.zmin >= pl.BASE_T + 2.0 and v.SW_Z + v.SW_BODY[2] / 2 <= v.Z_SPK_TOP - 1.0
    assert v.P_H == pytest.approx(39.2)
    # far from the rear USB-C socket, and clear of the rear-right base screw's boss and the pillar
    pb = pl.port_box().val().BoundingBox()
    assert v.SW_X - v.SW_BODY[0] / 2 - pb.xmax >= 40.0
    for x, y in v.BASE_SCREWS:
        if y > 40:
            assert abs(x - v.SW_X) - v.SW_BODY[0] / 2 - v.SW_RIB[0] - v.SW_CLR >= v.KEEP_R - 2.0 + 0.5, (x, y)
    # put in from inside: body, lugs and bushing slide back into place from clear of the wall
    bx, by, bz = v.SW_BODY
    ins = v._box(v.SW_X - bx / 2, v.SW_X + bx / 2, v.CAV_Y1 - by - v.SW_LUG_L, v.CAV_Y1, v.SW_Z - bz / 2,
                 v.SW_Z + bz / 2).union(v._ycyl(v.SW_X, v.SW_Z, v.SW_BUSH[0] - 0.1, v.CAV_Y1, v.CAV_Y1 + v.SW_BUSH[1]))
    for dy in (0.0, 2.0, 4.0, v.SW_BUSH[1] + 0.5):
        moved = ins.translate((0, -dy, 0))
        assert vol(moved, body) < 0.01 and vol(moved, base) < 0.01, dy
        for n, part in parts.items():
            if n not in ("mute_switch", "wire_mute") and not n.startswith("foam"):   # its wires go on first
                assert vol(moved, part) < 0.01, (dy, n)
    # "MUTE" engraved under it, below the washer, in the back face
    lb = v.sw_label().val().BoundingBox()
    assert lb.zmax <= v.SW_Z - (v.SW_NUT[0] / 2 + 0.5) - 1.0 and lb.zmin >= 1.5
    assert lb.ymin == pytest.approx(y_out - v.SW_LABEL[2], abs=0.01)
    assert abs((lb.xmin + lb.xmax) / 2 - v.SW_X) < 0.1
    # the label is cut: a point in the middle of its band shows less body than a solid face would
    hits = sum(not inside(body, (lb.xmin + i * (lb.xmax - lb.xmin) / 60, y_out - 0.3, v.SW_LABEL_Z)) for i in range(61))
    assert hits >= 8
    # its wires reach: the pads on the board's bottom-edge breakout, the pair along the power channel to the lugs
    pads = v.mute_pads()
    for x, z in pads.values():
        assert v.Z_BOARD0 + 1.0 <= z <= v.Z_BOARD0 + 3.0 and v.PWR_CHAN[0] <= x <= v.CAV_X
    wb = parts["wire_mute"].val().BoundingBox()
    assert wb.xmin >= v.PWR_CHAN[0] and wb.xmax <= v.PWR_CHAN[1]
    assert wb.ymax <= v.CAV_Y1 - by - v.SW_LUG_L
    run = (abs(pads["D3"][0] - (wb.xmin + wb.xmax) / 2) + (wb.ymax - v.Y_PCB_B) + abs(v.SW_Z - pads["D3"][1]))
    assert run + 10.0 <= 100.0


def test_tongue_screws_reachable(vx):
    # with the base off (the speaker comes away with it) a 5 mm driver runs up each tongue screw's axis past the board
    asm, parts = vx
    for start, d in pl._screw_axes():
        t = (0.0 - start.z) / d.z
        drv = pl._cyl_axis(2.5, t, start, d)
        for n in BOARD_PARTS:
            assert vol(drv, parts[n]) < 0.01, n


def test_base_screws_voice(vx):
    asm, parts = vx
    body, base = asm["plinth"], asm["base"]
    assert pl.BASE_SCREWS == v.BASE_SCREWS
    r = pl.BS_INSERT_D / 2 + pl.INSERT_WALL
    for x, y in v.BASE_SCREWS:
        for k in range(24):
            a = 2 * math.pi * k / 24
            for z in (pl.BASE_T + 0.3, pl.BASE_T + 3.0, pl.BASE_T + pl.BS_INSERT_L,
                      pl.BASE_T + pl.BS_INSERT_L + hw.TIP_RELIEF_L):
                assert inside(body, (x + r * math.cos(a), y + r * math.sin(a), z)), (x, y, k, z)
        assert not inside(base, (x + pl.BS_CBORE_D / 2 - 0.2, y, 1.0))
        assert not inside(body, (x, y, pl.BASE_T + 1.0))
        # clear of the speaker's recess, the board's groove and the feet
        dx = max(abs(x - v.SPK_X) - rs.SPK[0] / 2 - v.SPK_CLR, 0)
        dy = max(abs(y - v.SPK_Y) - rs.SPK[1] / 2 - v.SPK_CLR, 0)
        assert math.hypot(dx, dy) >= pl.BS_CBORE_D / 2 + 1.0, (x, y)
        assert y - v.Y_PCB_B >= pl.BS_CBORE_D / 2 + 1.0
        for fx, fy in pl.feet():
            assert math.hypot(fx - x, fy - y) >= pl.FOOT_D / 2 + pl.BS_CBORE_D / 2 + 0.5
    # base inserts are in the open from below (nothing over them in the rebate): the driver goes straight in
    for x, y in v.BASE_SCREWS:
        for n, part in parts.items():
            assert vol(pl._zcyl(x, y, 6.0, -1, pl.BASE_T + 0.5), part) < 0.01, n


def test_underside_closed_voice(vx):
    asm, _ = vx
    body, base = asm["plinth"], asm["base"]
    z = 1.2                                                     # above the foot recesses, in the speaker floor
    grille = v.grille_xy()
    acc = pl.access_cut().val()                                 # the joint's driver access holes: meant to be open
    bad = []
    for i in range(35):
        x = -pl.P_W / 2 + 1.0 + i * (pl.P_W - 2.0) / 34
        for j in range(31):
            y = pl.P_D0 + 1.0 + j * (pl.P_D1 - pl.P_D0 - 2.0) / 30
            if any(math.hypot(x - sx, y - sy) < pl.BS_CBORE_D / 2 + 0.3 for sx, sy in pl.BASE_SCREWS):
                continue
            if any(math.hypot(x - gx, y - gy) < v.GRILLE_HOLE / 2 + 0.2 for gx, gy in grille):
                continue
            if any(math.hypot(x - ax, y - ay) < pl.ACCESS_D / 2 + 0.8 for ax, ay in pl.access_xy()) or \
                    acc.isInside(pl.cq.Vector(x, y, z)):
                continue
            cx, cy = abs(x) - (pl.P_W / 2 - pl.P_R), min(y - pl.P_D0 - pl.P_R, pl.P_D1 - pl.P_R - y)
            if cx > 0 and cy < 0 and math.hypot(cx, cy) > pl.P_R - 1.0:
                continue
            if not (inside(body, (x, y, z)) or inside(base, (x, y, z))):
                bad.append((round(x, 1), round(y, 1)))
    x0, x1, y0, y1 = pl.rebate()
    bad = [p for p in bad if min(abs(p[0] - x0), abs(p[0] - x1), abs(p[1] - y0), abs(p[1] - y1)) > pl.BASE_CLR + 0.3
           and not any(abs(math.hypot(p[0] - lx, p[1] - ly) - pl.lug_r()) < pl.BASE_CLR + 0.3
                       for lx, ly in pl.lug_screws())]
    assert not bad, bad


def test_right_wall_closed_but_xiao_port(vx):
    asm, _ = vx
    body = asm["plinth"]
    _, yc, zc = v.xiao_usb_mouth()
    py, pz, _ = v.XIAO_PORT
    for k in range(25):
        y = pl.P_D0 + pl.P_R + k * (pl.P_D1 - pl.P_D0 - 2 * pl.P_R) / 24
        for z in [0.5 + 1.5 * i for i in range(int((v.P_H - 8.0) / 1.5) + 1)]:   # below the slab's notch
            if abs(y - yc) <= py / 2 + 0.1 and abs(z - zc) <= pz / 2 + 0.1:
                continue
            if abs(z - pl.BASE_T) < 0.6:
                continue
            assert inside(body, (pl.P_W / 2 - 0.4, y, z)) or inside(asm["base"], (pl.P_W / 2 - 0.4, y, z)), (y, z)


def test_print_orientation_voice():
    h0 = pl.P_H
    pp = v.print_parts()
    assert pl.P_H == h0                                                # print_parts leaves plinth.py as it was
    body, base = pp[v.PRINT_NAMES["plinth"]], pp[v.PRINT_NAMES["base"]]
    for part in (body, base):
        bb = part.val().BoundingBox()
        assert abs(bb.zmin) < 1e-6 and bb.xlen <= 220 and bb.ylen <= 220
    assert inside(body, (-40.0, -pl.P_D1 + 10.0, 0.3))                # top face on the bed
    assert inside(base, (-30.0, 0.0, 0.3))                            # base on its underside


def _tip_ratio(asm, extra):
    """Restoring moment over the moment of a push at the screen centre (per newton), no ballast. PETG parts at ~40 %
    effective density, the screen board 40 g, plus `extra` [(g, point)]."""
    items = []
    for n in ("bezel", "back", "plinth", "base"):
        val = asm[n].val()
        items.append((val.Volume() * 1.27 * 0.4 / 1000.0, val.Center()))
    items.append((40.0, pl.to_desk_pt((b.CX, b.CY, -2.0))))
    items += extra
    m = sum(i[0] for i in items)
    com = sum((i[1] * i[0] for i in items), cq.Vector(0, 0, 0)) / m
    tap_z = pl.to_desk_pt((b.CX, b.CY, s.Z_F)).z
    pivot = min(y for _, y in pl.feet() if y > 0) + pl.FOOT_D / 2
    xs = [x for x, _ in pl.feet()]
    assert min(xs) + 10 < com.x < max(xs) - 10, com
    return m / 1000.0 * 9.81 * (pivot - com.y) / tap_z


def test_tips_over_no_more_easily(vx):
    # Ryan's plain plinth stands fine with no ballast (2026-12-10). The voice one must resist a push at the screen at
    # least as well: it is 9.2 mm taller (so the push is higher up), but the solid top over the speaker, the ReSpeaker
    # (15 g) and the speaker (40 g, a low guess; heavier only helps) add weight behind the front feet.
    asm, _ = vx
    with v.plain():
        a0 = e.assembly()
        r_plain = _tip_ratio(a0, [])
    r_voice = _tip_ratio(asm, [(15.0, cq.Vector(v.BOARD_X, v.YM, v.BZ)),
                               (40.0, cq.Vector(v.SPK_X, v.SPK_Y, v.Z_CONE + rs.SPK[2] / 2))])
    assert r_voice >= r_plain, (r_voice, r_plain)


# the plain plinth's own checks, run on the voice body (they read plinth.py's globals, which voice() switches)
@pytest.mark.parametrize("check", [ta.test_tongue_fits_slot, ta.test_slab_sits_in_plinth, ta.test_screws_reach_inserts,
                                   ta.test_port_cable_path_clear, ta.test_sensor_window_light_tight,
                                   ta.test_sensor_lead_path_clear, ta.test_four_feet_in_base,
                                   tp.test_sensor_board_captured, tp.test_sensor_guides_clear_parts,
                                   tp.test_port_socket, tp.test_port_screws])
def test_plain_checks_on_voice(vx, check):
    asm, _ = vx
    check(asm)
