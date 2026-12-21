#!/usr/bin/env python3
# Copyright (c) 2026 TaskTask LLC
# SPDX-License-Identifier: MIT
"""OTA-upload a firmware image to the nightstand's /update (HTTP digest auth as `admin`).

Usage (the admin password never goes on the command line):
    NIGHTSTAND_ADMIN_PASSWORD=... python3 scripts/ota_upload.py <device-ip> .pio/build/nightstand/firmware.bin
    python3 scripts/ota_upload.py --password-file ~/.nightstand-admin <device-ip> .pio/build/nightstand/firmware.bin

The password is read from --password-file if given (first line, trailing newline stripped), else from the
environment variable --password-env names (a per-screen credential's own variable, such as
NIGHTSTAND_A884FC_ADMIN_TOKEN), else from $NIGHTSTAND_ADMIN_PASSWORD, else from $NIGHTSTAND_ADMIN_TOKEN.

It GETs /update first to fetch a digest challenge, so the POST carries the firmware on its first
try: an empty unauthenticated POST to /update resets the board. Needs only the standard library.

Before uploading it checks the image's board marker (NSBOARD=<board>;) against the board's GET /info, and
refuses a mismatch; the board checks again itself. With --wait it then follows /info until the new image is
confirmed (60 s healthy) or the board has rolled back to the previous one (exit status 2).

A board whose bootloader can't roll back (its /info says ota "new", or it has no /info at all) only gets an image
that rolls itself back (app-level rollback, marker NSAPPROLLBACK=1;), unless --no-rollback-ok is given.
"""
import argparse
import hashlib
import json
import os
import re
import sys
import time
import urllib.error
import urllib.request
import uuid

MARKER = re.compile(rb"NSBOARD=([a-z0-9.\-]{1,32});")
APP_ROLLBACK_MARKER = b"NSAPPROLLBACK=1;"


def image_board(data: bytes) -> str:
    boards = {m.group(1).decode() for m in MARKER.finditer(data)}
    if not boards:
        sys.exit("the image has no board marker: not a nightstand-screen build with board checks")
    if len(boards) > 1:
        sys.exit(f"the image names more than one board: {sorted(boards)}")
    return boards.pop()


def probe(host: str):
    """GET /info: ("info", dict), ("old", None) when the board answers 404 (firmware from before /info), or
    ("none", None) when nothing answers."""
    try:
        with urllib.request.urlopen(f"http://{host}/info", timeout=5) as r:
            return "info", json.loads(r.read())
    except urllib.error.HTTPError as e:
        return ("old", None) if e.code == 404 else ("none", None)
    except (urllib.error.URLError, OSError, ValueError):
        return "none", None


def get_info(host: str):
    kind, info = probe(host)
    return info if kind == "info" else None


def wait_for_verdict(host: str, before: dict, timeout_s: int = 420) -> None:
    """Follow /info after the upload: the new image confirms itself or the old one comes back.

    rolled_back stays true on every boot until the next update, so only a board that has restarted since the
    upload (uptime_s shorter than the time since) counts; firmware without uptime_s falls back to "seen pending".

    A board updated from firmware without /info (--first-update) answers 404 there until it restarts. Each change
    between "old firmware answering", "no reply" and "new firmware" is printed with the time since the upload, so a
    stuck restart (404 for minutes), a dead board (no reply) and an old image back after a silence (404 again: the
    new image never stayed) can be told apart.
    """
    print("waiting for the board to confirm the new image or roll back ...")
    sent = time.time()
    deadline = sent + timeout_s
    seen_pending = False
    seen_silence = False
    last = None
    while time.time() < deadline:
        time.sleep(5)
        kind, info = probe(host)
        if kind != last:
            label = {"old": "old firmware answering (404 on /info)", "none": "no reply",
                     "info": "answering /info"}[kind]
            print(f"  +{int(time.time() - sent)} s: {label}")
            last = kind
        if kind == "none":
            seen_silence = True
            continue
        if kind == "old":
            if seen_silence:
                print("OLD FIRMWARE BACK: the board went quiet and came back without /info, so the new image rolled "
                      "back or never booted")
                sys.exit(2)
            continue
        if "uptime_s" in info and info["uptime_s"] > time.time() - sent + 2:
            continue  # still the image that took the upload, before its restart
        if info.get("ota") == "pending":
            if not seen_pending:
                print(f"  running {info.get('fw')} on trial")
            seen_pending = True
            continue
        if info.get("rolled_back"):
            print(f"ROLLED BACK: {info.get('rolled_back_from')} failed; running {info.get('fw')} again "
                  f"(reset {info.get('reset')})")
            sys.exit(2)
        if seen_pending or info.get("fw") != before.get("fw"):
            print(f"confirmed: {info.get('fw')} ({info.get('ota')})")
            return
    state = {"old": "the old firmware is still answering (404 on /info): its restart may be stuck",
             "none": "the board isn't answering at all", "info": "the board answers /info but gave no verdict",
             None: "nothing seen"}[last]
    sys.exit(f"no verdict in time: {state}. Check the board")


def main() -> None:
    ap = argparse.ArgumentParser(description="OTA-upload firmware to a nightstand panel.")
    ap.add_argument("--password-file", help="file whose first line is the admin password")
    ap.add_argument("--password-env", metavar="VAR",
                    help="environment variable holding the admin password (its name, never the password)")
    ap.add_argument("--first-update", action="store_true",
                    help="the board runs firmware from before board checks (no /info): skip comparing boards, "
                         "so make sure the image is the right one")
    ap.add_argument("--wait", action="store_true",
                    help="after the upload, wait until the image is confirmed or rolled back")
    ap.add_argument("--no-rollback-ok", action="store_true",
                    help="send an image that can't roll itself back to a board whose bootloader can't either "
                         "(a failed boot then needs USB)")
    ap.add_argument("host")
    ap.add_argument("firmware")
    args = ap.parse_args()
    host, path = args.host, args.firmware
    user = "admin"
    if args.password_file:
        with open(args.password_file, encoding="utf-8") as fh:
            pw = fh.readline().rstrip("\r\n")
    else:
        pw = ((os.environ.get(args.password_env) if args.password_env else None)
              or os.environ.get("NIGHTSTAND_ADMIN_PASSWORD") or os.environ.get("NIGHTSTAND_ADMIN_TOKEN"))
    if not pw:
        sys.exit("no admin password: set NIGHTSTAND_ADMIN_PASSWORD, or pass --password-env or --password-file")
    url = f"http://{host}/update"

    with open(path, "rb") as fh:
        data = fh.read()
    board = image_board(data)
    before = get_info(host)
    if before is None:
        if not args.first_update:
            sys.exit(f"no /info from {host}: it runs firmware from before board checks. Check the image is "
                     f"for that board (this one is for {board}) and pass --first-update")
        print(f"{host}: no /info (older firmware); image is for {board}, not compared")
        before = {}
    elif before.get("board") != board:
        sys.exit(f"refusing: the image is for {board}, {host} is {before.get('board')}")
    else:
        print(f"{host}: {before.get('board')} running {before.get('fw')}; image is for {board}")

    # Rollback. A board whose bootloader lacks it reports ota "new"; firmware without /info (--first-update) can't
    # say, so it counts as lacking it. On such a board only the image's own app-level rollback (marker
    # NSAPPROLLBACK=1;, board/ota.cpp) can undo a failed boot: refuse an image without it.
    no_bootloader_rollback = not before or before.get("ota") == "new"
    if no_bootloader_rollback:
        if APP_ROLLBACK_MARKER in data:
            print("the board's bootloader can't roll back (or can't say); this image rolls itself back "
                  "(3 unconfirmed boots or 5 minutes)")
        elif args.no_rollback_ok:
            print("WARNING: neither the board's bootloader nor this image can roll back: a failed boot needs USB")
        else:
            sys.exit("refusing: the board's bootloader can't roll back (or the board can't say: no /info) and this "
                     "image has no app-level rollback (NSAPPROLLBACK=1;), so a failed boot would need USB. Use an "
                     "image from main at or after the app-level rollback, or pass --no-rollback-ok")

    try:
        urllib.request.urlopen(url, timeout=10)
        sys.exit("expected a 401 challenge from /update")
    except urllib.error.HTTPError as e:
        if e.code != 401:
            raise
        chal = e.headers["WWW-Authenticate"]
    f = dict(re.findall(r'(\w+)="?([^",]*)"?', chal))
    realm, nonce, opaque = f["realm"], f["nonce"], f.get("opaque")

    def md5(s: str) -> str:
        return hashlib.md5(s.encode()).hexdigest()

    ha1 = md5(f"{user}:{realm}:{pw}")
    ha2 = md5("POST:/update")
    nc, cnonce = "00000001", uuid.uuid4().hex[:16]
    resp = md5(f"{ha1}:{nonce}:{nc}:{cnonce}:auth:{ha2}")
    auth = (f'Digest username="{user}", realm="{realm}", nonce="{nonce}", uri="/update", '
            f'algorithm=MD5, response="{resp}", qop=auth, nc={nc}, cnonce="{cnonce}"')
    if opaque:
        auth += f', opaque="{opaque}"'

    b = uuid.uuid4().hex
    body = (f"--{b}\r\nContent-Disposition: form-data; name=\"update\"; filename=\"firmware.bin\"\r\n"
            f"Content-Type: application/octet-stream\r\n\r\n").encode() + data + f"\r\n--{b}--\r\n".encode()
    req = urllib.request.Request(url, data=body, method="POST", headers={
        "Authorization": auth, "Content-Type": f"multipart/form-data; boundary={b}"})
    print(f"uploading {len(data)} bytes to {url}")
    try:
        # Python counts this timeout over the whole upload (sendall), and a board takes 4-5 min for 3 MB.
        r = urllib.request.urlopen(req, timeout=900)
        print(r.status, r.read()[:300].decode(errors="replace"))
    except urllib.error.HTTPError as e:
        print("HTTP", e.code, e.read()[:300].decode(errors="replace"))
        sys.exit(1)
    if args.wait:
        wait_for_verdict(host, before)


if __name__ == "__main__":
    main()
