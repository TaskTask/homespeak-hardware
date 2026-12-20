# Copyright (c) 2026 TaskTask LLC
# SPDX-License-Identifier: MIT
"""Seeed ReSpeaker Lite (XU316 two-mic board, XIAO ESP32-S3 pre-soldered) and Seeed's Mono Enclosed Speaker 4R 5W
(SKU 114993346), as stand-ins for the voice plinth (plinth_voice.py). Not measured yet: Ryan ordered the parts on
2026-12-10. Every number below says where it came from; check the ones marked "estimate" with calipers.

Sources
- [STEP] Seeed's KiCad export of the board, "ReSpeaker Lite v1.1.step" (2025-06-19),
  https://files.seeedstudio.com/wiki/respeakerv3/ReSpeakerLitev1.1.step, linked from the wiki
  https://wiki.seeedstudio.com/reSpeaker_usb_v3/ . Board outline, holes, every part's position and height.
- [PINOUT] https://github.com/respeaker/ReSpeaker_Lite/raw/master/doc/images/pinout.png (the mic side: XIAO pads,
  Usr / Mute buttons, RGB LED).
- [SPK] the speaker's datasheet drawing, https://files.seeedstudio.com/Bazaar/product_pdf/114993346.pdf, page 4.
- [SHOP] https://www.seeedstudio.com/ReSpeaker-Lite-p-5928.html ("35*86 mm"; the STEP's PCB is 82.0 x 34.0, the
  shop figure includes the connectors' overhang and rounding) and
  https://www.seeedstudio.com/Mono-Enclosed-Speaker-4R-5W-p-5931.html ("50*45*22mm", 4 ohm, 5 W rated, 6 W max).

Board frame (call it "rel"): the STEP's frame moved to the PCB's centre. x along the 82 mm edge, +x toward the
XMOS end (the board's own USB-C, the 3.5 mm jack and the speaker connector); the XIAO is at the -x end. y along the
34 mm edge. z = 0 is the mic-side face, the PCB runs z = 0 .. PCB_T. The STEP's "top" (F) side, z > PCB_T, carries
the XMOS, the USB-C, the jack, the speaker connector and the XIAO; its "bottom" (B) side, z < 0, the mic side,
carries only the two mics, the RGB LED, a small red LED next to it, and the Usr / Mute buttons. So the board lies
mic side UP under the plinth's top (turned over: 180 degrees about y), with the XIAO hanging below.
(STEP -> rel: x - 81.25, y + 90.955, z unchanged.)

Mics: two digital MEMS mics on the mic side, 71.0 apart [STEP] (Ryan's 72 is close; the STEP is the board file).
They are taken as top-port (sound hole in the mic's lid, facing away from the PCB): the STEP has no PCB hole under
either mic, and the left one sits right under the XIAO on the other side, so a bottom port there would be blocked.
CHECK when the board arrives: a pinhole in the mic's lid = top port (this design); none = bottom port, and the board
would have to lie mic side down.
"""
import cadquery as cq

# --- board [STEP] ---
PCB_L, PCB_W, PCB_T = 82.0, 34.0, 1.6        # STEP PCB 82.02 x 34.01 x 1.51 (1.6 nominal with mask and copper)
HOLES = [(-39.74, -15.73), (-39.74, 15.72), (39.74, -15.73), (39.74, 15.72)]   # 2.54 mm, plated (M2 / M2.5)
HOLE_D = 2.54
MICS = [(-35.525, 0.0), (35.475, 0.0)]       # mic centres (bodies 2.65 x 3.50, 1.28 tall) [STEP]
MIC_BODY = (2.65, 3.50, 1.28)
LED_RGB = (-0.06, 0.0)                       # WS2812-class 1.1 mm RGB LED (LED1), 0.65 tall [STEP]
LED_RED = (0.04, -2.33)                      # 0603 LED next to it (D1), 1.2 tall [STEP]: likely the mute indicator
# buttons, 4.6 x 3.2, 2.59 tall [STEP]; which is which from [PINOUT]: Mute is the one nearer the board's end
BTN = (4.6, 3.2, 2.59)
BTN_MUTE = (-37.48, -11.29)                  # K1
BTN_USR = (-29.79, -11.24)                   # K2
# XMOS side (rel z above PCB_T), heights off the PCB's XMOS-side face [STEP]
USB_C = ((34.15, 41.87), (6.29, 15.24), 3.27)          # x range (mouth at +x, 0.86 past the edge), y range, height
JACK = ((28.0, 42.59), (-14.83, -6.17), 5.44)          # 3.5 mm jack and its legs (PRT000A1..A9)
SPK_CONN = ((32.93, 39.93), (-3.97, 3.98), 6.84)       # JST PH 2.0 2-pin, top entry (B2B-PH-SM4-TB)
CAP_H = 1.69                                           # tallest part in the middle of the XMOS side (1206 caps)
MID_X = (-17.6, 26.85)                                 # middle zone: everything here is <= CAP_H tall
# free spot on the XMOS side near its end, for a support post (nearest parts: speaker connector, R43, R5, C28)
POST_SPOT = (30.5, 5.5)
POST_SPOT_R = 1.7                                      # >= 1.2 clear of the parts' footprints [STEP]
# XIAO ESP32-S3 on the XMOS side at the -x end: header rows at y = +-7.62, pins at x -38.08 .. -22.84 [STEP]
# XIAO 21 x 17.8 (Seeed); the board on 2.54 headers (estimate; Seeed says only "pre-soldered"), its USB-C on the
# outside face at the board's -x end (5V pin is next to it [PINOUT])
XIAO_X = (-40.96, -19.96)
XIAO_W = 17.8
XIAO_HDR = 2.5                                         # header spacer (estimate)
XIAO_PCB_T = 1.2
XIAO_PARTS_H = 3.3                                     # shield can / USB-C below the XIAO's PCB (estimate)
XIAO_USB = (8.94, 3.26, 7.35)                          # its USB-C receptacle: W, H, L; mouth XIAO_USB_OUT past the end
XIAO_USB_OUT = 1.2
XIAO_DROP = XIAO_HDR + XIAO_PCB_T + XIAO_PARTS_H       # 7.0 off the board's XMOS-side face


def xiao_usb_z():
    """XIAO USB-C centre, off the board's XMOS-side face."""
    return XIAO_HDR + XIAO_PCB_T + XIAO_USB[1] / 2


# --- speaker [SPK] ---
# Body 44.6 (W) x 49.6 (H) x 22.0 (D), +-0.5. Two ears on the 49.6 axis, 65.5 tip to tip, holes 2 x 3.5 on 57.5
# centres, ears 3.8 thick. The cone (about 36 across, scaled from the drawing) is on one 44.6 x 49.6 face. Side view:
# the ears' far face is 7.0 from the cone face (so the ears span 3.2 .. 7.0 from it). Lead 150 mm, 2-pin 2.0 mm
# (JST PH) plug, out of the ear end next to the ear. A small vent slot on one side (photo): keep it unblocked.
SPK = (44.6, 49.6, 22.0)
SPK_TOL = 0.5
SPK_EAR_SPAN, SPK_EAR_PITCH, SPK_EAR_HOLE, SPK_EAR_T = 65.5, 57.5, 3.5, 3.8
SPK_EAR_W = 9.0                                        # ear tab width (estimate, scaled from the drawing)
SPK_EAR_Z = (3.2, 7.0)                                 # from the cone face
SPK_CONE_D = 36.0                                      # estimate (drawing)


def board_parts():
    """The ReSpeaker Lite and its XIAO as boxes in the rel frame (mic side at z <= 0, XMOS side at z >= PCB_T)."""
    def box(x0, x1, y0, y1, z0, z1):
        return cq.Workplane("XY").box(x1 - x0, y1 - y0, z1 - z0, centered=False).translate((x0, y0, z0))
    zf = PCB_T
    parts = {"pcb": box(-PCB_L / 2, PCB_L / 2, -PCB_W / 2, PCB_W / 2, 0, zf)}
    for (x, y) in HOLES:
        parts["pcb"] = parts["pcb"].cut(cq.Workplane("XY").circle(HOLE_D / 2).extrude(4).translate((x, y, -1)))
    for i, (x, y) in enumerate(MICS):
        w, d, h = MIC_BODY
        parts[f"mic{i}"] = box(x - w / 2, x + w / 2, y - d / 2, y + d / 2, -h, 0)
    for n, (x, y) in (("mute", BTN_MUTE), ("usr", BTN_USR)):
        parts[n] = box(x - BTN[0] / 2, x + BTN[0] / 2, y - BTN[1] / 2, y + BTN[1] / 2, -BTN[2], 0)
    parts["led"] = box(LED_RGB[0] - 0.55, LED_RGB[0] + 0.55, LED_RGB[1] - 0.55, LED_RGB[1] + 0.55, -0.65, 0).union(
        box(LED_RED[0] - 0.8, LED_RED[0] + 0.8, LED_RED[1] - 0.4, LED_RED[1] + 0.4, -1.2, 0))
    for n, ((x0, x1), (y0, y1), h) in (("usb", USB_C), ("jack", JACK), ("spk_conn", SPK_CONN)):
        parts[n] = box(x0, x1, y0, y1, zf, zf + h)
    parts["xmos_parts"] = box(MID_X[0], MID_X[1], -PCB_W / 2 + 1.0, PCB_W / 2 - 1.0, zf, zf + CAP_H)
    xz = zf + XIAO_HDR
    parts["xiao"] = (box(-38.08 - 1.27, -22.84 + 1.27, -7.62 - 1.27, 7.62 + 1.27, zf, xz)
                     .union(box(*XIAO_X, -XIAO_W / 2, XIAO_W / 2, xz, xz + XIAO_PCB_T))
                     .union(box(XIAO_X[0] + 1.0, XIAO_X[1], -XIAO_W / 2 + 1.0, XIAO_W / 2 - 1.0,
                                xz + XIAO_PCB_T, xz + XIAO_PCB_T + XIAO_PARTS_H)))
    uw, uh, ul = XIAO_USB
    x0 = XIAO_X[0] - XIAO_USB_OUT
    parts["xiao_usb"] = box(x0, x0 + ul, -uw / 2, uw / 2, xz + XIAO_PCB_T, xz + XIAO_PCB_T + uh)
    return parts


def speaker_parts():
    """The speaker in its own frame: cone face on z = 0 (facing -z), body up to z = 22, ears along y."""
    w, h, d = SPK
    body = cq.Workplane("XY").box(w, h, d, centered=(True, True, False))
    ear_len = (SPK_EAR_SPAN - h) / 2
    ears = None
    for sy in (-1, 1):
        e = (cq.Workplane("XY").box(SPK_EAR_W, ear_len + 2.0, SPK_EAR_T, centered=(True, True, False))
             .translate((0, sy * (h / 2 + ear_len / 2 - 1.0), SPK_EAR_Z[0]))
             .edges("|Z").fillet(1.5))
        e = e.cut(cq.Workplane("XY").circle(SPK_EAR_HOLE / 2).extrude(20).translate((0, sy * SPK_EAR_PITCH / 2, 0)))
        ears = e if ears is None else ears.union(e)
    cone = cq.Workplane("XY").circle(SPK_CONE_D / 2).circle(SPK_CONE_D / 2 - 6).extrude(0.4).translate((0, 0, -0.01))
    return {"speaker": body.union(ears), "cone": cone}
