# Copyright (c) 2026 TaskTask LLC
# SPDX-License-Identifier: MIT
"""Bezel test plate: the slab's front frame, opening and peg standoffs only, for a dry fit of the board.

The glass sits flush with the bezel face (as on the marina stand): the opening is the full display-module outline
with a small gap, and the module's front face is level with the bezel's front face. Prints face-down.
Check: pegs line up with the holes, the glass is flush (not proud or sunk), the gap around the glass is even,
and the corner locators show the PCB outline. Engraved arrows on the back say which edge holds the USB-C port and the
BOOT/RST switches.
"""
import os
import sys

import cadquery as cq

import board as b

FRONT_T = 2.0            # frame plate thickness, from the glass face plane back
WALL, CLR = 2.4, 0.3     # future slab wall and PCB clearance
OUT_W = b.PCB_W + 2 * (CLR + WALL)
OUT_H = b.PCB_H + 2 * (CLR + WALL)
CORNER_R = 4.0
EDGE_CH = 0.6            # bed-side chamfer (front face prints on the bed)
# Opening = the thermostat case's display pocket (STEP), proven on this board: module 105.5 x 67.2 + gap.
WIN_W, WIN_H = 106.0, 68.1
WIN_R = 0.3              # the module has square corners and only 0.25 mm side gap
WIN_CH = 0.3             # tiny front-edge break on the opening so the gap reads as a clean line
STANDOFF_D, PEG_D, PEG_PROUD = 5.5, 2.6, 1.5
LOC_LEG, LOC_T = 8.0, 1.6   # corner locators just outside the PCB outline
ENGRAVE = 0.4

Z0 = b.Z_GLASS               # front face, flush with the glass


def _frame():
    f = (cq.Workplane("XY").workplane(offset=Z0).center(b.CX, b.CY)
         .rect(OUT_W, OUT_H).extrude(FRONT_T)
         .edges("|Z").fillet(CORNER_R)
         .faces("<Z").edges().chamfer(EDGE_CH))
    win = (cq.Workplane("XY").workplane(offset=Z0 - 1).center(b.CX, b.CY)
           .rect(WIN_W, WIN_H).extrude(FRONT_T + 2).edges("|Z").fillet(WIN_R))
    f = f.cut(win)
    # soften the window's front edge (on the bed) with the same chamfer
    f = f.faces("<Z").edges(cq.selectors.BoxSelector(
        (b.CX - WIN_W / 2 - 0.1, b.CY - WIN_H / 2 - 0.1, Z0 - 0.1),
        (b.CX + WIN_W / 2 + 0.1, b.CY + WIN_H / 2 + 0.1, Z0 + 0.1))).chamfer(WIN_CH)
    return f


def _pegs():
    s = None
    for x, y in b.hole_centers():
        p = (cq.Workplane("XY").workplane(offset=b.Z_GLASS).center(x, y)
             .circle(STANDOFF_D / 2).extrude(b.DISP_T)
             .faces(">Z").workplane().circle(PEG_D / 2).extrude(b.PCB_T + PEG_PROUD)
             .faces(">Z").edges().chamfer(0.4))
        s = p if s is None else s.union(p)
    return s


def _locators():
    s = None
    x0, x1 = -CLR, b.PCB_W + CLR
    y0, y1 = -CLR, b.PCB_H + CLR
    for cx, cy, sx, sy in ((x0, y0, 1, 1), (x1, y0, -1, 1), (x1, y1, -1, -1), (x0, y1, 1, -1)):
        h = b.Z_GLASS
        a = (cq.Workplane("XY").workplane(offset=h)
             .moveTo(cx - sx * LOC_T, cy - sy * LOC_T)
             .lineTo(cx + sx * LOC_LEG, cy - sy * LOC_T).lineTo(cx + sx * LOC_LEG, cy)
             .lineTo(cx, cy).lineTo(cx, cy + sy * LOC_LEG).lineTo(cx - sx * LOC_T, cy + sy * LOC_LEG)
             .close().extrude(-h))          # up to the PCB back face, z = 0
        s = a if s is None else s.union(a)
    return s


def _engrave(part):
    zf = Z0 + FRONT_T                    # back face of the frame
    def txt(s, x, y, size, rot):
        return (cq.Workplane("XY").workplane(offset=zf - ENGRAVE).center(x, y)
                .transformed(rotate=(0, 0, rot)).text(s, size, ENGRAVE + 0.01, combine=False, halign="center",
                                                       valign="center"))
    # side borders run from the frame edge to the opening (x < 8.6 and x > 114.6), clear of the corner posts
    usb = txt("USB", b.USB_X - 1.5, b.USB_Y, 3.0, 90)
    sw = txt("BOOT/RST", 1.5, (b.BOOT_Y[0] + b.RST_Y[1]) / 2, 2.6, 90)
    # USB-C reference: a notch in the outer edge at the port centre
    notch = (cq.Workplane("XY").workplane(offset=Z0 - 1)
             .center(b.USB_X + CLR + WALL, b.USB_Y).rect(2.0, b.USB_W).extrude(FRONT_T + 2))
    return part.cut(usb).cut(sw).cut(notch)


def build():
    return _engrave(_frame().union(_pegs()).union(_locators()))


def export(out_dir):
    os.makedirs(out_dir, exist_ok=True)
    part = build().translate((0, 0, -Z0))      # front face on the bed, z = 0
    path = os.path.join(out_dir, "nightstand_test_plate.stl")
    cq.exporters.export(part, path, tolerance=0.05, angularTolerance=0.1)
    return path, part


if __name__ == "__main__":
    print(export(sys.argv[1] if len(sys.argv) > 1 else "out")[0])
