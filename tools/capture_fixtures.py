#!/usr/bin/env python3
# Copyright (c) 2026 TaskTask LLC
# SPDX-License-Identifier: MIT
"""Capture golden CustomSend fixtures from a running NSPanel Lovelace UI add-on.

The script plays the panel: it publishes events to tele/<panel>/RESULT and records
every payload the add-on sends to cmnd/<panel>/CustomSend, one per line, in arrival
order. A step ends after QUIET seconds with no new message.

The MQTT password is read from the NS_MQTT_PASS environment variable, or prompted
for; it is never taken from argv. Broker host names and IP addresses are scrubbed
from everything written.

Example:
  python3 tools/capture_fixtures.py --host BROKER --user LOGIN --panel nightstand_dev \
      --out test/fixtures
"""
import argparse
import getpass
import json
import os
import queue
import re
import sys
import time

QUIET_S = 3.0
STARTUP = "event,startup,55,eu"
IPV4 = re.compile(r"\b(?:\d{1,3}\.){3}\d{1,3}\b")

# Cards, in the order the add-on's "next" arrow visits them from the first card.
DEFAULT_PAGES = "grid_bedroom,grid_bathroom,entities_shades,thermo_ac,thermo_floor"


def split_tilde(payload):
    return payload.split("~")


def entity_upd_items(payload):
    """Return (title, [nav_prev, nav_next], [items]) for an entityUpd line.

    Every button/item is six fields: type, entity, icon, color, name, value.
    """
    f = split_tilde(payload)
    if not f or f[0] != "entityUpd" or len(f) < 14:
        return None
    title = f[1]
    nav = [f[2:8], f[8:14]]
    rest = f[14:]
    items = [rest[i:i + 6] for i in range(0, len(rest) - 5, 6)]
    return title, nav, items


def find_item(lines, name):
    for line in reversed(lines):
        parsed = entity_upd_items(line)
        if not parsed:
            continue
        for item in parsed[2]:
            if item[4] == name:
                return item[1]
    return None


def next_nav(lines):
    for line in reversed(lines):
        parsed = entity_upd_items(line)
        if parsed:
            entity = parsed[1][1][1]
            return entity or None
    return None


def find_shutter(name):
    def finder(lines):
        if name:
            return find_item(lines, name)
        for line in lines:
            parsed = entity_upd_items(line)
            if parsed:
                for item in parsed[2]:
                    if item[0] == "shutter":
                        return item[1]
        return None
    return finder


def scrub(text, secrets):
    for s in secrets:
        if s and len(s) >= 4:
            text = text.replace(s, "<scrubbed>")
    return IPV4.sub("0.0.0.0", text)


class Panel:
    def __init__(self, args, password):
        import paho.mqtt.client as mqtt

        self.send_topic = f"cmnd/{args.panel}/CustomSend"
        self.recv_topic = f"tele/{args.panel}/RESULT"
        self.q = queue.Queue()
        self.client = mqtt.Client(mqtt.CallbackAPIVersion.VERSION2)
        if args.user:
            self.client.username_pw_set(args.user, password)
        if args.tls:
            self.client.tls_set()
        self.client.on_connect = lambda c, u, f, rc, p=None: c.subscribe(self.send_topic)
        self.client.on_message = lambda c, u, m: self.q.put(m.payload.decode("utf-8", "replace"))
        self.client.connect(args.host, args.port)
        self.client.loop_start()
        time.sleep(1.0)

    def drain(self):
        while not self.q.empty():
            self.q.get_nowait()

    def send(self, ev):
        self.client.publish(self.recv_topic, json.dumps({"CustomRecv": ev}))

    def record(self, quiet=QUIET_S, first_timeout=10.0, until=None):
        lines = []
        deadline = time.time() + first_timeout
        while True:
            wait = deadline - time.time()
            if wait <= 0:
                return lines
            try:
                msg = self.q.get(timeout=wait)
            except queue.Empty:
                return lines
            lines.append(msg)
            if until is None or any(until(l) for l in lines):
                deadline = time.time() + quiet

    def step(self, events, **kw):
        self.drain()
        for ev in events:
            self.send(ev)
        return self.record(**kw)


def main():
    ap = argparse.ArgumentParser(description=__doc__, formatter_class=argparse.RawDescriptionHelpFormatter)
    ap.add_argument("--host", required=True)
    ap.add_argument("--port", type=int, default=1883)
    ap.add_argument("--tls", action="store_true")
    ap.add_argument("--user")
    ap.add_argument("--panel", required=True)
    ap.add_argument("--out", required=True)
    ap.add_argument("--pages", default=DEFAULT_PAGES, help="file names for the cards, in nav order")
    ap.add_argument("--light-name", default="Left Lamp")
    ap.add_argument("--shutter-name", default=None, help="item name of the east shade (default: first shutter)")
    ap.add_argument("--skip-interactive", action="store_true", help="skip the notify and add-on restart steps")
    args = ap.parse_args()

    password = os.environ.get("NS_MQTT_PASS")
    if args.user and password is None:
        password = getpass.getpass("MQTT password: ")
    secrets = [args.host, args.user, password]
    out = {}

    p = Panel(args, password)

    out["startup"] = p.step([STARTUP])
    out["screensaver"] = list(out["startup"])
    pages = args.pages.split(",")
    # Popups resolve iids against the add-on's current card, so each one is opened
    # while its card is showing.
    popups = {
        pages[0]: ("popup_light_left", "popupLight", lambda ls: find_item(ls, args.light_name)),
        "entities_shades": ("popup_shutter_east", "popupShutter", find_shutter(args.shutter_name)),
    }
    prev = None
    for name in pages:
        if prev is None:
            ev = "event,buttonPress2,screensaver,bExit,1"
        else:
            nav = next_nav(out[prev])
            if not nav:
                print(f"no next arrow before {name}; stopping navigation", file=sys.stderr)
                break
            ev = f"event,buttonPress2,{nav},button"
        out[name] = p.step([ev])
        prev = name
        if name in popups:
            fname, popup, finder = popups[name]
            iid = finder(out[name])
            if iid:
                out[fname] = p.step([f"event,pageOpenDetail,{popup},{iid}"])
            else:
                print(f"no item for {fname} on {name}", file=sys.stderr)

    if not args.skip_interactive:
        input("Trigger a notify for this panel from HA now, then press Enter... ")
        out["notify"] = p.record(first_timeout=30.0)
        input("Restart the add-on now, then press Enter... ")
        out["pagestartup"] = p.record(
            first_timeout=180.0, until=lambda l: l == "pageType~pageStartup")

    os.makedirs(args.out, exist_ok=True)
    for name, lines in out.items():
        path = os.path.join(args.out, f"{name}.txt")
        with open(path, "w", encoding="utf-8") as f:
            for line in lines:
                f.write(scrub(line, secrets).replace("\n", "\\n") + "\n")
        print(f"{path}: {len(lines)} lines")


if __name__ == "__main__":
    main()
