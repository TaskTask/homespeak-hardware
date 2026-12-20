# Copyright (c) 2026 TaskTask LLC
# SPDX-License-Identifier: MIT
"""Seeed reSpeaker Flex XVF3800 Linear-4 (SKU 100099135; with a XIAO ESP32-S3 pre-soldered: 100026178), as stand-ins
for the Flex fit study (plinth_flex.py). Not measured: nothing has been bought (2026-12-17). Every number says where
it came from; "estimate" ones are scaled from Seeed's photos.

Sources
- [STEP-L] Seeed's KiCad export of the mic strip, https://files.seeedstudio.com/wiki/reSpeaker_flex/
  reSpeaker_xvf3800_flex_linear.step (header says "44mm_circular", but it is the 110 x 11 linear strip).
- [DXF-L] its drawing, .../reSpeaker_xvf3800_flex_linear_2d.dxf: 110 x 11 x 1.2, mics 3 x 33 apart, 5.5 from
  each end, 2 x d3.3 holes 62.5 apart, mic ports d0.6, FPC connector 15.5 x 4.9 x 2.0.
- [STEP-C] the core board, .../reSpeaker_xvf3800_flex_Separate.step: PCB 70.5 x 52.2 x 1.51 and most parts. It
  leaves out the FPC connector, the 12 V terminal block and the XIAO.
- [DXF-C] .../reSpeaker_xvf3800_flex_Separate_2d.dxf: 70.5 x 52.2, 4 x d3.3 holes on 62.5 x 44.2.
- [PHOTO] the wiki's pinout and part photos (header_pinout.jpg, main.jpg): the FPC connector, terminal block and
  XIAO positions, scaled at 17.3 px/mm. Estimates, +-1 mm.
- [WIKI] https://wiki.seeedstudio.com/respeaker_flex_introduction/ : 24-pin 0.5 mm FPC, 20 cm cable, the mic ports
  are on the logo side ("face the side with the Seeed Studio logo toward the sound source"), so the mics are
  bottom-port: the strip mounts flat, logo side against the wall, parts side inward.

Frames
- Strip ("strip"): x along the 110 mm length, y across (11), centred; z = 0 is the logo (port) side, the parts side
  is z >= STRIP_T. The FPC connector sits on the -y edge, cable leaving in -y.
- Core ("core"): x along 70.5, y along 52.2, centred; z = 0 the PCB's bottom, parts on top (z >= CORE_T). +x end:
  the XIAO (its USB-C overhangs the edge). +y edge: speaker JST, FPC connector, 12 V terminal. -y edge: PH2.0 USB/5 V
  socket, XMOS USB-C, RST/BOOT buttons, 3.5 mm jack. (STEP -> core: x - 80.25, y + 68.61, z unchanged.)
"""
import cadquery as cq

# --- mic strip [DXF-L, STEP-L] ---
STRIP_L, STRIP_W, STRIP_T = 110.0, 11.0, 1.5       # DXF says 1.2 thick, STEP 1.51: take the thicker
STRIP_MICS_X = (-49.5, -16.5, 16.5, 49.5)          # 33 apart, 5.5 from each end
STRIP_MIC = (3.0, 4.0, 1.39)                       # mic bodies on the parts side (bottom-port, d0.6 port through)
STRIP_HOLES_X = (-31.25, 31.25)                    # 2 x d3.3 (M3)
STRIP_HOLE_D = 3.3
STRIP_IC = ((22.59, 27.69), (-2.54, 3.86), 1.30)    # U30, the tallest IC
STRIP_FPC = ((-7.1, 8.4), (-5.0, -0.1), 2.0)       # 24-pin FPC connector, on the -y edge [DXF-L]

# --- core board [STEP-C, DXF-C] ---
CORE_L, CORE_W, CORE_T = 70.5, 52.2, 1.51
CORE_HOLES = [(sx * 31.25, sy * 22.1) for sx in (-1, 1) for sy in (-1, 1)]   # 4 x d3.3 (M3)
CORE_HOLE_D = 3.3
HOLE_KEEP_R = 4.0                                 # no part within 4.0 of a hole centre [STEP-C]
# tall parts (x0, x1, y0, y1, z0, z1) in the core frame [STEP-C]
CORE_PARTS = {
    "cap1": (-28.93, -21.49, 8.07, 15.51, CORE_T, 9.30),       # C95, 100 uF 25 V electrolytic
    "cap2": (-15.87, -8.44, 8.07, 15.51, CORE_T, 9.30),        # C97
    "jack": (18.18, 26.83, -28.09, -13.49, 1.09, 7.05),        # J8, 3.5 mm, 2.0 past the -y edge
    "usb": (-5.78, 3.16, -27.43, -19.65, 0.64, 4.91),           # USB1, XMOS USB-C (DFU), 1.3 past the edge
    "ph_usb": (-26.64, -14.64, -25.84, -17.24, CORE_T, 7.20),   # J10, PH2.0 4-pin (5V D- D+ GND), side entry
    "spk_jst": (-23.88, -17.88, 20.76, 25.46, -1.61, 7.65),     # J9, JST PH 2-pin top entry (and its tails)
    "buttons": (4.68, 16.84, -25.92, -21.86, 0.59, 2.69),       # K3 RST, K4 BOOT (side push)
    "inductor": (27.07, 33.67, 10.34, 17.54, CORE_T, 4.40),     # L2, the "100" inductor
    "ics": (-4.27, 7.36, 3.52, 11.42, CORE_T, 3.65),            # U12 (amp), U28
    "smd": (-33.0, 33.0, -24.0, 24.0, CORE_T, CORE_T + 1.5),    # everything else is under 1.5 tall
}
# parts the STEP leaves out [PHOTO, estimates]
CORE_PARTS_EST = {
    "fpc": (-8.95, 8.85, 20.6, 26.1, CORE_T, CORE_T + 2.5),     # 24-pin FPC connector, flip lock, cable in from +y
    "terminal": (14.05, 21.85, 18.6, 26.1, CORE_T, CORE_T + 8.5),   # 12 V 2-pin screw terminal, 3.5 pitch (unused)
    "terminal_tails": (14.5, 21.4, 21.0, 24.0, -1.7, 0.0),
}
# XIAO ESP32-S3, soldered flat on the castellated footprint at the +x end [PHOTO]; its USB-C overhangs the edge
XIAO = (14.25, 35.25, -8.5, 9.3)                   # x0, x1, y0, y1 of its PCB (21 x 17.8)
XIAO_T, XIAO_PARTS_H = 1.0, 2.5                    # its PCB, and the shield can on it (estimate)
XIAO_USB = (7.35, 8.94, 3.26)                      # L (x), W (y), H (z) of its USB-C (Seeed); mouth 1.5 past the edge
XIAO_USB_OUT = 1.5
# solder points for wiring [PHOTO, main.jpg]: 5V_IN / GND on the 20-pin header's last rows (through-hole, unpopulated)
# at the -x end; the free XIAO GPIO pads GND, D3, D2, D0 beside the XIAO (the unfitted 4-pin header J6)
PAD_5V_IN = (-33.7, -11.0)
PAD_XIAO_GPIO = (12.2, 0.7)


def _box(x0, x1, y0, y1, z0, z1):
    return cq.Workplane("XY").box(x1 - x0, y1 - y0, z1 - z0, centered=False).translate((x0, y0, z0))


def strip_parts():
    """The mic strip as boxes in its own frame (logo / port side on z = 0, parts on z >= STRIP_T)."""
    pcb = _box(-STRIP_L / 2, STRIP_L / 2, -STRIP_W / 2, STRIP_W / 2, 0, STRIP_T)
    for x in STRIP_HOLES_X:
        pcb = pcb.cut(cq.Workplane("XY").circle(STRIP_HOLE_D / 2).extrude(4).translate((x, 0, -1)))
    mics = None
    w, d, h = STRIP_MIC
    for x in STRIP_MICS_X:
        m = _box(x - w / 2, x + w / 2, -d / 2, d / 2, STRIP_T, STRIP_T + h)
        mics = m if mics is None else mics.union(m)
    (ix0, ix1), (iy0, iy1), ih = STRIP_IC
    (fx0, fx1), (fy0, fy1), fh = STRIP_FPC
    return {"pcb": pcb, "mics": mics, "ic": _box(ix0, ix1, iy0, iy1, STRIP_T, STRIP_T + ih),
            "fpc": _box(fx0, fx1, fy0, fy1, STRIP_T, STRIP_T + fh)}


def core_parts():
    """The core board and its XIAO as boxes in the core frame (PCB bottom on z = 0)."""
    pcb = _box(-CORE_L / 2, CORE_L / 2, -CORE_W / 2, CORE_W / 2, 0, CORE_T)
    for x, y in CORE_HOLES:
        pcb = pcb.cut(cq.Workplane("XY").circle(CORE_HOLE_D / 2).extrude(4).translate((x, y, -1)))
    out = {"pcb": pcb}
    for k, b in {**CORE_PARTS, **CORE_PARTS_EST}.items():
        out[k] = _box(*b)
    for x, y in CORE_HOLES:                    # nothing within 4 of a hole centre [STEP-C]: room for a d7 boss
        out["smd"] = out["smd"].cut(cq.Workplane("XY").circle(HOLE_KEEP_R).extrude(10).translate((x, y, -1)))
    x0, x1, y0, y1 = XIAO
    z0 = CORE_T
    xiao = _box(x0, x1, y0, y1, z0, z0 + XIAO_T).union(_box(x0 + 1.0, x1 - 8.0, y0 + 1.0, y1 - 1.0, z0 + XIAO_T,
                                                            z0 + XIAO_T + XIAO_PARTS_H))
    ul, uw, uh = XIAO_USB
    yc = (y0 + y1) / 2
    out["xiao"] = xiao
    out["xiao_usb"] = _box(x1 + XIAO_USB_OUT - ul, x1 + XIAO_USB_OUT, yc - uw / 2, yc + uw / 2, z0 + XIAO_T,
                           z0 + XIAO_T + uh)
    return out


def xiao_usb_centre():
    """The XIAO's USB-C mouth centre in the core frame."""
    x0, x1, y0, y1 = XIAO
    return x1 + XIAO_USB_OUT, (y0 + y1) / 2, CORE_T + XIAO_T + XIAO_USB[2] / 2


def core_top():
    """Highest point of the core board's parts (the terminal block, an estimate)."""
    return max(b[5] for b in {**CORE_PARTS, **CORE_PARTS_EST}.values())


def core_bottom():
    """Lowest point under the core board (through-hole tails)."""
    return min(b[4] for b in {**CORE_PARTS, **CORE_PARTS_EST}.values())
