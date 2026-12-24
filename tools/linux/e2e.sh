#!/bin/sh
# Copyright (c) 2026 TaskTask LLC
# SPDX-License-Identifier: MIT
# The Linux app end to end against tools/linux/fake_homespeak.py, headless (docs/linux.md, "Testing"): it pairs
# (typed server, pinned), restarts on the new pairing, links with its token, says its protocol 2 hello, draws each page
# and acks it, shows the photo and acks the frame once it is on the panel (a banner over it), and answers the control
# socket.
#   tools/linux/e2e.sh [program]      (default .pio/build/linux-rpi/program)
set -eu
cd "$(dirname "$0")/../.."
APP=${1:-.pio/build/linux-rpi/program}
W=$(mktemp -d)
trap 'kill $FAKE 2>/dev/null || true; rm -rf "$W"' EXIT
export HOMESPEAK_SCREEN_STATE="$W/state" HOMESPEAK_SCREEN_CONTROL="$W/state/ctl.sock" HOMESPEAK_SCREEN_ROOT="$W/root"
export HOMESPEAK_SCREEN_ID=pi-e2e000
mkdir -p "$W/state"
PORT=$((20000 + $$ % 20000))
python3 tools/linux/fake_homespeak.py --state "$W/state" --port "$PORT" --log "$W/fake.log" --page-s 1.5 > "$W/fake.out" 2>&1 &
FAKE=$!
sleep 2
# Pairing: the app exits 0 once paired (systemd would start it again).
timeout 30 "$APP" --headless > "$W/app1.log" 2>&1 || { cat "$W/app1.log"; echo "FAIL: pairing run"; exit 1; }
grep -q '"model": "rpi-hdmi-1024x600"' "$W/fake.log" || { cat "$W/fake.log"; echo "FAIL: pair hello"; exit 1; }
[ "$(stat -c %a "$W/state/paired.json")" = 600 ] || { echo "FAIL: paired.json is not 0600"; exit 1; }
# Paired: link, pages, photo.
timeout 25 "$APP" --headless > "$W/app2.log" 2>&1 &
APPPID=$!
sleep 12
"$APP" ctl status > "$W/status.txt"
"$APP" ctl screenshot > "$W/shot.png"
[ -z "${E2E_SHOT:-}" ] || cp "$W/shot.png" "$E2E_SHOT"   # the photo with the banner over it, to look at
wait $APPPID || true
cat "$W/status.txt"
fail=0
grep -q "screen p2: \[32, \[2, 0\], '[^']*', 'rpi-hdmi-1024x600', 1024, 600, '[^']*swipe+ota'" "$W/fake.log" || { echo "FAIL: protocol 2 hello"; fail=1; }
grep -q "backlight-pwm\|+lux" "$W/fake.log" && { echo "FAIL: says a backlight or a light sensor"; fail=1; }
[ "$(grep -c 'screen p2: \[34, ' "$W/fake.log")" -ge 3 ] || { echo "FAIL: page acks"; fail=1; }
grep -q 'screen p2: \[39, 7\]' "$W/fake.log" || { echo "FAIL: the photo's frameAck"; fail=1; }
grep -q '^mode: running' "$W/status.txt" || { echo "FAIL: status"; fail=1; }
head -c 8 "$W/shot.png" | od -c | grep -q 'P   N   G' || { echo "FAIL: screenshot is not a PNG"; fail=1; }
if [ $fail -ne 0 ]; then
  echo "--- app"; cat "$W/app2.log"; echo "--- fake"; cat "$W/fake.out"; exit 1
fi
echo "e2e: ok"
