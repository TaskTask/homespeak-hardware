#!/usr/bin/env python3
# Copyright (c) 2026 TaskTask LLC
# SPDX-License-Identifier: MIT
"""Save what a nightstand panel shows now, from its /screenshot (HTTP digest auth as `admin`, as ota_upload.py).

    NIGHTSTAND_ADMIN_PASSWORD=... python3 scripts/screenshot.py HOST out.png
    python3 scripts/screenshot.py --password-env NIGHTSTAND_A884FC_ADMIN_TOKEN HOST out.png

The panel sends a 24-bit BMP of its front buffer; the file is saved as PNG when the name ends in .png and Pillow is
installed, else as the BMP it is.
"""
import argparse
import io
import os
import sys
import urllib.request


def main() -> None:
    ap = argparse.ArgumentParser(description="Save a nightstand panel's screen.")
    ap.add_argument("--password-env", metavar="VAR",
                    help="the environment variable holding the admin password (default NIGHTSTAND_ADMIN_PASSWORD, "
                         "then NIGHTSTAND_ADMIN_TOKEN)")
    ap.add_argument("host")
    ap.add_argument("out")
    args = ap.parse_args()
    pw = ((os.environ.get(args.password_env) if args.password_env else None)
          or os.environ.get("NIGHTSTAND_ADMIN_PASSWORD") or os.environ.get("NIGHTSTAND_ADMIN_TOKEN"))
    if not pw:
        sys.exit("no admin password: set NIGHTSTAND_ADMIN_PASSWORD, or pass --password-env")
    url = f"http://{args.host}/screenshot"
    mgr = urllib.request.HTTPPasswordMgrWithDefaultRealm()
    mgr.add_password(None, url, "admin", pw)
    opener = urllib.request.build_opener(urllib.request.HTTPDigestAuthHandler(mgr))
    data = opener.open(url, timeout=60).read()
    if args.out.lower().endswith(".png"):
        try:
            from PIL import Image
            Image.open(io.BytesIO(data)).save(args.out, optimize=True)
            print(f"saved {args.out}")
            return
        except ImportError:
            args.out = args.out[:-4] + ".bmp"
    with open(args.out, "wb") as fh:
        fh.write(data)
    print(f"saved {args.out} ({len(data)} bytes)")


if __name__ == "__main__":
    main()
