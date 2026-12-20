# Copyright (c) 2026 TaskTask LLC
# SPDX-License-Identifier: MIT
"""Replays captured protocol 1.0 traffic through the protocol 2 reference encoder (p2enc.py) and checks the bytes
against the design's numbers (docs/protocol-2.md, 1.1).

    python3 -I tools/protocol2/p2replay.py CAPTURE.tsv [--prime PANEL=FILE ...]
    python3 -I tools/protocol2/p2replay.py --synthetic

CAPTURE.tsv is `mosquitto_sub -v -F '%U\\t%t\\t%l\\t%r\\t%p'` on cmnd/<panel>/CustomSend (see the design's appendix).
It holds house data: keep it out of the repo. A capture starts in the middle of things, so a page that was
already up has no header in it; --prime feeds a file of 1.0 lines to a panel's encoder first, without counting
it (the lab wall's pages are in test/fixtures/p2/lab_*.txt). By default homelab_display is primed with
lab_servers.txt, the page it showed during the design's capture.

--synthetic replays 20 minutes made up from the lab wall fixture (closet power every 3.5 s, a service detail every
40 s, one sparkline every 75 s: the design capture's rates), so the harness can run without house data.

Bytes are protocol 2 payloads plus a 2-byte WebSocket header each (server to client frames under 126 bytes are not
masked), against 1.0 payloads plus 36 bytes of MQTT header and topic. TLS is left out of both. Exits 1 if a check
fails.
"""
import os
import random
import sys
from collections import defaultdict

sys.path.insert(0, os.path.dirname(os.path.abspath(__file__)))
import p2enc  # noqa: E402

REPO = os.path.dirname(os.path.dirname(os.path.dirname(os.path.abspath(__file__))))
MQTT_OVERHEAD = 36
WS_HEADER = 2

# (panel, stream) -> the most protocol 2 may average per message, from the design's delta table (cbor avg) plus a
# little for the [slot, fid, value] form the firmware speaks. Streams that are absent are not checked.
DELTA_LIMITS = {
    ("homelab_display", "sectionUpd#0"): 14,
    ("homelab_display", "sectionUpd#1"): 26,
    ("homelab_display", "trendUpd#0"): 75,
}
# Steady state of the lab wall, all its messages after the first page load, per minute.
LAB_WALL_PER_MIN = 400


def stream_name(payload):
    kw, *f = payload.split("~")
    if kw in ("sectionUpd", "trendUpd") and f:
        return f"{kw}#{f[0]}"
    return kw


def replay(rows, primes):
    """rows: [(t, panel, payload)]. Returns per (panel, stream) stats and per panel totals."""
    screens = {}
    per = defaultdict(lambda: {"n": 0, "v1": 0, "p2": 0, "p2_msgs": 0, "loads": 0})
    t0 = t1 = None
    for t, panel, payload in rows:
        if panel not in screens:
            screens[panel] = p2enc.Screen()
            for line in primes.get(panel, []):
                screens[panel].feed(line)
            # The screen already holds what it showed before the capture.
            screens[panel].cached = {e[2] for e in screens[panel].pages.values()}
        t0 = t if t0 is None else min(t0, t)
        t1 = t if t1 is None else max(t1, t)
        msgs = screens[panel].feed(payload)
        s = per[(panel, stream_name(payload))]
        s["n"] += 1
        s["v1"] += len(payload.encode("utf-8")) + MQTT_OVERHEAD
        s["p2"] += sum(len(m) + WS_HEADER for m in msgs)
        s["p2_msgs"] += len(msgs)
        s["loads"] += sum(1 for m in msgs if m[1] in (p2enc.SHOW, p2enc.LAYOUT))
    minutes = max((t1 - t0) / 60.0, 1e-9) if t0 is not None else 1.0
    return per, minutes


def read_capture(path):
    rows = []
    for line in open(path, encoding="utf-8", newline="").read().split("\n"):
        parts = line.rstrip("\r").split("\t")
        if len(parts) < 5 or not parts[1].endswith("/CustomSend"):
            continue
        try:
            t = float(parts[0])
        except ValueError:
            t = float(len(rows))
        rows.append((t, parts[1].split("/")[1], parts[4]))
    return rows


def synthetic():
    """20 minutes of the lab wall's Servers page, the way the add-on sends it."""
    rng = random.Random(1214)
    lines = p2enc.read_lines(os.path.join(REPO, "test", "fixtures", "p2", "lab_servers.txt"))
    sec0 = next(l for l in lines if l.startswith("sectionUpd~0~")).split("~")
    sec1 = next(l for l in lines if l.startswith("sectionUpd~1~")).split("~")
    trends = [l.split("~") for l in lines if l.startswith("trendUpd~0~")]
    rows = []
    t = 0.0
    next_detail, next_trend = 40.0, 75.0
    while t < 20 * 60:
        t += 3.5
        sec0[10] = str(440 + rng.randrange(0, 70))  # closet power: the first item's value
        rows.append((t, "homelab_display", "~".join(sec0)))
        if t >= next_detail:
            next_detail += 40.0
            j = rng.randrange(0, int(sec1[6]))
            sec1[7 + 4 * j + 3] = rng.choice(["for 3 d", "for 4 d", "0.2 ms", "0.3 ms", "up"])
            rows.append((t, "homelab_display", "~".join(sec1)))
        if t >= next_trend:  # one sparkline every 75 s, in turn (16 in the design's 20 minutes)
            next_trend += 75.0
            tr = trends[int(t // 75) % len(trends)]
            pts = tr[5].split(",")
            tr[5] = ",".join(pts[1:] + [str(rng.randrange(0, 256))])
            rows.append((t, "homelab_display", "~".join(tr)))
        if int(t) % 60 < 4 and int(t - 3.5) % 60 >= 57:
            rows.append((t, "homelab_display", "time~9:%02d PM" % (int(t) // 60 % 60)))
    return rows


def main(argv):
    primes = {"homelab_display": p2enc.read_lines(os.path.join(REPO, "test", "fixtures", "p2", "lab_servers.txt"))}
    args = argv[1:]
    capture = None
    while args:
        a = args.pop(0)
        if a == "--prime" and args:
            panel, path = args.pop(0).split("=", 1)
            primes[panel] = p2enc.read_lines(path)
        elif a == "--synthetic":
            capture = "synthetic"
        else:
            capture = a
    if capture is None:
        print(__doc__)
        return 2
    rows = synthetic() if capture == "synthetic" else read_capture(capture)
    per, minutes = replay(rows, primes)
    print(f"Capture: {len(rows)} messages over {minutes:.1f} min ({capture})\n")
    print("| panel | stream | msgs | 1.0 B (with MQTT) | 2.0 B (with WS) | 1.0 avg | 2.0 avg | 2.0 msgs | page loads |")
    print("|---|---|---:|---:|---:|---:|---:|---:|---:|")
    totals = defaultdict(lambda: [0, 0])
    for (panel, stream), s in sorted(per.items()):
        n = s["n"]
        print(f"| {panel} | {stream} | {n} | {s['v1']} | {s['p2']} | {s['v1'] / n:.0f} | {s['p2'] / n:.1f} | "
              f"{s['p2_msgs']} | {s['loads']} |")
        totals[panel][0] += s["v1"]
        totals[panel][1] += s["p2"]
    print("\n| panel | 1.0 per min | 2.0 per min | reduction |")
    print("|---|---:|---:|---:|")
    for panel, (v1, v2) in sorted(totals.items()):
        print(f"| {panel} | {v1 / minutes / 1024:.2f} KB | {v2 / minutes / 1024:.2f} KB | "
              f"{100 * (1 - v2 / v1) if v1 else 0:.0f} % |")
    failed = []
    for key, limit in DELTA_LIMITS.items():
        s = per.get(key)
        if not s:
            continue
        # Averages over the messages that were deltas (a reload is counted under page loads, not here).
        avg = s["p2"] / max(s["p2_msgs"], 1) - WS_HEADER if s["loads"] == 0 else None
        if avg is not None and avg > limit:
            failed.append(f"{key[0]} {key[1]}: {avg:.1f} B a delta, over {limit}")
    if "homelab_display" in totals:
        lab = totals["homelab_display"][1] / minutes
        print(f"\nLab wall on 2.0: {lab:.0f} B a minute (check: at most {LAB_WALL_PER_MIN}; design ~300)")
        if lab > LAB_WALL_PER_MIN:
            failed.append(f"lab wall {lab:.0f} B a minute, over {LAB_WALL_PER_MIN}")
    for f in failed:
        print("FAIL:", f)
    print("\nAll checks pass." if not failed else "")
    return 1 if failed else 0


if __name__ == "__main__":
    sys.exit(main(sys.argv))
