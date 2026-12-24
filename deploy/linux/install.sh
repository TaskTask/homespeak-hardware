#!/bin/sh
# Copyright (c) 2026 TaskTask LLC
# SPDX-License-Identifier: MIT
# Installs (or reinstalls) the Homespeak screen app on a Raspberry Pi from a firmware release (docs/linux.md):
#
#   sudo sh install.sh <release tag> <sha256 of rpi-hdmi-1024x600-std.bin> [--headless]
#
# The tag and sha256 come from the release's signed manifest (manifest.json, checked against the release key before
# this runs). It downloads the program, checks its sha256, and puts it at /opt/homespeak-screen/releases/<build>
# with `current` pointing at it; the systemd unit and the start guard come out of the checked program itself
# (`homespeak-screen show unit|guard`), so nothing unchecked is installed. It creates the service user and the state
# folder; the start guard goes to /usr/local/lib/homespeak-screen. --headless: staging beside another program on the
# panel; the app starts without the display (pairing and
# the pages work, the control socket's screenshot shows them), and is not enabled at boot. Without it the unit is
# enabled and (re)started on the panel. Changes nothing else on the Pi.
set -eu
TAG=${1:?release tag, e.g. firmware-41-1}
SHA=${2:?sha256 of the program}
MODE=${3:-}
REPO=TaskTask/homespeak-hardware
ROOT=/opt/homespeak-screen
USER_=homespeak-screen
build=$(printf '%s' "$TAG" | sed -n 's/^firmware-\([0-9][0-9]*\)-[0-9][0-9]*$/\1/p')
[ -n "$build" ] || { echo "not a firmware release tag: $TAG"; exit 2; }
tmp=$(mktemp -d)
trap 'rm -rf "$tmp"' EXIT
curl -fsSL --retry 3 -o "$tmp/homespeak-screen" "https://github.com/$REPO/releases/download/$TAG/rpi-hdmi-1024x600-std.bin"
echo "$SHA  $tmp/homespeak-screen" | sha256sum -c -
chmod 0755 "$tmp/homespeak-screen"
"$tmp/homespeak-screen" version

id "$USER_" >/dev/null 2>&1 || useradd --system --user-group --no-create-home --home-dir /nonexistent \
  --shell /usr/sbin/nologin "$USER_"
usermod -a -G video,render,input "$USER_"
# /opt/homespeak-screen belongs to the service user (the app writes its releases and `current` there on an update), so
# root never writes inside it: a link planted there must not turn this script's writes into root's. Root makes the
# folder if it is missing and refuses one that is a link; everything in it is written as the service user. The start
# guard runs before the app and must not be the app's to change, so it lives in a root-owned folder of its own.
for d in "$ROOT" "$ROOT/releases" "$ROOT/releases/$build"; do
  [ ! -L "$d" ] || { echo "$d is a symbolic link: refusing"; exit 2; }
done
if [ ! -d "$ROOT" ]; then
  install -d -o root -g root -m 0755 "$ROOT"
  chown -h "$USER_:$USER_" "$ROOT"
fi
[ "$(stat -c %U "$ROOT")" = "$USER_" ] || { echo "$ROOT is not owned by $USER_: refusing"; exit 2; }
chmod 0755 "$tmp"
as_app() { runuser -u "$USER_" -- "$@"; }
as_app install -d -m 0755 "$ROOT/releases" "$ROOT/releases/$build"
as_app install -m 0755 "$tmp/homespeak-screen" "$ROOT/releases/$build/homespeak-screen"
as_app ln -sfn "releases/$build" "$ROOT/current.new"
as_app mv -T "$ROOT/current.new" "$ROOT/current"
install -d -o root -g root -m 0755 /usr/local/lib/homespeak-screen
"$tmp/homespeak-screen" show guard > "$tmp/guard"
install -o root -g root -m 0755 "$tmp/guard" /usr/local/lib/homespeak-screen/homespeak-screen-guard
"$tmp/homespeak-screen" show unit > "$tmp/unit"
install -o root -g root -m 0644 "$tmp/unit" /etc/systemd/system/homespeak-screen.service
install -d -o "$USER_" -g "$USER_" -m 0700 /var/lib/homespeak-screen
rm -f /var/lib/homespeak-screen/trial

if [ "$MODE" = "--headless" ]; then
  install -d -m 0755 /etc/systemd/system/homespeak-screen.service.d
  printf '[Service]\nEnvironment=HOMESPEAK_SCREEN_ARGS=--headless\n' > /etc/systemd/system/homespeak-screen.service.d/staging.conf
  systemctl daemon-reload
  systemctl restart homespeak-screen
  echo "installed release $build; running headless (staging), not enabled at boot"
else
  rm -f /etc/systemd/system/homespeak-screen.service.d/staging.conf
  systemctl daemon-reload
  systemctl enable homespeak-screen
  systemctl restart homespeak-screen
  echo "installed release $build; enabled and running on the panel"
fi
sleep 3
systemctl --no-pager --lines=15 status homespeak-screen || true
