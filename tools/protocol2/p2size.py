# Copyright (c) 2026 TaskTask LLC
# SPDX-License-Identifier: MIT
"""Protocol 2 size study: 1.0 payloads (fixtures, lab-wall capture, live MQTT capture) re-expressed as
layout (sent once, cached) + state (initial) + deltas, then encoded six ways.

Usage: python3 -I p2size.py <repo> <capture text.tsv>
"""
import json
import struct
import sys
from collections import defaultdict

REPO, CAP = sys.argv[1], sys.argv[2]

# ---------------------------------------------------------------- encoders
# A message is a list of values: int, str, bytes, or nested list.


def _plain(m):
    if isinstance(m, bytes):
        return list(m)
    if isinstance(m, list):
        return [_plain(x) for x in m]
    return m


def enc_json(m):
    if isinstance(m, list) and len(m) == 4 and m[0] in (1, 2, 3):
        m = ["LSD"[m[0] - 1]] + m[1:]
    return json.dumps(_plain(m), separators=(",", ":"), ensure_ascii=False).encode()


def _mp_int(v):
    if 0 <= v < 128:
        return bytes([v])
    if -32 <= v < 0:
        return struct.pack("b", v)
    if 0 <= v < 256:
        return b"\xcc" + bytes([v])
    if 0 <= v < 65536:
        return b"\xcd" + struct.pack(">H", v)
    if -128 <= v < 128:
        return b"\xd0" + struct.pack("b", v)
    if -32768 <= v < 32768:
        return b"\xd1" + struct.pack(">h", v)
    return b"\xd2" + struct.pack(">i", v)


def enc_msgpack(m):
    if isinstance(m, bool):
        return b"\xc3" if m else b"\xc2"
    if isinstance(m, int):
        return _mp_int(m)
    if isinstance(m, str):
        b = m.encode()
        n = len(b)
        h = bytes([0xA0 | n]) if n < 32 else (b"\xd9" + bytes([n]) if n < 256 else b"\xda" + struct.pack(">H", n))
        return h + b
    if isinstance(m, bytes):
        n = len(m)
        return (b"\xc4" + bytes([n]) if n < 256 else b"\xc5" + struct.pack(">H", n)) + m
    if isinstance(m, list):
        n = len(m)
        h = bytes([0x90 | n]) if n < 16 else b"\xdc" + struct.pack(">H", n)
        return h + b"".join(enc_msgpack(x) for x in m)
    raise TypeError(m)


def _cbor_head(major, n):
    if n < 24:
        return bytes([major << 5 | n])
    if n < 256:
        return bytes([major << 5 | 24, n])
    if n < 65536:
        return bytes([major << 5 | 25]) + struct.pack(">H", n)
    return bytes([major << 5 | 26]) + struct.pack(">I", n)


def enc_cbor(m):
    if isinstance(m, bool):
        return b"\xf5" if m else b"\xf4"
    if isinstance(m, int):
        return _cbor_head(0, m) if m >= 0 else _cbor_head(1, -1 - m)
    if isinstance(m, str):
        b = m.encode()
        return _cbor_head(3, len(b)) + b
    if isinstance(m, bytes):
        return _cbor_head(2, len(m)) + m
    if isinstance(m, list):
        return _cbor_head(4, len(m)) + b"".join(enc_cbor(x) for x in m)
    raise TypeError(m)


def _varint(v):
    out = bytearray()
    while True:
        b = v & 0x7F
        v >>= 7
        if v:
            out.append(b | 0x80)
        else:
            out.append(b)
            return bytes(out)


def enc_bin(m):
    """Schema'd binary: the reader knows each position's type, so no type tags. ints zigzag varint,
    strings and blobs varint length + bytes, lists varint count."""
    if isinstance(m, bool):
        return b"\x01" if m else b"\x00"
    if isinstance(m, int):
        return _varint((m << 1) ^ (m >> 63))
    if isinstance(m, str):
        b = m.encode()
        return _varint(len(b)) + b
    if isinstance(m, bytes):
        return _varint(len(m)) + m
    if isinstance(m, list):
        return _varint(len(m)) + b"".join(enc_bin(x) for x in m)
    raise TypeError(m)


def enc_text(m):
    if m[0] == 3:  # delta: D~page~seq~slot.field=value~...
        parts = ["D", str(m[1]), str(m[2])]
        for slot, fid, v in m[3]:
            if isinstance(v, bytes):
                v = ",".join(str(b) for b in v)
            parts.append(f"{slot}.{fid}={v}")
        return "~".join(parts).encode()
    m = ["LSD"[m[0] - 1]] + m[1:]
    return _enc_text_flat(m)


def _enc_text_flat(m):
    """Compact tilde text, the 1.0 style: fields joined by '~', a list as its count then its fields,
    ints in decimal (icons and colours in hex), blobs (trend points) as base-36 pairs? No: plain
    comma-separated decimals, as 1.0 does, so it stays readable in mosquitto_sub."""
    def flat(x):
        if isinstance(x, bool):
            return ["1" if x else "0"]
        if isinstance(x, int):
            return [str(x)]
        if isinstance(x, str):
            return [x]
        if isinstance(x, bytes):
            return [",".join(str(b) for b in x)]
        out = [str(len(x))]
        for y in x:
            out += flat(y)
        return out
    return "~".join(flat(m)).encode()


def enc_json_keyed(m):
    """What a straightforward 'JSON 2.0' would look like: objects with short keys (the screen-platform
    plan's {"v":"2.0","t":...}). Built from the positional message by naming positions."""
    return json.dumps(_keyed(m), separators=(",", ":"), ensure_ascii=False).encode()


def _keyed(m):
    if isinstance(m, list):
        if len(m) == 4 and m[0] in (1, 2, 3) and isinstance(m[3], list) and isinstance(m[1], int):
            return {"v": "2.0", "t": "LSD"[m[0] - 1], "p": m[1], "r": m[2], "d": _keyed(m[3])}
        if all(not isinstance(x, list) for x in m):
            return {"f%d" % i: (list(x) if isinstance(x, bytes) else x) for i, x in enumerate(m)}
        return [_keyed(x) for x in m]
    if isinstance(m, bytes):
        return list(m)
    return m


ENCODINGS = [("json-keyed", enc_json_keyed), ("json-array", enc_json), ("tilde-text", enc_text),
             ("cbor", enc_cbor), ("msgpack", enc_msgpack), ("binary", enc_bin)]

# ---------------------------------------------------------------- 1.0 -> layout/state


def icon_code(field):
    """An NSPanel private-use glyph -> 16-bit MDI index (cp - 0xF0000 after the add-on's mapping).
    The mapping does not change sizes, so the private-use code point stands in for it."""
    if not field:
        return 0
    cp = ord(field[0])
    return cp & 0xFFFF if len(field) == 1 and cp >= 0xE000 else -1  # -1: text in the icon slot


def color_code(field):
    try:
        return int(field)
    except ValueError:
        return 0xFFFF


TYPE_CODES = {"light": 1, "switch": 2, "shutter": 3, "button": 4, "text": 5, "input_sel": 6, "number": 7,
              "fan": 8, "media_pl": 9, "timer": 10, "delete": 0}
STATE_CODES = {"up": 0, "warn": 1, "down": 2, "unknown": 3, "critical": 3, "serious": 2, "warning": 1, "note": 0}


def lvl(s):
    try:
        return int(s)
    except ValueError:
        return -1


def nav_static(f, at):
    # type~entity~icon~color~name~value: the entity (navigate.<card>) becomes a page index in 2.0.
    return 0 if f[at] == "delete" else 1


def list_page(f):
    """cardGrid/cardEntities entityUpd fields (after the keyword)."""
    title = f[0]
    items = []
    i = 13
    while i + 6 <= len(f):
        items.append(f[i:i + 6])
        i += 6
    layout = [title, nav_static(f, 1), nav_static(f, 7),
              [[TYPE_CODES.get(it[0], 15), it[4]] for it in items]]
    state = [[slot, icon_code(it[2]), color_code(it[3]), it[5]] for slot, it in enumerate(items)]
    return layout, state


def thermo_page(f):
    # 1 title + 12 nav + entity, current, target, state, min, max, step + 8x4 modes + 6 labels/flags
    title = f[0]
    b = 13
    entity, current, target, state, mn, mx, step = f[b:b + 7]
    modes = [f[b + 7 + 4 * k:b + 11 + 4 * k] for k in range(8)]
    tail = f[b + 39:]
    layout = [title, nav_static(f, 1), nav_static(f, 7), lvl(mn), lvl(mx), lvl(step),
              [[icon_code(m[0]), m[3]] for m in modes if m and m[0]], tail[:4]]
    st = [current, lvl(target), state, [1 if m[2] == "1" else 0 for m in modes if m and m[0]],
          [color_code(m[1]) for m in modes if m and m[0]]]
    return layout, [st]


def data_header(f):
    # title~prev nav(6)~next nav(6)~layout~page~pages~problems~level~target~n~types...
    layout = [f[0], nav_static(f, 1), nav_static(f, 7), f[13], lvl(f[14]), lvl(f[15]), f[18:][1:]]
    state = [[lvl(f[16]) if f[16] else 0, lvl(f[17])]]
    return layout, state


SECTION_FIELDS = {"stats": 8, "status": 4, "gauge": 7, "alerts": 4, "trend": 8}


def data_section(f):
    """sectionUpd~i~type~title~summary~columns~n~items -> (section index, layout, state)."""
    idx, typ, title, summary, cols, n = int(f[0]), f[1], f[2], f[3], lvl(f[4]), int(f[5])
    k = SECTION_FIELDS[typ]
    items = [f[6 + k * j:6 + k * (j + 1)] for j in range(n)]
    if typ == "stats":   # entity~icon~label~value~unit~sub~level~trend
        lay = [[icon_code(it[1]), it[2], it[4], 1 if it[7] == "1" else 0] for it in items]
        st = [[it[3], it[5], lvl(it[6])] for it in items]
    elif typ == "status":  # entity~state~name~detail
        lay = [[it[2]] for it in items]
        st = [[STATE_CODES.get(it[1], 3), it[3]] for it in items]
    elif typ == "gauge":  # entity~name~value~unit~sub~permille~level
        lay = [[it[1], it[3]] for it in items]
        st = [[it[2], it[4], lvl(it[5]), lvl(it[6])] for it in items]
    elif typ == "trend":  # entity~icon~label~value~unit~stat1~stat2~level
        lay = [[icon_code(it[1]), it[2], it[4]] for it in items]
        st = [[it[3], it[5], it[6], lvl(it[7])] for it in items]
    else:  # alerts: the list itself is state
        lay = []
        st = [[STATE_CODES.get(it[1], 3), it[2], it[3]] for it in items]
    if typ == "alerts":
        return idx, [typ, title, cols], [summary, st]
    return idx, [typ, title, cols, lay], [summary, st]


def trend(f):
    idx, item, lo, hi, pts = int(f[0]), int(f[1]), f[2], f[3], f[4]
    vals = bytes(int(p) if p not in ("", "-1") else 255 for p in pts.split(",")) if pts else b""
    return idx, item, [lo, hi, vals]


# ---------------------------------------------------------------- messages


def msg_layout(page, lay):
    return [1, page, 0x1A2B3C4D, lay]


def msg_state(page, st):
    return [2, page, 1, st]


def msg_delta(page, changes):
    # changes: [[slot, field, value], ...]; seq keeps acks/backpressure honest
    return [3, page, 7, changes]


def sizes(m):
    return {name: len(enc(m)) for name, enc in ENCODINGS}


def show(rows, title):
    print(f"\n## {title}\n")
    cols = ["1.0"] + [n for n, _ in ENCODINGS]
    print("| what | " + " | ".join(cols) + " |")
    print("|---|" + "---:|" * len(cols))
    for label, v1, s in rows:
        print(f"| {label} | {v1} | " + " | ".join(str(s[n]) for n, _ in ENCODINGS) + " |")


def add(a, b):
    return {k: a.get(k, 0) + b.get(k, 0) for k in set(a) | set(b)}


# -------- page loads: fixtures and lab-wall


def read_lines(path):
    out = []
    for line in open(path, encoding="utf-8", newline="").read().split("\n"):
        line = line.rstrip("\n")
        if not line or line.startswith("#"):
            continue
        if line.startswith("@include "):
            out += read_lines(REPO + "/" + line[9:])
            continue
        if line.startswith("@"):
            out.append(line)
            continue
        out.append(line)
    return out


def page_loads():
    rows = []
    # bedroom (nightstand_dev and voice_dev): pages.txt fixtures
    pages = {
        "Home (cardGrid, 4 items)": ["pageType~cardGrid", None],
        "Bedroom grid (6)": "test/fixtures/grid_bedroom.txt",
        "Windows (cardEntities, 3)": "test/fixtures/entities_shades.txt",
        "Bedroom AC (cardThermo)": "test/fixtures/thermo_ac.txt",
        "Screensaver (weather)": "test/fixtures/screensaver.txt",
    }
    lines = read_lines(REPO + "/tools/render/pages.txt")
    home = next(l for l in lines if l.startswith("entityUpd~Bedroom~delete"))
    for label, src in pages.items():
        msgs = ["pageType~cardGrid", home] if src[0] == "pageType~cardGrid" else read_lines(REPO + "/" + src)
        msgs = [m for m in msgs if not m.startswith("@") and not m.startswith(("time~", "date~", "timeout~"))]
        v1 = sum(len(m.encode()) for m in msgs)
        lay_s, st_s = {}, {}
        for m in msgs:
            kw, *f = m.split("~")
            if kw == "entityUpd":
                lay, st = thermo_page(f) if "Thermo" in label else list_page(f)
                lay_s = sizes(msg_layout(1, lay))
                st_s = sizes(msg_state(1, st))
            if kw == "weatherUpdate":
                slots = [f[i:i + 6] for i in range(0, len(f) - 5, 6)]
                lay_s = sizes(msg_layout(0, [[s[4]] for s in slots]))
                st_s = sizes(msg_state(0, [[icon_code(s[2]), color_code(s[3]), s[5]] for s in slots]))
        rows.append((label, v1, lay_s, st_s))
    # lab wall: lab-wall.txt has the three cardData pages
    cur = None
    lab = {}
    for m in read_lines(REPO + "/tools/render/lab-wall.txt"):
        if m.startswith("@") or m.startswith("time~"):
            continue
        kw, *f = m.split("~")
        if kw == "entityUpd":
            cur = f[0]
            lab[cur] = {"v1": len("pageType~cardData"), "lay": [], "st": []}
            lay, st = data_header(f)
            lab[cur]["lay"].append(lay)
            lab[cur]["st"].append(st)
        if cur is None:
            continue
        lab[cur]["v1"] += len(m.encode())
        if kw == "sectionUpd":
            i, lay, st = data_section(f)
            lab[cur]["lay"].append(lay)
            lab[cur]["st"].append(st)
        if kw == "trendUpd":
            i, it, st = trend(f)
            lab[cur]["st"].append([i, it, st])
    for title, d in lab.items():
        rows.append((f"Lab wall: {title} (cardData)", d["v1"], sizes(msg_layout(2, d["lay"])),
                     sizes(msg_state(2, d["st"]))))
    return rows


# -------- live deltas from the capture


def capture_deltas():
    """For each captured sectionUpd, the fields that changed since the last one of that section."""
    last = {}
    per = defaultdict(lambda: {"n": 0, "v1": 0, "p2": {}, "changes": 0, "mqtt_topic": 0})
    examples = {}
    for row in open(CAP, encoding="utf-8", newline="").read().split("\n"):
        parts = row.rstrip("\n").split("\t")
        if len(parts) < 5 or not parts[1].endswith("/CustomSend"):
            continue
        topic, payload = parts[1], parts[4]
        panel = topic.split("/")[1]
        kw, *f = payload.split("~")
        if kw == "sectionUpd":
            i, lay, st = data_section(f)
            key = (panel, "section", i)
            prev = last.get(key)
            last[key] = (lay, st)
            if prev is None or prev[0] != lay:
                continue  # first sight or a layout change: not a delta
            summary, items = st
            psum, pitems = prev[1]
            changes = []
            if summary != psum:
                changes.append([255, 0, summary])
            if len(items) != len(pitems):
                changes.append([254, 0, len(items)])
            for slot, (a, b) in enumerate(zip(items, pitems)):
                for fid, (x, y) in enumerate(zip(a, b)):
                    if x != y:
                        changes.append([i << 5 | slot, fid, x])
            label = f"{panel} sectionUpd#{i}"
        elif kw == "trendUpd":
            i, it, st = trend(f)
            key = (panel, "trend", i, it)
            prev = last.get(key)
            last[key] = st
            if prev is None:
                continue
            changes = [[i << 5 | it, 9, st[2]]]
            if st[0] != prev[0]:
                changes.append([i << 5 | it, 10, st[0]])
            if st[1] != prev[1]:
                changes.append([i << 5 | it, 11, st[1]])
            label = f"{panel} trendUpd#{i}"
        elif kw == "entityUpd" and len(f) >= 13 and (len(f) - 13) % 6 == 0:
            lay, st = list_page(f)
            key = (panel, "list", f[0])
            prev = last.get(key)
            last[key] = (lay, st)
            if prev is None or prev[0] != lay:
                continue  # a page load (or a new layout), not a delta
            changes = [[a[0], fid, x] for a, b in zip(st, prev[1]) for fid, (x, y) in enumerate(zip(a[1:], b[1:]), 1)
                       if x != y]
            label = f"{panel} entityUpd (same page again)"
        elif kw in ("time", "date"):
            label = f"{panel} {kw}"
            changes = [[253, 0, f[0]]]
        else:
            continue
        p = per[label]
        p["n"] += 1
        p["v1"] += len(payload.encode())
        p["changes"] += len(changes)
        p["p2"] = add(p["p2"], sizes(msg_delta(2, changes)))
        examples.setdefault(label, (payload, msg_delta(2, changes)))
    return per, examples


def main():
    rows = page_loads()
    print("## Page loads: 1.0 (pageType + entityUpd/sectionUpd/trendUpd, no time/date) vs 2.0 layout + state")
    cols = [n for n, _ in ENCODINGS]
    print("\n| page | 1.0 | " + " | ".join(f"{c} L+S" for c in cols) + " | binary S only |")
    print("|---|---:|" + "---:|" * (len(cols) + 1))
    for label, v1, lay, st in rows:
        print(f"| {label} | {v1} | " + " | ".join(f"{lay[c]}+{st[c]}" for c in cols) + f" | {st['binary']} |")
    per, ex = capture_deltas()
    print("\n## Live updates from the capture: total bytes, 1.0 vs 2.0 delta\n")
    print("| stream | msgs | fields changed/msg | 1.0 avg | " + " | ".join(f"{c} avg" for c in cols) + " |")
    print("|---|---:|---:|---:|" + "---:|" * len(cols))
    for label, p in sorted(per.items()):
        n = p["n"]
        print(f"| {label} | {n} | {p['changes'] / n:.1f} | {p['v1'] / n:.0f} | " +
              " | ".join(f"{p['p2'][c] / n:.0f}" for c in cols) + " |")
    print("\n## Examples\n")
    for label, (v1, d) in ex.items():
        print(f"- {label}\n  - 1.0: `{v1[:200]}`\n  - 2.0 text: `{enc_text(d).decode(errors='replace')}`"
              f"\n  - 2.0 binary: `{enc_bin(d).hex(' ')}`")


main()
