# Copyright (c) 2026 TaskTask LLC
# SPDX-License-Identifier: MIT
"""Joint J1: the one joint between every display enclosure and every plinth of the parts family
(docs/parts-family.md). It is the 4.3-inch back cover's tongue in the plinth's slot, as printed, written down here as
the interface both sides must meet. The geometry itself stays where it was built (the tongue in slab.py, the slot,
seat cut, passage, screw lines, lead-in and access holes in plinth.py); this module names the numbers, the limits,
and the checks' helpers, so a new enclosure or plinth can be held against it.

Display side: a back cover's tongue (TONGUE_*) with two M3 heat-set inserts (5 x 6, INSERT_X), the cable channel
open on its front face (CHANNEL_X), and the seat band: the enclosure's bottom edge, SEAT_T deep from its back face,
along its whole flat bottom edge (at least SEAT_W_MIN).

Plinth side, measured down from the plinth's top face (the same on every height): the slot (tongue + SLOT_CLR a side),
the seat cut across the full width, the passage under the channel, the two screw lines (clearance hole, counterbore,
DRIVER_D clear out through the underside), and on new plinths the slot lead-in and the base's access holes.
"""
import math

import board as b
import hardware as hw
import plinth as pl
import slab as s

TILT = b.TILT                                         # 20 degrees back
# tongue (display side)
TONGUE_W = s.TONGUE_X1 - s.TONGUE_X0                  # 97.25
TONGUE_D = s.TONGUE_D                                 # 10.0 below the seat face
TONGUE_T = s.TONGUE_Z1 - s.TONGUE_Z0                  # 12.0, from the back face forward
INSERT_X = tuple(x - b.CX for x in s.INSERT_X)        # -27, +27 (desk X is the negative of these: symmetric)
INSERT_OD, INSERT_LEN = hw.INSERT_OD, hw.INSERT_LEN   # always the 5 x 6 M3 insert (NS_PLINTH_INSERT doesn't apply)
INSERT_FROM_BACK = s.Z_BO - s.INSERT_Z                # 6.0: centred in the tongue's thickness
CHANNEL_W = s.CHAN_X1 - s.CHAN_X0                     # 13.0
CHANNEL_X = tuple(sorted((-(s.CHAN_X0 - b.CX), -(s.CHAN_X1 - b.CX))))   # desk X, -45.6 .. -32.6 (left from the front)
SEAT_T = s.SLAB_T                                     # 14.9: the seat band's depth from the back face
SEAT_W_MIN = s.OW - 2 * s.CORNER_R                    # 126.65: the 4.3-inch slab's flat bottom edge (the narrowest)
# plinth side
SLOT_CLR = pl.SLOT_CLR                                # 0.2 a side and past the tongue's end
PASSAGE = (CHANNEL_W + 2 * pl.PASS_CLR, TONGUE_T + 2 * SLOT_CLR)   # 13.6 x 12.4
SCREW_L = pl.SCREW_L                                  # M3 x 12 button head
CBORE_D = pl.CBORE_D                                  # 6.5, flat floor square to the screw
CBORE_BELOW_TONGUE = pl.SCREW_L - pl.BITE             # 5.0 (4.8 of plastic + the 0.2 gap)
DRIVER_D = 6.4                                        # kept clear along each screw axis, out through the underside
ACCESS_D = pl.ACCESS_D                                # 7.0 through the base, on new plinths
LEAD_IN = 0.6                                         # x 45 degrees on the slot mouth, on new plinths
# limits
WALL_MIN = 2.5                                        # plinth wall beside the slot
PLINTH_W_MIN = TONGUE_W + 2 * SLOT_CLR + 2 * WALL_MIN            # 102.65
PLINTH_W_MAX = 122.0                                  # SEAT_W_MIN less 2.3 a side: the seat band fills the cut
PLINTH_H_MIN = 25.0                                   # the counterbore floor stays 1 mm over the base (see below)


def seat_points():
    """(back, front) of the seat band's bottom line, desk (Y, Z), for the current plinth height."""
    q0 = pl.to_desk_pt((b.CX, s.OY0, s.Z_BO))
    q1 = pl.to_desk_pt((b.CX, s.OY0, s.Z_F))
    return (q0.y, q0.z), (q1.y, q1.z)


def seat_sink():
    """How far the seat band's front-bottom edge sits below the plinth top (2.2 on every plinth)."""
    return pl.P_H - seat_points()[1][1]


def cbore_below_top():
    """Counterbore floor below the plinth top (19.4 on every plinth)."""
    return pl.P_H - pl.screw_lines()[0][0].z


def driver_lines(d=DRIVER_D, length=80.0):
    """Cylinders of diameter d along both screw axes, from the counterbore floor out through the underside."""
    out = None
    for cb, dv in pl.screw_lines():
        c = pl._cyl_axis(d / 2, length, cb, dv)
        out = c if out is None else out.union(c)
    return out


def tongue_region():
    """A box (board frame) round everything of a back cover below its seat face: the tongue, for identity checks."""
    c = 1.0
    return s._box(s.TONGUE_X0 - c, s.TONGUE_X1 + c, s.TONGUE_Y0 - c, s.OY0 - 0.3, s.TONGUE_Z0 - c,
                         s.TONGUE_Z1 + c)


assert abs(PLINTH_W_MAX - (SEAT_W_MIN - 2 * 2.3)) < 0.1
assert math.isclose(INSERT_FROM_BACK, 6.0)
