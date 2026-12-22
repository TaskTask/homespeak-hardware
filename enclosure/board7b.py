# Copyright (c) 2026 TaskTask LLC
# SPDX-License-Identifier: MIT
"""Waveshare ESP32-S3-Touch-LCD-7B (touch version) geometry, from Waveshare's STEP model and outline drawing
(waveshareteam/ESP32-S3-Touch-LCD-7B on GitHub, hardware/dimensions/: ESP32-S3-Touch-LCD-7B.stp and
ESP32-S3-Touch-LCD-7B-20251025.pdf; read 2026-12-13), corrected with Ryan's measurements of the real board on
2026-12-18 (docs/slab-7b-measure.md): the depth with the leads plugged in (A), the glass thickness (B), the glass's
overhang past the bracket on each side (C) and the glass height (D). The glass width, its corner radius, the bracket
depth and the hole positions are still the drawing's.

Frame: relative to the cover glass centre, seen from the BACK (the PCB side), as on the drawing's back view: x to the
right, y up (up = up on the nightstand: the ESP32's antenna and the BOOT / RESET buttons at the top, the LCD's flex at
the bottom). z is depth, measured back from the glass's front face (z = 0 there, + toward the back). slab7.py places
this frame in the slab. From the STEP's own frame (x across seen from the front, y toward the front with the glass
face at y = 0.8, z down with the visible area centred on z = 0): x = -x_step, y = 1.02 - z_step, z = 0.8 - y_step.

What matters to the slab:
- Cover glass 192.96 x 110.68 (height measured), 1.12 thick (measured), R7.88 corners. Black border round a visible
  area of 154.88 x 86.72, centred left / right, 11.00 at the top and 13.04 at the bottom.
- Behind it the LCD in a metal bracket (the "panel back", 166.0 x 97.5 from the measured overhangs), NOT centred on the
  glass: the glass overhangs it 15.31 on the right and 11.69 on the left (seen from the back), 8.3 at the top and 4.87 at
  the bottom (measured). The bracket's back face is 8.5 behind the glass face (drawing). The PCB, headers, USB-C and
  module positions below are the STEP's, relative to the glass centre (the measured bracket sits within 0.4 of it).
- The controller PCB (106.0 x 73.0, 1.6) sits straight on the bracket, held by 4 x M2.5. Its parts stand 3.6 above it
  (USB-C, buttons, ESP32 module), except the row of PH2.0 headers on its left edge (seen from the back): 8.3 tall,
  vertical, so their plugs go in from the back and the wires leave backward.
- Header row, top to bottom: J9 POWER (2-pin: GND, 5V), J7 RS-485 (2), J6 CAN (2), J8 GPIO (3), H1 I2C (4: the light
  sensor), H3 UART2 (4). Two USB-C ("USB", "UART1") on the right edge, facing right. ESP32-S3-WROOM-1 at the top right,
  its PCB antenna at the PCB's top edge.
"""

# cover glass
GLASS_W = 192.96                 # drawing (192.96 +- 0.1); not measured
GLASS_H = 110.68                 # measured (drawing 110.76 +- 0.1)
GLASS_R = 7.88                   # corner radius, drawing (4 x R7.88)
GLASS_T = 1.12                   # measured at the side overhang (STEP 1.0)
VIS_W, VIS_H = 154.88, 86.72
VIS_DY = (13.04 - 11.00) / 2     # visible area centre above the glass centre: +1.02

# panel back (the LCD's metal bracket), from the glass's measured overhang past it on each side (seen from the back:
# L = the header side, R = the USB-C side, T = the antenna side, B = the flex side). STEP: x -84.35 .. 81.05,
# y -50.16 .. 47.44 (overhangs 12.13 / 15.43 / 7.94 / 5.22).
OVH_L, OVH_R, OVH_T, OVH_B = 11.69, 15.31, 8.3, 4.87
PANEL_X = (-GLASS_W / 2 + OVH_L, GLASS_W / 2 - OVH_R)      # -84.79 .. 81.17
PANEL_Y = (-GLASS_H / 2 + OVH_B, GLASS_H / 2 - OVH_T)      # -50.47 .. 47.04
PANEL_W, PANEL_H = PANEL_X[1] - PANEL_X[0], PANEL_Y[1] - PANEL_Y[0]
# The outline everything behind the glass must clear: the outermost of the measured bracket, the STEP's bracket and the
# STEP's LCD (which stands 0.6 past the bracket's bottom edge). The STEP puts the bracket's top edge 0.4 higher than
# Ryan's T measurement (47.44 vs 47.04), and his first print (2026-12-21) was tight there, so the STEP wins at the top.
BACK_X = (min(PANEL_X[0], -84.35, -83.65), max(PANEL_X[1], 81.05, 80.35))     # -84.79 .. 81.17
BACK_Y = (min(PANEL_Y[0], -50.16, -50.78), max(PANEL_Y[1], 47.44, 47.44))     # -50.78 .. 47.44
PANEL_Z = 8.5                    # glass front -> bracket back (= PCB front); drawing, not measured (row M)

# controller PCB: x -50.93 .. 55.09, y -25.77 .. 47.24 (STEP)
PCB_X0, PCB_X1 = -50.93, 55.09
PCB_Y0, PCB_Y1 = -25.77, 47.24
PCB_T = 1.6
PCB_Z_BACK = PANEL_Z + PCB_T     # 10.1
PARTS_Z = 13.7                   # tops of the USB-C, buttons, ESP32 module, microSD (STEP)
HDR_Z = 18.4                     # tops of the PH2.0 headers (STEP)

# The one number that sets the slab's depth: glass face -> the top of the wires leaving the header plugs, measured on
# the board with the J9 and H1 leads plugged in and the wires bent tight (row A: 22.5; the estimate was 23.9). The
# plugs stand PLUG_PROUD past the header tops (estimate) and the wires bend over within WIRE_BEND (what is left).
DEPTH = 22.5
PLUG_PROUD = 2.0
WIRE_BEND = DEPTH - HDR_Z - PLUG_PROUD           # 2.1

# header row on the PCB's left edge (seen from the back): x span, and each header's y span (STEP)
HDR_X = (-50.42, -45.40)
HDR_Y = {"J9 POWER": (17.97, 23.97), "J7 RS485": (11.71, 17.71), "J6 CAN": (5.47, 11.47),
         "J8 GPIO": (-2.59, 5.41), "H1 I2C": (-12.66, -2.66), "H3 UART2": (-22.89, -12.89)}

# ESP32-S3-WROOM-1 module, top right; its PCB antenna is the end of the module at the PCB's top edge (STEP)
MODULE_X = (34.70, 52.70)
ANT_X = MODULE_X
ANT_Y = (40.45, 47.30)

# Parts on the PCB's top edge that stand past it (STEP), as x span, the y of their top, and z span. Ryan's first bezel
# print (2026-12-21) was tight on BOOT / RESET and on the module's antenna end. BOOT and RESET are edge-actuated: their
# plungers point up out of the PCB's top edge to y 47.89 (z 11.5-12.5), 0.35 past where the first print's wall was, so
# the wall was pressing them. The UART switch's lever stands to 47.74, the module's antenna end to 47.30.
TOP_PARTS = {"UART switch": ((-19.26, -10.26), 47.74, (7.2, 13.6)),
             "BOOT": ((-7.17, -1.07), 47.89, (7.15, 13.7)),
             "RESET": ((3.93, 10.03), 47.89, (7.15, 13.7)),
             "ESP32 module": (MODULE_X, 47.30, (10.13, 13.3))}

# USB-C receptacles on the PCB's right edge, facing right (not used in the slab: power comes in on J9)
USB_X = (47.43, 55.03)
USB_Y = {"USB": (7.07, 16.0), "UART1": (-8.03, 0.91)}

# The touch panel's and the LCD's flex cables wrap round the bracket's bottom edge near the middle and run up its back
# to the PCB (STEP): the region they take, as one box. They stand 1.74 below the bracket's bottom edge (STEP), so
# that is kept relative to the measured bracket. The glass's side overhangs are clear of everything.
FLEX_X = (-13.3, 12.2)
FLEX_Y = (PANEL_Y[0] - 1.74, -11.2)
FLEX_Z = (1.1, 11.4)

# The panel's four M3 mounting points on the bracket's back (drawing: 126.20 x 65.65 apart, the top-left one, seen from
# the back, 31.85 from the glass's L edge and 7.94 + 13.64 from its T edge). In the STEP they are stamped tabs level with
# the bracket's back (PANEL_Z) with a plate 3.0 in front of them (z 5.5): a screw may go in at most to M3_TIP_MIN.
M3_X = (-GLASS_W / 2 + 31.85, -GLASS_W / 2 + 31.85 + 126.20)   # -64.63, 61.57
M3_Y = (GLASS_H / 2 - 21.58, GLASS_H / 2 - 21.58 - 65.65)      # 33.76, -31.89
PANEL_M3 = [(x, y) for x in M3_X for y in M3_Y]
M3_TIP_MIN = 6.0
# the controller PCB's four M2.5 screws (drawing: 58.00 x 49.00 apart, 29.10 right of and 5.85 below the top-left M3)
PCB_M25 = [(M3_X[0] + 29.10 + dx, M3_Y[0] - 5.85 - dy) for dx in (0.0, 58.0) for dy in (0.0, 49.0)]

# estimate for the stability check (weigh it)
MASS_G = 230.0
