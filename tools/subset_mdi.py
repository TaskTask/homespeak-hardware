#!/usr/bin/env python3
# Copyright (c) 2026 TaskTask LLC
# SPDX-License-Identifier: MIT
"""Build assets/mdi_subset.ttf: the icons in assets/mdi_subset.txt plus every MDI codepoint the
firmware draws itself (0xF0xxx constants under src/), cut from assets/mdi.ttf.

For boards with 4 MB flash (env crowpanel-7), where the full 1.3 MB icon font does not fit next to
two OTA app slots. Needs fontTools: pip install fonttools.

    python tools/subset_mdi.py            # writes assets/mdi_subset.ttf
"""
import pathlib
import re
import sys

from fontTools import subset
from fontTools.ttLib import TTFont

ROOT = pathlib.Path(__file__).resolve().parent.parent
FULL = ROOT / "assets" / "mdi.ttf"
LIST = ROOT / "assets" / "mdi_subset.txt"
OUT = ROOT / "assets" / "mdi_subset.ttf"


def wanted_names():
    names = []
    for line in LIST.read_text().splitlines():
        line = line.split("#", 1)[0]
        names.extend(line.split())
    return names


def firmware_codepoints():
    cps = set()
    for path in (ROOT / "src").rglob("*"):
        if path.suffix not in (".cpp", ".h"):
            continue
        for m in re.finditer(r"0x[Ff]([0-1][0-9A-Fa-f]{3})\b", path.read_text()):
            cps.add(int("F" + m.group(1), 16))
    return cps


def main():
    font = TTFont(FULL)
    by_name = {name: cp for cp, name in font.getBestCmap().items()}
    names = wanted_names()
    missing = sorted(n for n in set(names) if n not in by_name)
    if missing:
        print("not in mdi.ttf (skipped):", " ".join(missing), file=sys.stderr)
    cps = {by_name[n] for n in names if n in by_name}
    own = {cp for cp in firmware_codepoints() if cp in font.getBestCmap()}
    cps |= own

    opts = subset.Options()
    opts.layout_features = []
    opts.hinting = False
    opts.glyph_names = False
    opts.notdef_outline = True
    opts.name_IDs = ["*"]  # keep the licence and font names
    sub = subset.Subsetter(opts)
    sub.populate(unicodes=sorted(cps))
    sub.subset(font)
    font.save(OUT)
    print(f"{OUT.relative_to(ROOT)}: {len(cps)} icons ({len(own)} from src/), {OUT.stat().st_size:,} bytes")


if __name__ == "__main__":
    main()
