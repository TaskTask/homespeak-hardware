# Copyright (c) 2026 TaskTask LLC
# SPDX-License-Identifier: MIT
"""A stand-in Homespeak for trying the Linux app (docs/linux.md) end to end on a PC, with no house data:

    python3 tools/linux/fake_homespeak.py --state /tmp/hs-screen [--port 18766] [--photo test/fixtures/photo.jpg]
    HOMESPEAK_SCREEN_STATE=/tmp/hs-screen HOMESPEAK_SCREEN_CONTROL=/tmp/hs-screen/ctl.sock \\
        .pio/build/linux-rpi/program --headless

It makes a throwaway self-signed certificate and writes the app's server.conf (its URL and full pin) into the state
folder, so the app pairs with it instead of looking for an advert. Then, as Homespeak does:
  /v1/pair    hello -> pair.code (6 digits and the short pin) -> pair.ok after --approve-s (the token, the full pin)
  /v1/screen  the bearer token only; the JSON hello, then protocol 2: each test/fixtures/p2 page in turn (--pages),
              then the photo page with one frame (acked by the screen once it is on the panel), a timer and a banner.
It prints what the screen sends. Needs aiohttp and cryptography. Nothing here is a real credential.
"""
from __future__ import annotations

import argparse
import asyncio
import datetime
import hashlib
import hmac
import json
import os
import ssl
import sys
import tempfile
import time

from aiohttp import WSMsgType, web
from cryptography import x509
from cryptography.hazmat.primitives import hashes, serialization
from cryptography.hazmat.primitives.asymmetric import ec
from cryptography.x509.oid import NameOID

HERE = os.path.dirname(os.path.abspath(__file__))
REPO = os.path.dirname(os.path.dirname(HERE))
sys.path.insert(0, os.path.join(REPO, "tools", "protocol2"))
import p2enc  # noqa: E402

TOKEN = "fake-token-" + os.urandom(8).hex()


def make_cert(folder: str) -> tuple[str, str, str]:
    key = ec.generate_private_key(ec.SECP256R1())
    name = x509.Name([x509.NameAttribute(NameOID.COMMON_NAME, "fake-homespeak")])
    now = datetime.datetime.now(datetime.timezone.utc)
    cert = (x509.CertificateBuilder().subject_name(name).issuer_name(name).public_key(key.public_key())
            .serial_number(x509.random_serial_number()).not_valid_before(now - datetime.timedelta(days=1))
            .not_valid_after(now + datetime.timedelta(days=30)).sign(key, hashes.SHA256()))
    der = cert.public_bytes(serialization.Encoding.DER)
    cp, kp = os.path.join(folder, "cert.pem"), os.path.join(folder, "key.pem")
    with open(cp, "wb") as f:
        f.write(cert.public_bytes(serialization.Encoding.PEM))
    with open(kp, "wb") as f:
        f.write(key.private_bytes(serialization.Encoding.PEM, serialization.PrivateFormat.PKCS8,
                                  serialization.NoEncryption()))
    return cp, kp, hashlib.sha256(der).hexdigest()


def main() -> int:
    ap = argparse.ArgumentParser()
    ap.add_argument("--state", required=True, help="the app's state folder (HOMESPEAK_SCREEN_STATE)")
    ap.add_argument("--port", type=int, default=18766)
    ap.add_argument("--approve-s", type=float, default=2.0)
    ap.add_argument("--pages", default="grid_bedroom,thermo_ac,lab_servers")
    ap.add_argument("--page-s", type=float, default=3.0)
    ap.add_argument("--photo", default=os.path.join(REPO, "test", "fixtures", "photo.jpg"))
    ap.add_argument("--log", default="", help="also write what the screen sent here (one line each)")
    a = ap.parse_args()
    os.makedirs(a.state, mode=0o700, exist_ok=True)
    tmp = tempfile.mkdtemp(prefix="fake-homespeak-")
    cert, key, pin = make_cert(tmp)
    with open(os.path.join(a.state, "server.conf"), "w") as f:
        f.write(f"url=wss://127.0.0.1:{a.port}\npin={pin}\n")
    print(f"fake Homespeak on wss://127.0.0.1:{a.port}, pin {pin}", flush=True)
    logf = open(a.log, "a") if a.log else None

    def note(line: str) -> None:
        print(line, flush=True)
        if logf:
            logf.write(line + "\n")
            logf.flush()

    async def pair(req: web.Request) -> web.WebSocketResponse:
        ws = web.WebSocketResponse()
        await ws.prepare(req)
        msg = await ws.receive_json(timeout=10)
        note(f"pair hello: {json.dumps(msg, sort_keys=True)}")
        await ws.send_json({"t": "pair.code", "code": "123456", "pin": pin[:16], "expires_s": 600})
        await asyncio.sleep(a.approve_s)
        await ws.send_json({"t": "pair.ok", "token": TOKEN, "pin": pin, "device": msg.get("hw"),
                            "screen": msg.get("hw")})
        note("pair: approved")
        try:
            async for _ in ws:
                pass
        except Exception:
            pass
        return ws

    async def screen(req: web.Request) -> web.StreamResponse:
        if not hmac.compare_digest(req.headers.get("Authorization", ""), f"Bearer {TOKEN}"):
            note(f"screen: refused (HTTP 401) for {req.query.get('name')}")
            return web.Response(status=401)
        ws = web.WebSocketResponse(heartbeat=None)
        await ws.prepare(req)
        note(f"screen {req.query.get('name')}: linked")
        await ws.send_json({"t": "hello", "proto": {"major": 1, "minor": 12}, "server_time": time.time()})

        async def drive() -> None:
            await asyncio.sleep(1.0)
            for name in [p for p in a.pages.split(",") if p]:
                for m in p2enc.read_p2(os.path.join(REPO, "test", "fixtures", "p2", name + ".p2")):
                    await ws.send_bytes(m)
                note(f"sent page {name}")
                await asyncio.sleep(a.page_s)
            s = p2enc.Screen()
            for m in s._show(p2enc.photo_page("fade", 3, 0, 0xFFFF, "12°", "June 2024", "A beach")):
                await ws.send_bytes(m)
            jpeg = open(a.photo, "rb").read()
            for m in p2enc.msg_frame(7, jpeg):
                await ws.send_bytes(m)
            note(f"sent the photo page and frame 7 ({len(jpeg)} bytes)")
            await ws.send_json({"t": "timers", "timers": [{"id": "t1", "kind": "timer", "label": "Tea",
                                                            "ends_at": time.time() + 300, "total_s": 300}]})
            # A banner (protocol 1.12, Homespeak #185): a strip over the photo for 15 s.
            await ws.send_json({"t": "notice", "id": "bird1", "kind": "alert", "severity": "info",
                                "title": "Steller's Jay \u00b7 Cyanocitta stelleri", "text": "",
                                "icon": "mdi:bird", "category": "birds", "source": "BirdNET, via Home Assistant",
                                "expires_at": time.time() + 15, "ack": "optional", "show": "banner",
                                "show_s": 15})
            note("sent a banner")

        task = asyncio.create_task(drive())
        try:
            async for m in ws:
                if m.type == WSMsgType.TEXT:
                    note(f"screen text: {m.data}")
                    if '"t":"ping"' in m.data:
                        await ws.send_json({"t": "pong"})
                elif m.type == WSMsgType.BINARY:
                    try:
                        v, _ = p2enc.decode(m.data)
                    except Exception:
                        v = m.data[:40].hex()
                    note(f"screen p2: {v}")
        finally:
            task.cancel()
        note("screen: link closed")
        return ws

    app = web.Application()
    app.router.add_get("/v1/pair", pair)
    app.router.add_get("/v1/screen", screen)
    ctx = ssl.create_default_context(ssl.Purpose.CLIENT_AUTH)
    ctx.load_cert_chain(cert, key)
    web.run_app(app, host="127.0.0.1", port=a.port, ssl_context=ctx, print=None)
    return 0


if __name__ == "__main__":
    sys.exit(main())
