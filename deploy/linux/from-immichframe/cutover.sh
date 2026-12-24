#!/bin/sh
# Copyright (c) 2026 TaskTask LLC
# SPDX-License-Identifier: MIT
# The cutover from ImmichFrame to the Homespeak screen on the frame Pi (docs/linux.md, "Moving a Pi off
# ImmichFrame"), live and remote, as root, once the app is installed (install.sh), paired and checked headless:
#   1. backs up the frame's setup to /var/backups/<host>-pre-homespeak-<date>/ with a rollback script;
#   2. stops the kiosk watchdog's timers, ImmichFrame (`docker compose stop`: the container and its config stay) and
#      the desktop, and makes the text console the default (multi-user.target);
#   3. puts the app on the panel (no more --headless) and enables it at boot;
#   4. turns off (disables, never removes) what the Pi no longer needs: the desktop, remote desktop, the old voice
#      satellite, printing, Bluetooth and other hardware services, and Docker. The purge comes after a week.
# The display never blanks: consoleblank=0 on the kernel command line too. Rollback: <backup>/rollback.sh.
set -eu
host=$(hostname)
B=/var/backups/$host-pre-homespeak-$(date +%F)
mkdir -p "$B"
chmod 0700 "$B"
cp -a /opt/stacks "$B/stacks"
for f in /home/ryan/.local/bin/frame.sh /home/ryan/.config/autostart /boot/firmware/cmdline.txt /boot/firmware/config.txt; do
  [ -e "$f" ] && cp -a "$f" "$B/"
done
systemctl list-unit-files --state=enabled --no-legend > "$B/enabled-units.txt"
systemctl get-default > "$B/default-target.txt"
: > "$B/turned-off.txt"
cat > "$B/rollback.sh" <<'ROLLBACK'
#!/bin/sh
# Back from the Homespeak screen to ImmichFrame (a copy of deploy/linux/from-immichframe/rollback.sh).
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
ROLLBACK
chmod 0700 "$B/rollback.sh"
echo "backup: $B"

# 2. The old frame off.
systemctl disable --now immich-frame-watchdog.timer immich-frame-restart.timer || true
systemctl stop immich-frame-watchdog.service immich-frame-restart.service 2>/dev/null || true
docker compose -f /opt/stacks/compose.yaml stop || true
systemctl set-default multi-user.target
systemctl stop lightdm || true

# 3. The app on the panel.
rm -f /etc/systemd/system/homespeak-screen.service.d/staging.conf
systemctl daemon-reload
systemctl enable homespeak-screen
systemctl restart homespeak-screen

# 4. What the Pi no longer needs: disabled now (rollback turns them back on), purged after a week.
for u in lightdm.service vncserver-x11-serviced.service wayvnc-control.service wayvnc.service \
         wyoming-satellite.service wyoming-openwakeword.service seeed-voicecard.service \
         cups.service cups-browsed.service cups.path cups.socket \
         bluetooth.service hciuart.service ModemManager.service triggerhappy.service triggerhappy.socket \
         rpi-display-backlight.service glamor-test.service rp1-test.service udisks2.service accounts-daemon.service \
         docker.service docker.socket containerd.service; do
  if systemctl is-enabled "$u" >/dev/null 2>&1; then
    systemctl disable --now "$u" >/dev/null 2>&1 && echo "$u" >> "$B/turned-off.txt" && echo "off: $u"
  else
    systemctl stop "$u" >/dev/null 2>&1 || true
  fi
done

# The console never blanks (the app owns the panel, but a console blank must never turn it off either).
if ! grep -q 'consoleblank=0' /boot/firmware/cmdline.txt; then
  sed -i '1s/$/ consoleblank=0/' /boot/firmware/cmdline.txt
fi
echo 0 > /sys/module/kernel/parameters/consoleblank 2>/dev/null || true

sleep 5
systemctl --no-pager --lines=20 status homespeak-screen || true
echo "listening now:"
ss -tlnpH | awk '{print $4, $6}'
