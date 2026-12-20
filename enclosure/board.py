# Copyright (c) 2026 TaskTask LLC
# SPDX-License-Identifier: MIT
"""Sunton ESP32-8048S043C board geometry, measured with calipers (2026-11-30).

Board frame: seen from the BACK (component side), USB-C short edge on the RIGHT (x = PCB_W), BOOT/RST on the left,
P4 on the bottom edge near the USB-C end. (Until 2026-12-05 the model had this mirrored, USB-C on the left; the
test fit of the slab showed the USB-C and the switches on the wrong sides, with P4 on the bottom edge.)
x runs along the 123.25 mm edge (x = 0 at the BOOT/RST edge), y along the 74.0 mm edge (y = 0 at the bottom).
z = 0 is the PCB back face; the PCB front is z = -PCB_T and the display (and the viewer) are toward -z.
"""

PCB_W, PCB_H, PCB_T = 123.25, 74.0, 1.6

# Mounting holes: centres 116.2 x 66.8 mm apart (thermostat case STEP), centred on the PCB (~3.5 mm from edges).
HOLE_DX, HOLE_DY, HOLE_D = 116.2, 66.8, 3.2

# USB-C receptacle on the x = PCB_W edge, measured to its edges: 29.5 from the top, 36.15 from the bottom.
USB_X = PCB_W
USB_W = 8.35
USB_Y = 36.15 + USB_W / 2           # 40.325 from the bottom edge

# BOOT / RST tactile switches on the back, 4.5 mm in from the x = 0 edge (the end away from the USB-C), 3.5 x 6.0 mm,
# 4.5 mm tall.
SW_X = (4.5, 4.5 + 3.5)                   # 4.5 .. 8.0
BOOT_Y = (17.0, 23.0)
RST_Y = (27.25, 33.25)
SW_H = 4.5

# P4 (sensor I2C: GND / 3.3V / IO17 / IO18) on the bottom edge, its near side 12.5 mm from the USB-C edge. It takes a
# smaller plug than P1, likely JST-SH 1.0 mm (2026-12-08: the sensor's 4-pin pigtail plugs in here). The
# envelope below (a 1.25 mm-class plug) is kept as a generous stand-in until measured.
P4_W, P4_PLUG_L, P4_H = 7.0, 8.0, 4.0
P4_X0 = USB_X - 12.5 - P4_W               # 103.75
P4_X = (P4_X0, P4_X0 + P4_W)

# P1 (power: silkscreened 5V and GND; TX/RX on the other two pins), 4-pin 1.25 mm pitch, JST-style. Since the dry
# fit (2026-12-08) the board is powered here: the rear panel receptacle's VBUS -> P1 5V, GND -> P1 GND; TX/RX stay
# unconnected and the board's own USB-C stays empty. Position scaled from a photo of the back (2026-12-08, board
# in a test-print bezel, mounting holes 66.8 apart = ~19 px/mm): a side-entry housing on the back face at the USB-C
# edge, BELOW the receptacle, its mouth at the edge (flush, or a few tenths inside) so the plug goes in parallel to the
# board from the right. The housing spans y 17.0 .. 27.9 (flanges included) and reaches 5.3 mm onto the board. Pins
# top to bottom: GND, RXD, TXD, 5V. P1_EDGE / P1_POS: the edge and the connector centre along it (x on the bottom
# edge, y on a short edge). The slab checks also sweep the plug over every position it could physically take on the
# bottom edge and both short edges (tests/test_slab.py), so a small error in the photo reading doesn't matter.
P1_EDGE = "usb"                           # "bottom", "usb" (x = PCB_W) or "boot" (x = 0); not the top edge (no bay)
P1_POS = 22.4                             # measured (photo), mm up from the bottom edge
P1_HOUSING_Y = (17.0, 27.9)               # header housing on the back face, flanges included
P1_HOUSING_D = 5.3                        # how far it reaches onto the board from the edge
# 1.25 mm 4-pin plug (PicoBlade / GH class): envelope width along the edge, how far the plug's end sits past the
# board edge, height above the PCB back face (the back plate is 5.0 above it). 9.0 is generous: a mated MX1.25 plug
# sticks out about 3-4 mm past the header's mouth before its wires, so it includes most of the wires' bend.
P1_W, P1_PLUG_L, P1_H = 7.5, 9.0, 4.0
P1_EDGE_KEEP = 10.5                       # connector centre at least this far from a corner (mounting-hole keep-out)

# Display module: centred on the hole pattern. DISP_T = PCB front face to glass face: 5.5 from the slab test fit
# (2026-12-05: at the old 4.0 the glass stood 1.5 proud of the bezel).
DISP_W, DISP_H = 105.5, 67.2
DISP_T = 5.5

# Lit (active) area, from a measurement of the black border on the glass with the screen on (2026-12-09), as the
# screen stands on the nightstand: top 4.0, left 5.0, right 5.0, bottom 8.5 (bottom = the ribbon / P4 edge, toward the
# plinth = y = 0 here). So the lit area is centred left / right and sits LIT_DY toward the top (+y) of the glass centre.
DISP_BORDER = {"top": 4.0, "bottom": 8.5, "left": 5.0, "right": 5.0}
LIT_W = DISP_W - DISP_BORDER["left"] - DISP_BORDER["right"]       # 95.5
LIT_H = DISP_H - DISP_BORDER["top"] - DISP_BORDER["bottom"]       # 54.7
LIT_DX = 0.0                                                      # left = right
LIT_DY = (DISP_BORDER["bottom"] - DISP_BORDER["top"]) / 2         # +2.25, toward the top

TILT = 20.0

CX, CY = PCB_W / 2, PCB_H / 2
Z_PCB_FRONT = -PCB_T
Z_GLASS = -PCB_T - DISP_T


def hole_centers():
    return [(CX + sx * HOLE_DX / 2, CY + sy * HOLE_DY / 2) for sx, sy in ((-1, -1), (1, -1), (1, 1), (-1, 1))]


def display_rect():
    return (CX, CY, DISP_W, DISP_H)


def lit_rect():
    return (CX + LIT_DX, CY + LIT_DY, LIT_W, LIT_H)
