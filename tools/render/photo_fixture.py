#!/usr/bin/env python3
# Copyright (c) 2026 TaskTask LLC
# SPDX-License-Identifier: MIT
"""Writes test/fixtures/photo.jpg: a made-up landscape for the photo page's snapshot (tools/render/pages.txt).

An 800x480 baseline JPEG with the dark band along the bottom, as Homespeak sends a photo to the 800x480 boards.
Drawn, not photographed: no family photo is ever in this repository. Needs Pillow; run from the repository root.
"""
from PIL import Image, ImageDraw, ImageFilter

W, H = 800, 480
img = Image.new("RGB", (W, H))
d = ImageDraw.Draw(img)
for y in range(H):  # sky to meadow
    t = y / H
    d.line([(0, y), (W, y)], fill=(int(110 + 90 * t), int(160 + 40 * t), int(220 - 120 * t)))
d.polygon([(0, 300), (180, 140), (330, 280), (470, 120), (640, 260), (800, 170), (800, 480), (0, 480)],
          fill=(70, 100, 120))                                           # mountains
d.polygon([(130, 186), (180, 140), (226, 184)], fill=(235, 240, 245))     # snow
d.polygon([(425, 166), (470, 120), (516, 164)], fill=(235, 240, 245))
d.rectangle([0, 330, W, H], fill=(80, 140, 70))                          # meadow
d.ellipse([620, 40, 700, 120], fill=(255, 236, 160))                     # sun
for x in range(30, W, 90):                                               # trees
    d.polygon([(x, 380), (x + 22, 300), (x + 44, 380)], fill=(40, 90, 50))
img = img.filter(ImageFilter.GaussianBlur(1))
band = Image.new("L", (1, 120))
for y in range(120):
    band.putpixel((0, y), int(255 * 0.55 * (y / 119) ** 1.4))
mask = Image.new("L", (W, H), 0)
mask.paste(band.resize((W, 120)), (0, H - 120))
img = Image.composite(Image.new("RGB", (W, H)), img, mask)
img.save("test/fixtures/photo.jpg", "JPEG", quality=70, optimize=True, progressive=False, subsampling=2)
