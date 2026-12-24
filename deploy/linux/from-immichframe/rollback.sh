#!/bin/sh
# Copyright (c) 2026 TaskTask LLC
# SPDX-License-Identifier: MIT
# Back from the Homespeak screen to ImmichFrame (docs/linux.md, "Moving a Pi off ImmichFrame"), any time before the
# cleanup: about two minutes, as root. cutover.sh writes a copy into its backup folder, beside turned-off.txt (the
# units it turned off, which this turns back on). Switching Home Assistant's automations back is separate.
set -u
B=$(dirname "$(readlink -f "$0")")
systemctl disable --now homespeak-screen || true
if [ -f "$B/turned-off.txt" ]; then
  while read -r u; do
    [ -n "$u" ] && systemctl enable "$u" >/dev/null 2>&1 && echo "on again: $u"
  done < "$B/turned-off.txt"
fi
systemctl set-default graphical.target
systemctl start containerd docker || true
docker compose -f /opt/stacks/compose.yaml start || true
systemctl enable --now immich-frame-watchdog.timer immich-frame-restart.timer || true
while read -r u; do
  case "$u" in *.timer|*.socket|*.path|lightdm*) ;; *) systemctl start "$u" >/dev/null 2>&1 || true ;; esac
done < "$B/turned-off.txt"
systemctl start lightdm
echo "rolled back: ImmichFrame and the kiosk are starting (the autostart brings frame.sh back with the desktop)"
