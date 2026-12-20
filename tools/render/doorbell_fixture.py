#!/usr/bin/env python3
# Copyright (c) 2026 TaskTask LLC
# SPDX-License-Identifier: MIT
"""Writes test/fixtures/doorbell.jpg: a made-up porch for the doorbell page's snapshot (tools/render/pages.txt).

An 800x450 baseline JPEG, as the add-on sends a 16:9 camera to an 800x480 panel. Drawn, not photographed, so
no real doorstep is in the repository. Needs Pillow; run from the repository root.
"""
from PIL import Image, ImageDraw, ImageFilter

W, H = 800, 450
img = Image.new("RGB", (W, H))
d = ImageDraw.Draw(img)
for y in range(H):  # evening sky to porch floor
    t = y / H
    d.line([(0, y), (W, y)], fill=(int(40 + 60 * t), int(60 + 50 * t), int(90 + 20 * t)))
d.rectangle([0, 330, W, H], fill=(96, 84, 72))                      # porch boards
for x in range(0, W, 40):
    d.line([(x, 330), (x - 60, H)], fill=(80, 70, 60), width=2)
d.rectangle([520, 60, 700, 330], fill=(120, 40, 36))                # front door
d.rectangle([536, 76, 684, 190], outline=(90, 28, 26), width=6)
d.rectangle([536, 206, 684, 314], outline=(90, 28, 26), width=6)
d.ellipse([660, 190, 676, 206], fill=(212, 175, 55))                 # knob
d.rectangle([140, 90, 330, 230], fill=(230, 200, 120))              # lit window
d.line([(235, 90), (235, 230)], fill=(70, 60, 50), width=6)
d.line([(140, 160), (330, 160)], fill=(70, 60, 50), width=6)
d.ellipse([372, 120, 452, 205], fill=(200, 160, 130))               # a visitor
d.rounded_rectangle([340, 200, 484, 420], radius=40, fill=(40, 90, 140))
d.rectangle([396, 250, 460, 300], fill=(170, 130, 80))              # parcel
img = img.filter(ImageFilter.GaussianBlur(1))
img.save("test/fixtures/doorbell.jpg", "JPEG", quality=70, optimize=False, progressive=False, subsampling=2)
