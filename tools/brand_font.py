#!/usr/bin/env python3
# Copyright (c) 2026 TaskTask LLC
# SPDX-License-Identifier: MIT
"""Build assets/brand_wordmark.ttf: the letters of the "Homespeak" wordmark in Nunito ExtraBold.

The Homespeak brand (homespeak.app) sets its name in a rounded display face; Nunito is the free one it names.
Only the wordmark's letters are kept (about 3 KB), so the 4 MB CrowPanel's OTA slot can carry it. Nunito is
under the SIL Open Font License 1.1 (assets/LICENSE-nunito.txt). Needs fontTools: pip install fonttools.

    curl -LO "https://github.com/google/fonts/raw/main/ofl/nunito/Nunito%5Bwght%5D.ttf"
    python tools/brand_font.py "Nunito[wght].ttf"        # writes assets/brand_wordmark.ttf
"""
import pathlib
import sys

from fontTools import subset
from fontTools.ttLib import TTFont
from fontTools.varLib import instancer

ROOT = pathlib.Path(__file__).resolve().parent.parent
OUT = ROOT / "assets" / "brand_wordmark.ttf"
TEXT = "Homespeak"
WEIGHT = 800  # ExtraBold


def main():
    if len(sys.argv) != 2:
        sys.exit(__doc__)
    font = TTFont(sys.argv[1])
    if "fvar" in font:
        font = instancer.instantiateVariableFont(font, {"wght": WEIGHT})
    opts = subset.Options()
    opts.layout_features = ["kern"]
    opts.name_IDs = [0, 1, 2, 3, 4, 5, 6, 13, 14]  # keep the copyright and licence notices
    opts.notdef_outline = False
    opts.hinting = False
    sub = subset.Subsetter(opts)
    sub.populate(text=TEXT)
    sub.subset(font)
    font.save(OUT)
    print(f"{OUT}: {OUT.stat().st_size} bytes")


if __name__ == "__main__":
    main()
