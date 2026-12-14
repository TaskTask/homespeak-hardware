#!/usr/bin/env python3
"""Render the lab wall screen mockups in docs/lab-wall/ (800x480 PNG, the CrowPanel 7.0's panel).

Mockups only: sample data, drawn with the firmware's own fonts (assets/roboto_*.ttf, assets/mdi.ttf)
and theme colours, to show the proposed data cards (docs/lab-wall-screen.md) before any are built.

    pip install pillow fonttools && python tools/lab_mockups.py
"""
import math
import pathlib

from fontTools.ttLib import TTFont
from PIL import Image, ImageDraw, ImageFont

ROOT = pathlib.Path(__file__).resolve().parent.parent
OUT = ROOT / "docs" / "lab-wall"
W, H = 800, 480
SS = 2  # draw at 2x, then downsample, for smooth edges

# Theme (src/ui/theme.cpp): background, surface = background + 18, text, dim text, accent.
BG = (25, 28, 25)
SURFACE = (43, 46, 43)
SURFACE_HI = (55, 58, 55)
TEXT = (255, 255, 255)
DIM = (168, 168, 168)
FAINT = (110, 112, 110)
GRID = (60, 63, 60)
ACCENT = (3, 169, 244)
# Status colours: always drawn with an icon and a word, never colour alone.
GOOD = (10, 172, 35)
WARN = (251, 179, 21)
SERIOUS = (241, 138, 89)
CRIT = (220, 60, 61)

_cmap = {name: cp for cp, name in TTFont(ROOT / "assets" / "mdi.ttf").getBestCmap().items()}
_fonts = {}


def font(kind, px):
    key = (kind, px)
    if key not in _fonts:
        path = {"r": "roboto_regular.ttf", "m": "roboto_medium.ttf", "i": "mdi.ttf"}[kind]
        _fonts[key] = ImageFont.truetype(str(ROOT / "assets" / path), px * SS)
    return _fonts[key]


class Canvas:
    def __init__(self):
        self.img = Image.new("RGB", (W * SS, H * SS), BG)
        self.d = ImageDraw.Draw(self.img)

    def rect(self, x, y, w, h, fill, r=12):
        self.d.rounded_rectangle([x * SS, y * SS, (x + w) * SS - 1, (y + h) * SS - 1], r * SS, fill=fill)

    def text(self, x, y, s, px=20, kind="r", fill=TEXT, anchor="la"):
        self.d.text((x * SS, y * SS), s, font=font(kind, px), fill=fill, anchor=anchor)

    def width(self, s, px=20, kind="r"):
        return self.d.textlength(s, font=font(kind, px)) / SS

    def icon(self, x, y, name, px=24, fill=TEXT, anchor="la"):
        self.text(x, y, chr(_cmap[name]), px, "i", fill, anchor)

    def line(self, pts, fill, width=2):
        self.d.line([(x * SS, y * SS) for x, y in pts], fill=fill, width=width * SS, joint="curve")

    def poly(self, pts, fill):
        self.d.polygon([(x * SS, y * SS) for x, y in pts], fill=fill)

    def arc(self, box, start, end, fill, width):
        x0, y0, x1, y1 = box
        self.d.arc([x0 * SS, y0 * SS, x1 * SS, y1 * SS], start, end, fill=fill, width=width * SS)

    def save(self, name):
        OUT.mkdir(parents=True, exist_ok=True)
        self.img.resize((W, H), Image.LANCZOS).save(OUT / name)


def mix(a, b, t):
    return tuple(round(a[i] + (b[i] - a[i]) * t) for i in range(3))


# ---------------------------------------------------------------- shared pieces


def header(c, title, page, pages, alerts, time_s="2:41", ampm="PM"):
    """Header strip: page title, page dots, alert badge, clock. 56 px."""
    c.text(20, 28, title, 26, "m", anchor="lm")
    dot_x = 400 - (pages - 1) * 9
    for i in range(pages):
        col = TEXT if i == page else FAINT
        c.d.ellipse([(dot_x + i * 18 - 4) * SS, (28 - 4) * SS, (dot_x + i * 18 + 4) * SS, (28 + 4) * SS], fill=col)
    x = 780
    c.text(x, 28, ampm, 16, "r", DIM, anchor="rm")
    x -= c.width(ampm, 16) + 6
    c.text(x, 28, time_s, 28, "m", anchor="rm")
    x -= c.width(time_s, 28, "m") + 22
    if alerts:
        label = f"{alerts} alert" + ("s" if alerts > 1 else "")
        bw = c.width(label, 18, "m") + 46
        c.rect(x - bw, 12, bw, 32, mix(BG, SERIOUS, 0.28), r=16)
        c.icon(x - bw + 12, 28, "alert", 20, SERIOUS, anchor="lm")
        c.text(x - 12, 28, label, 18, "m", TEXT, anchor="rm")
    else:
        label = "All OK"
        bw = c.width(label, 18, "m") + 46
        c.rect(x - bw, 12, bw, 32, mix(BG, GOOD, 0.25), r=16)
        c.icon(x - bw + 12, 28, "check-circle", 20, GOOD, anchor="lm")
        c.text(x - 12, 28, label, 18, "m", TEXT, anchor="rm")


def sparkline(c, x, y, w, h, values, color=ACCENT, fill=True, lo=None, hi=None):
    lo = min(values) if lo is None else lo
    hi = max(values) if hi is None else hi
    span = (hi - lo) or 1
    pts = [(x + w * i / (len(values) - 1), y + h - h * (v - lo) / span) for i, v in enumerate(values)]
    if fill:
        c.poly(pts + [(x + w, y + h), (x, y + h)], mix(SURFACE, color, 0.22))
    c.line(pts, color, 2)
    ex, ey = pts[-1]
    c.d.ellipse([(ex - 4) * SS, (ey - 4) * SS, (ex + 4) * SS, (ey + 4) * SS], fill=color, outline=SURFACE, width=2 * SS)


def stat_tile(c, x, y, w, h, label, value, unit, icon, trend=None, status=None, sub=None, vpx=44):
    c.rect(x, y, w, h, SURFACE)
    c.icon(x + 14, y + 14, icon, 22, DIM)
    c.text(x + 42, y + 16, label, 18, "r", DIM)
    vx = x + 16
    c.text(vx, y + 44, value, vpx, "m")
    c.text(vx + c.width(value, vpx, "m") + 6, y + 44 + vpx * 0.45, unit, 20, "r", DIM)
    if status:
        col, word, ic = status
        c.icon(x + w - 14, y + 14, ic, 22, col, anchor="ra")
    if sub:
        c.text(x + 16, y + h - 14, sub, 16, "r", DIM, anchor="ls")
    if trend:
        col = status[0] if status else ACCENT
        sparkline(c, x + 14, y + h - 44, w - 28, 30, trend, col)


def status_row(c, x, y, w, name, detail, state):
    col, word, ic = {
        "up": (GOOD, "Up", "check-circle"),
        "warn": (WARN, "Slow", "alert-circle"),
        "down": (CRIT, "Down", "close-circle"),
    }[state]
    c.icon(x, y, ic, 24, col, anchor="lm")
    c.text(x + 32, y, name, 20, "m" if state != "up" else "r", TEXT, anchor="lm")
    right = detail if state == "up" else f"{word} · {detail}"
    c.text(x + w, y, right, 17, "r", DIM if state == "up" else col, anchor="rm")


SERIES_24H = [22, 25, 21, 19, 18, 17, 18, 24, 35, 41, 38, 33, 30, 36, 44, 39, 31, 28, 26, 30, 27, 24, 23, 23]


def wave(n, base, amp, seed, trend=0.0):
    return [base + amp * (math.sin(i / 2.3 + seed) * 0.6 + math.sin(i / 0.9 + seed * 2) * 0.4) + trend * i for i in range(n)]


# ---------------------------------------------------------------- pages


def page_servers():
    c = Canvas()
    header(c, "Servers", 0, 3, 1)
    y, gap = 68, 12
    tw = (800 - 32 - 3 * gap) / 4
    tiles = [
        ("CPU", "23", "%", "cpu-64-bit", wave(24, 22, 8, 1), None, "pve-1 · 16 cores"),
        ("Memory", "71", "%", "memory", wave(24, 66, 3, 2, 0.2), (WARN, "High", "alert-circle"), "45.4 of 64 GB"),
        ("Storage", "48", "%", "harddisk", [40 + i * 0.35 for i in range(24)], None, "3.8 of 8 TB"),
        ("CPU temp", "54", "°C", "thermometer", wave(24, 52, 4, 3), None, "peak 61 °C"),
    ]
    for i, t in enumerate(tiles):
        stat_tile(c, 16 + i * (tw + gap), y, tw, 160, t[0], t[1], t[2], t[3], trend=t[4], status=t[5], sub=None)
    # Status list: VMs and containers, two columns.
    top = y + 160 + gap
    c.rect(16, top, 768, 480 - top - 16, SURFACE)
    c.text(32, top + 22, "VMs and containers", 18, "r", DIM, anchor="lm")
    c.text(768, top + 22, "11 of 12 up", 18, "m", TEXT, anchor="rm")
    rows = [
        ("home-assistant", "up 12 d", "up"), ("frigate", "up 12 d", "up"), ("nas-gateway", "up 30 d", "up"),
        ("pi-hole", "up 4 d", "up"), ("unifi", "up 30 d", "up"), ("plex", "since 02:10", "down"),
        ("immich", "up 6 d", "up"), ("mqtt", "up 30 d", "up"), ("grafana", "412 ms", "warn"),
        ("backup-runner", "up 2 d", "up"), ("dev-box", "up 1 d", "up"), ("vaultwarden", "up 30 d", "up"),
    ]
    colw = (768 - 48 - 32) / 2
    for i, (n, d, s) in enumerate(rows):
        col, row = divmod(i, 6)
        status_row(c, 32 + col * (colw + 32), top + 52 + row * 31, colw, n, d, s)
    c.save("01-servers.png")


def gauge(c, cx, cy, r, frac, value, unit, label, color, sub=None):
    start, sweep = 150, 240
    c.arc((cx - r, cy - r, cx + r, cy + r), start, start + sweep, GRID, 14)
    c.arc((cx - r, cy - r, cx + r, cy + r), start, start + sweep * frac, color, 14)
    c.text(cx, cy - 4, value, 38, "m", anchor="mm")
    c.text(cx, cy + 26, unit, 17, "r", DIM, anchor="mm")
    c.text(cx, cy + r + 4, label, 18, "r", DIM, anchor="mm")
    if sub:
        c.text(cx, cy + r + 26, sub, 15, "r", FAINT, anchor="mm")


def page_network():
    c = Canvas()
    header(c, "Network and storage", 1, 3, 1)
    # Trend card: WAN download, 24 h.
    x, y, w, h = 16, 68, 470, 200
    c.rect(x, y, w, h, SURFACE)
    c.icon(x + 14, y + 14, "download-network", 22, DIM)
    c.text(x + 42, y + 16, "Internet download · 24 h", 18, "r", DIM)
    c.text(x + 16, y + 44, "312", 44, "m")
    c.text(x + 16 + c.width("312", 44, "m") + 6, y + 64, "Mb/s", 20, "r", DIM)
    c.text(x + w - 16, y + 50, "peak 884", 16, "r", DIM, anchor="ra")
    c.text(x + w - 16, y + 72, "avg 221", 16, "r", DIM, anchor="ra")
    series = [v * 9 for v in SERIES_24H]
    px, py, pw, ph = x + 16, y + 104, w - 32, 72
    for gy in (0, 0.5, 1):
        c.line([(px, py + ph * gy), (px + pw, py + ph * gy)], GRID, 1)
    sparkline(c, px, py, pw, ph, series, ACCENT, lo=0, hi=max(series) * 1.05)
    c.text(px, py + ph + 6, "-24 h", 14, "r", FAINT)
    c.text(px + pw, py + ph + 6, "now", 14, "r", FAINT, anchor="ra")
    # Small stats beside it.
    sx, sw = 498, 286
    stat_tile(c, sx, 68, sw, 94, "Upload", "38", "Mb/s", "upload-network", vpx=36)
    stat_tile(c, sx, 174, sw, 94, "Wi-Fi clients", "47", "", "wifi", vpx=36)
    # Gauges: storage pools.
    y2 = 280
    c.rect(16, y2, 470, 184, SURFACE)
    c.text(32, y2 + 22, "Storage pools", 18, "r", DIM, anchor="lm")
    gauge(c, 96, y2 + 100, 52, 0.68, "68", "%", "tank", ACCENT, "5.4 of 8 TB")
    gauge(c, 251, y2 + 100, 52, 0.41, "41", "%", "backup", ACCENT, "3.3 of 8 TB")
    gauge(c, 406, y2 + 100, 52, 0.89, "89", "%", "nvme-fast", WARN, "1.8 of 2 TB")
    # Backups status list.
    c.rect(498, y2, 286, 184, SURFACE)
    c.text(514, y2 + 22, "Backups", 18, "r", DIM, anchor="lm")
    rows = [("Proxmox", "6 h ago", "up"), ("NAS offsite", "1 d ago", "up"), ("Photos", "3 d", "warn"),
            ("HA config", "4 h ago", "up")]
    for i, (n, d, s) in enumerate(rows):
        if s == "warn":
            col = WARN
            c.icon(514, y2 + 60 + i * 34, "alert-circle", 24, col, anchor="lm")
            c.text(546, y2 + 60 + i * 34, n, 20, "m", anchor="lm")
            c.text(768, y2 + 60 + i * 34, "Late · " + d, 17, "r", col, anchor="rm")
        else:
            status_row(c, 514, y2 + 60 + i * 34, 254, n, d, s)
    c.save("02-network-storage.png")


def page_cameras():
    c = Canvas()
    header(c, "Cameras and alerts", 2, 3, 3)
    # Cameras: status list with per-camera numbers.
    x, y, w, h = 16, 68, 372, 396
    c.rect(x, y, w, h, SURFACE)
    c.icon(x + 14, y + 22, "cctv", 22, DIM, anchor="lm")
    c.text(x + 42, y + 22, "Frigate cameras", 18, "r", DIM, anchor="lm")
    c.text(x + w - 16, y + 22, "5 of 6 live", 18, "m", anchor="rm")
    cams = [("Driveway", "5 fps · 14 today", "up"), ("Front door", "5 fps · 31 today", "up"),
            ("Back yard", "5 fps · 3 today", "up"), ("Garage", "5 fps · 0 today", "up"),
            ("Side gate", "offline 14 min", "down"), ("Shop", "2 fps · 1 today", "warn")]
    for i, (n, d, s) in enumerate(cams):
        ry = y + 62 + i * 40
        if s == "warn":
            c.icon(x + 16, ry, "alert-circle", 24, WARN, anchor="lm")
            c.text(x + 48, ry, n, 20, "m", anchor="lm")
            c.text(x + w - 16, ry, "Low fps · " + d.split(" · ")[0], 17, "r", WARN, anchor="rm")
        else:
            status_row(c, x + 16, ry, w - 32, n, d, s)
    # Footer stats inside the card.
    fy = y + h - 60
    c.line([(x + 16, fy - 10), (x + w - 16, fy - 10)], GRID, 1)
    for i, (lab, val) in enumerate([("Detections", "49"), ("Detector", "9 ms"), ("Recordings", "1.2 TB")]):
        cx = x + 16 + i * (w - 32) / 3
        c.text(cx, fy + 8, val, 24, "m")
        c.text(cx, fy + 38, lab, 14, "r", DIM)
    # Alerts list.
    ax, aw = 400, 384
    c.rect(ax, y, aw, h, SURFACE)
    c.icon(ax + 14, y + 22, "bell-alert", 22, DIM, anchor="lm")
    c.text(ax + 42, y + 22, "Problems", 18, "r", DIM, anchor="lm")
    alerts = [
        (CRIT, "close-circle", "Critical", "Side gate camera offline", "14 min · frigate"),
        (SERIOUS, "alert", "Serious", "nas: disk 3 SMART warning", "2 h · reallocated sectors 8"),
        (WARN, "alert-circle", "Warning", "Photos backup is late", "3 d since last run"),
    ]
    for i, (col, ic, word, title, sub) in enumerate(alerts):
        ry = y + 48 + i * 86
        c.rect(ax + 12, ry, aw - 24, 76, mix(SURFACE, col, 0.14), r=10)
        c.rect(ax + 12, ry, 6, 76, col, r=3)
        c.icon(ax + 30, ry + 24, ic, 24, col, anchor="lm")
        c.text(ax + 62, ry + 24, title, 20, "m", anchor="lm")
        c.text(ax + 62, ry + 54, f"{word} · {sub}", 16, "r", DIM, anchor="lm")
    ry = y + 48 + 3 * 86 + 8
    c.icon(ax + 30, ry + 18, "update", 22, DIM, anchor="lm")
    c.text(ax + 62, ry + 18, "4 updates available", 18, "r", DIM, anchor="lm")
    c.save("03-cameras-alerts.png")


def page_night():
    """What the screen does at night / with nobody there: off, unless a critical alert wakes it."""
    c = Canvas()
    c.img.paste((0, 0, 0), [0, 0, W * SS, H * SS])
    c.rect(150, 120, 500, 240, (30, 12, 12), r=18)
    c.icon(400, 180, "close-circle", 56, CRIT, anchor="mm")
    c.text(400, 246, "Side gate camera offline", 28, "m", anchor="mm")
    c.text(400, 284, "Critical · 14 min · tap to open Problems", 18, "r", DIM, anchor="mm")
    c.text(400, 330, "2:41 AM", 22, "r", FAINT, anchor="mm")
    c.save("04-night-wake-on-critical.png")


if __name__ == "__main__":
    page_servers()
    page_network()
    page_cameras()
    page_night()
    print("wrote", ", ".join(sorted(p.name for p in OUT.glob("*.png"))))
