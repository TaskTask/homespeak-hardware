# The Raspberry Pi screen app

The same screen as the ESP32 boards (`src/core`, `src/ui`, LVGL), built as a Linux program for a Raspberry Pi with
a touch panel. It speaks protocol 2 only (`NS_P2_ONLY`), pairs with Homespeak the way the boards do
([pairing.md](pairing.md)), and Homespeak updates it like a board. Board id `rpi-hdmi-1024x600`: it lays its pages
out at the Waveshare 7B's 1024x600 and scales the frame to whatever panel mode the Pi drives.

It is not a browser or a desktop app: no X, no Wayland, no web server. It draws straight to the panel through KMS
(two RGB565 dumb buffers, page flips) and reads touch from evdev. The only things it listens on are a Unix socket
for `ctl` (0600, the service user only) and nothing on the network.

## What it is made of (src/linux)

| File | What |
|---|---|
| `main.cpp` | The board's `main.cpp` for Linux: pairing, the link, the photo page, the control socket, systemd notify and watchdog |
| `display.cpp` | KMS output (`/dev/dri/card*`, a connected connector, 1024x600 if it has one) and evdev touch, scaled to the panel; `--headless` draws to memory |
| `wss.cpp` | TLS (OpenSSL) and a WebSocket client; the server's certificate is pinned (SHA-256 of the leaf) inside the handshake |
| `discovery.cpp` | Finds Homespeak through Avahi (`_homespeak._tcp`, the advert's `pin`) |
| `voice_link.cpp`, `pair_link.cpp` | `board/voice_link.h` and `board/pair_link.h` on a thread: the same retry, liveness and pin-mismatch rules as the boards |
| `config_store.cpp` | `paired.json` (0600) and the optional `server.conf` |
| `card_fs.cpp`, `card_seal.cpp` | The photo cache in a folder; photos stay sealed (AES-256-GCM) on disk as on the SD card |
| `update.cpp` | Updates from Homespeak (below) |
| `control.cpp` | The `ctl` socket: `status`, `screenshot`, `tap X Y`, `unpair` |
| `device_id.cpp` | `pi-` and the last 6 hex digits of the Wi-Fi MAC (then Ethernet); `$HOMESPEAK_SCREEN_ID` overrides it |

The hello says board `rpi-hdmi-1024x600`, size 1024x600 and caps `swipe` and `ota` (no `backlight-pwm`, no light
sensor: the panel is always on, and the photo dip is drawn as a black overlay).

## Build

```sh
tools/linux/build.sh       # in a Debian 12 container (the Pi's own libraries); the program is .pio/build/linux-rpi/program
tools/linux/e2e.sh         # pairs and runs it headless against tools/linux/fake_homespeak.py
```

`build.sh` builds for the machine it runs on (amd64 on a PC, arm64 on a Pi or an arm64 runner). CI builds the arm64
program on `ubuntu-24.04-arm` in `debian:bookworm` and puts it in the signed firmware release as
`rpi-hdmi-1024x600-std.bin`; the image is the program itself. On a Pi, `pio run -e linux-rpi` works directly with
`libssl-dev libdrm-dev libavahi-client-dev zlib1g-dev` installed.

## Install

On the Pi (Raspberry Pi OS bookworm, `avahi-daemon` running), as a user with sudo:

```sh
sudo sh install.sh firmware-N-M <sha256 of rpi-hdmi-1024x600-std.bin from that release's manifest.json>
```

`deploy/linux/install.sh` downloads the image from the release, checks the sha256, creates the `homespeak-screen`
system user (groups video, render, input), and lays out:

```
/opt/homespeak-screen/releases/<build>/homespeak-screen   the program, one folder per build
/opt/homespeak-screen/current -> releases/<build>
/usr/local/lib/homespeak-screen/homespeak-screen-guard    start guard (rollback, below); root's, not the app's
/etc/systemd/system/homespeak-screen.service
/var/lib/homespeak-screen/                                paired.json, modes.json, the photo cache, update notes (0700)
```

`/opt/homespeak-screen` is the service user's (an update writes there), so the script writes inside it only as that
user, and refuses a folder there that is a symbolic link. The unit and the guard come out of the program itself (`homespeak-screen show unit`, `show guard`), so they always
match the build. The service runs as `homespeak-screen` with no capabilities, a read-only system, and only the DRM
and input devices.

`--headless` installs it without the panel (a drop-in sets `HOMESPEAK_SCREEN_ARGS=--headless`, and the unit is not
enabled), for staging beside whatever owns the display now: it pairs, takes pages and photos, and answers `ctl`, so
the pages can be checked by screenshot before it takes the panel.

### Pairing

The screen shows (and `ctl status` prints) a code and the server's short pin. Approve the device on Homespeak's
Devices page after checking both. If discovery can't reach Homespeak (another subnet), write
`/var/lib/homespeak-screen/server.conf`:

```
url=wss://homespeak.example:8766
pin=<sha256 of the server's certificate, hex>
```

### The control socket

```sh
sudo -u homespeak-screen /opt/homespeak-screen/current/homespeak-screen ctl status
sudo -u homespeak-screen /opt/homespeak-screen/current/homespeak-screen ctl screenshot > shot.png
sudo -u homespeak-screen /opt/homespeak-screen/current/homespeak-screen ctl tap 512 300
sudo -u homespeak-screen /opt/homespeak-screen/current/homespeak-screen ctl unpair
```

## Updates

Homespeak offers a release (`fw.offer`) like it does to a board, and the app checks it the same way
(`fw_check_offer`: the board, the variant, a newer build, the size). It downloads the image over the pinned link,
checks the sha256 and the board marker inside it, writes it to `releases/<build>/`, flips `current`, and exits;
systemd starts the new one.

The new build is on trial: it must be connected to Homespeak and showing its pages for 60 s to be confirmed (then
old builds beyond the last two are removed). A trial that isn't confirmed in 5 minutes exits, and the start guard
(`homespeak-screen-guard`, `ExecStartPre`) puts `current` back on the previous build after three unconfirmed starts
and leaves `rolled_back_from` for the next boot report. A build is never offered at or below the last one installed.

## Moving a Pi off ImmichFrame

`deploy/linux/from-immichframe/cutover.sh` is for a Pi that ran ImmichFrame in a kiosk browser (the office frame,
hass-hub-01): it backs up what it changes to `/var/backups/<host>-pre-homespeak-<date>/` with a `rollback.sh`,
stops the frame's containers and the desktop, boots to the console, enables the app on the panel, and turns off the
services a display-only Pi doesn't need (recorded in `turned-off.txt`). Purge them after a week of running well.
