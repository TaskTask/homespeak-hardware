# Copyright (c) 2026 TaskTask LLC
# SPDX-License-Identifier: MIT
"""Fasteners used, in one place. Measure the inserts with calipers and correct INSERT_OD / INSERT_LEN here;
every insert hole (base inserts in the plinth body, tongue inserts in the back cover) follows.

- Heat-set inserts: M3, 5 mm OD (the common size). Hole = OD - 0.4 across, insert length + 0.5 deep (the usual for
  5 mm OD M3 inserts), then a smaller screw-tip relief so a screw that runs past the insert never bottoms out.
- Screws: M3 button head, ISO 7380 (head 5.7 across, 1.65 tall). Heads sit in flat-bottomed counterbores.
"""

# M3 heat-set insert (measure and correct)
INSERT_OD = 5.0
INSERT_LEN = 6.0
INSERT_HOLE_D = INSERT_OD - 0.4       # 4.6
INSERT_HOLE_L = INSERT_LEN + 0.5      # 6.5
TIP_RELIEF_D = 3.2                    # beyond the insert hole: room for the screw tip
TIP_RELIEF_L = 2.5
INSERT_WALL = 1.5                     # min plastic round each insert hole

# M3 button head, ISO 7380
M3_CLR_D = 3.4
BH_HEAD_D, BH_HEAD_H = 5.7, 1.65
BH_CBORE_D = BH_HEAD_D + 0.5          # 6.2: 0.25 a side
BH_CBORE_H = 2.0                      # head 1.65 sits 0.35 below the surface
MIN_UNDER_HEAD = 2.0                  # plastic between the head seat and the far face
BRIDGE_LAYER = 0.2                    # stacked-bridge layer height (print at 0.2 mm layers)

# --- insert seats (2026-12-17, parts family) ---
# The joint between every display enclosure and every plinth (the tongue's two inserts, joint.py) always uses the
# default 5 mm x 6 M3 insert above. The plinths' own inserts (base screws, the full plinth's board bosses) can be
# built for another seat with NS_PLINTH_INSERT=<name> in the environment, e.g. NS_PLINTH_INSERT=4.2x4: the hole is
# OD - 0.4 across and the insert's length + 0.5 deep, as for the 5 mm ones, and the screw lengths follow
# (plinth_screw_len()). The 4.2 mm seat assumes a 4.0 mm-long insert (Ryan has several lengths: measure the ones
# used and add or correct an entry here).
import os as _os

INSERT_SEATS = {"5x6": (5.0, 6.0), "4.2x4": (4.2, 4.0)}
PLINTH_INSERT = _os.environ.get("NS_PLINTH_INSERT", "5x6")
PLINTH_INSERT_OD, PLINTH_INSERT_LEN = INSERT_SEATS[PLINTH_INSERT]
if PLINTH_INSERT == "5x6":                     # the default follows INSERT_OD / INSERT_LEN if those are corrected
    PLINTH_INSERT_OD, PLINTH_INSERT_LEN = INSERT_OD, INSERT_LEN
PLINTH_INSERT_HOLE_D = PLINTH_INSERT_OD - 0.4
PLINTH_INSERT_HOLE_L = PLINTH_INSERT_LEN + 0.5
SCREW_LENGTHS = (6.0, 8.0, 10.0, 12.0, 16.0)   # M3 button heads on hand


def screw_len(clamped, insert_len, hole_l=None):
    """Longest stock M3 length that, after passing `clamped` mm of plastic under the head, runs through the whole
    insert and stops at least 0.5 short of the end of the tip relief (insert hole + TIP_RELIEF_L)."""
    hole_l = insert_len + 0.5 if hole_l is None else hole_l
    ok = [L for L in SCREW_LENGTHS if insert_len <= L - clamped <= hole_l + TIP_RELIEF_L - 0.5]
    assert ok, (clamped, insert_len)
    return max(ok)
