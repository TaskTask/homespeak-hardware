#!/usr/bin/env python3
"""OTA-upload a firmware image to the nightstand's /update (HTTP digest auth as `admin`).

Usage (the admin password never goes on the command line):
    NIGHTSTAND_ADMIN_PASSWORD=... python3 scripts/ota_upload.py <device-ip> .pio/build/nightstand/firmware.bin
    python3 scripts/ota_upload.py --password-file ~/.nightstand-admin <device-ip> .pio/build/nightstand/firmware.bin

The password is read from --password-file if given (first line, trailing newline stripped), else from
$NIGHTSTAND_ADMIN_PASSWORD, else from $NIGHTSTAND_ADMIN_TOKEN.

It GETs /update first to fetch a digest challenge, so the POST carries the firmware on its first
try: an empty unauthenticated POST to /update resets the board. Needs only the standard library.

Before uploading it checks the image's board marker (NSBOARD=<board>;) against the board's GET /info, and
refuses a mismatch; the board checks again itself. With --wait it then follows /info until the new image is
confirmed (60 s healthy) or the board has rolled back to the previous one (exit status 2).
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


def image_board(data: bytes) -> str:
    boards = {m.group(1).decode() for m in MARKER.finditer(data)}
    if not boards:
        sys.exit("the image has no board marker: not a nightstand-screen build with board checks")
    if len(boards) > 1:
        sys.exit(f"the image names more than one board: {sorted(boards)}")
    return boards.pop()


def get_info(host: str):
    try:
        with urllib.request.urlopen(f"http://{host}/info", timeout=5) as r:
            return json.loads(r.read())
    except (urllib.error.URLError, OSError, ValueError):
        return None


def wait_for_verdict(host: str, before: dict, timeout_s: int = 420) -> None:
    """Follow /info after the upload: the new image confirms itself or the old one comes back.

    rolled_back stays true on every boot until the next update, so only a board that has restarted since the
    upload (uptime_s shorter than the time since) counts; firmware without uptime_s falls back to "seen pending".
    """
    print("waiting for the board to confirm the new image or roll back ...")
    sent = time.time()
    deadline = sent + timeout_s
    seen_pending = False
    while time.time() < deadline:
        time.sleep(5)
        info = get_info(host)
        if info is None:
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
    sys.exit("no verdict in time: check the board")


def main() -> None:
    ap = argparse.ArgumentParser(description="OTA-upload firmware to a nightstand panel.")
    ap.add_argument("--password-file", help="file whose first line is the admin password")
    ap.add_argument("--first-update", action="store_true",
                    help="the board runs firmware from before board checks (no /info): skip comparing boards, "
                         "so make sure the image is the right one")
    ap.add_argument("--wait", action="store_true",
                    help="after the upload, wait until the image is confirmed or rolled back")
    ap.add_argument("host")
    ap.add_argument("firmware")
    args = ap.parse_args()
    host, path = args.host, args.firmware
    user = "admin"
    if args.password_file:
        with open(args.password_file, encoding="utf-8") as fh:
            pw = fh.readline().rstrip("\r\n")
    else:
        pw = os.environ.get("NIGHTSTAND_ADMIN_PASSWORD") or os.environ.get("NIGHTSTAND_ADMIN_TOKEN")
    if not pw:
        sys.exit("no admin password: set NIGHTSTAND_ADMIN_PASSWORD or pass --password-file")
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
