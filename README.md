# homespeak-hardware

The screens' firmware, their enclosures and docs, part of [Homespeak](https://github.com/TaskTask/homespeak).
This repo was `rgregg/nightstand-screen` until 2026-12-20; the screens still call themselves
`nightstand-screen` (in `event,startup` and the boot log) and keep their device IDs.


Firmware for an ESP32-S3 touch screen (a Sunton ESP32-8048S043C 4.3" 800x480, a Waveshare
ESP32-S3-Touch-LCD-7B 7" 1024x600, or an Elecrow CrowPanel 7.0 800x480; see [Supported boards](#supported-boards)) that acts as an
[NSPanel Lovelace UI](https://github.com/joBr99/nspanel-lovelace-ui) panel over MQTT, so the add-on and its
editor drive the screen unchanged. A VEML7700 light sensor sets the backlight, fully dark in a dark room
(below 0.5 lx for 5 s; back on at once above 1.5 lx).
At power-on, and on every restart, the backlight stays off until the sensor's first reading (up to 5 s), then stays
off in a dark room or lights from that reading; a sensor that never reads gives the readable floor (8%), never more.
Without a sensor it starts at the readable floor and eases up to the add-on's level.

Status: early bring-up. See [docs/design.md](docs/design.md) and [docs/plan.md](docs/plan.md).

This is the screen firmware of [Homespeak](https://homespeak.app), and it looks the part: a branded boot screen
(the Homespeak mark and wordmark, the firmware version, and the stages it is through: Wi-Fi, server, voice, Home
Assistant), branded setup screens with a QR code, and one design system for every page on every board (colour,
type, spacing, radius and motion tokens in `src/ui/theme.h`; amber accent, teal-tinted surfaces over the add-on's
background; a "classic" Home Assistant blue theme too). See [docs/design-system.md](docs/design-system.md).

| Boot | Home | Thermostat |
|---|---|---|
| ![Boot screen](test/snapshots/sunton-4.3/boot-home-assistant.png) | ![Home page](test/snapshots/sunton-4.3/home.png) | ![Thermostat](test/snapshots/sunton-4.3/thermo-ac.png) |

The 3D-printed enclosure (a screen "slab" on a weighted plinth) is modelled in CadQuery under `enclosure/`.
To build one, follow the [assembly guide](docs/assembly/README.md); the 7" Waveshare board's slab, on the same plinth,
is in [docs/slab-7b.md](docs/slab-7b.md).
Every enclosure follows the [enclosure design rules](docs/parts-family.md#enclosure-design-rules): one USB-C, for
power, on the plinth, and no other USB, power or service openings in the slab or the plinth (updates over Wi-Fi), and
no opening at all without Ryan's OK.

## Supported boards

| Board | Panel | Build | Flash over USB |
|---|---|---|---|
| Sunton ESP32-8048S043C | 4.3" 800x480 | `pio run -e nightstand` | `pio run -e nightstand -t upload` |
| Waveshare ESP32-S3-Touch-LCD-7B (Touch) | 7" 1024x600 | `pio run -e nightstand-7b` | `pio run -e nightstand-7b -t upload` (the "UART1" USB-C port, its UART switch on UART1: [boards.md](docs/boards.md#usb-ports-flashing-and-logs)) |
| Elecrow CrowPanel 7.0, basic (4 MB flash; the lab wall screen) | 7" 800x480 | `pio run -e crowpanel-7` | `pio run -e crowpanel-7 -t upload` |
| Raspberry Pi (Pi 5 or 4, Raspberry Pi OS bookworm, any HDMI or DSI touch panel; the office photo frame) | 1024x600 layout | `tools/linux/build.sh` (`pio run -e linux-rpi` on the Pi) | none: `deploy/linux/install.sh`, then Homespeak updates it ([docs/linux.md](docs/linux.md)) |

The pages are laid out once and scale to either panel. Pins, backlight, light-sensor wiring, 5 V power, memory
and the 7B's bring-up checklist are in [docs/boards.md](docs/boards.md). Each board needs its own image, by USB or
OTA.

## Pairing with Homespeak

A new screen needs only Wi-Fi and an admin password. It then finds Homespeak on the network by itself (mDNS,
`_homespeak._tcp`), shows a 6-digit code and the server's certificate pin, and is approved on Homespeak's Devices
page, which gives it its own token. The pin is checked on first contact and kept: a changed certificate stops the
screen and asks for pairing again, never re-trusted silently. A server typed under Advanced still wins, and screens
set up with MQTT or typed voice settings run as before. Each screen's device ID comes from its hardware
(`nightstand-` and the last six hex digits of its MAC, such as `nightstand-d1b804`): it is never configured, survives
an erase, and is what the screen pairs and connects as; a friendly name is a label on Homespeak's Devices page. How it works, and a step-by-step "flash and pair a new
screen" guide: [docs/pairing.md](docs/pairing.md).

## Doorbell page

When a doorbell rings, the add-on can switch a screen to its doorbell camera: full screen, with a small caption
("Front door"), for 30 s or until a tap, then back to where the screen was. A ring wakes a dark screen like a tap.
Set it up in the add-on with a `cardDoorbell` card (a doorbell `event.*` or `binary_sensor.*`, and a camera). The
add-on fetches the camera from Home Assistant and sends small JPEG frames over MQTT (`cmnd/<panel>/Image`); the
screen never holds a Home Assistant token. The firmware announces it as the `doorbell` capability, so NSPanels and
older firmware are never sent it. Design and protocol: [docs/design.md](docs/design.md) ("Doorbell page").

## Photo page

Homespeak's photo screensaver (protocol 2 page type 8, `cardPhoto`): while the screen is idle in the daytime it shows
family photos full screen, with its own clock and date bottom left and the weather, when the photo was taken and
where bottom right. Homespeak makes each photo for the board on the server (a baseline JPEG of about 20 KB, with a
dark band under the text) and sends it as a `frame`; the screen decodes it into the back of two RGB565 buffers in
PSRAM (1.5 MB, freed when the page closes) and swaps them with a dip of the backlight (or a cross-fade, or a cut). A
voice reply holds the next photo until it is gone; a tap anywhere leaves the photos, as on the clock. The firmware
says `photo` in its protocol 2 hello, so a server never sends it to older firmware. Page layout:
[docs/protocol-2.md](docs/protocol-2.md) (6.2); snapshot: `test/snapshots/sunton-4.3/photo.png` (a drawn landscape,
never a real photo).

## Timer screens

The screen shows the timers and alarms Homespeak keeps for its voice device (Homespeak's
[built-in screens design](https://github.com/TaskTask/homespeak/blob/main/docs/ux/2026-12-20-screen-builtins.md),
D103 to D105). A running timer is a chip in the header; a tap opens the timer view (one timer with its ring, cards
for two to four, rows for more), with +1 min and a cancel that asks for a second tap. While a timer runs over the
clock or the photos, the timer view is the idle screen; the next alarm within 12 hours is a small line on the clock
and the photos (#94). Asked "how much time is left?", the view comes up for 15 s
after the answer (over the clock it stays), a timer set by voice shows for 5 s, and "close the timer" or "done" take
it down (Homespeak protocol 1.6 `show` / `hide`, #89; **not tried in the room**). When a timer ends the screen takes over: 0:00 and its name,
Stop and +1 min; an alarm shows its time on black with Snooze 9 min and Stop. A ring on another voice device in the
house shows too, with its room and Stop (stopping it anywhere stops it everywhere); in a dark room it waits as a chip
and doesn't light the screen. A ring nobody stopped leaves a dim chip for 30 minutes. Needs Homespeak's `rings`
message (Dec 2026); with an older server the screen shows only its own device's rings. Renders:
`tools/render/timers.txt`.

| Timer | Timer ringing | Alarm | Another room |
|---|---|---|---|
| ![Timer view](docs/screenshots/timers/sunton-4.3/timers-idle-one.png) | ![Timer ringing](docs/screenshots/timers/sunton-4.3/ring-timer.png) | ![Alarm ringing](docs/screenshots/timers/sunton-4.3/ring-alarm.png) | ![Ringing in the kitchen](docs/screenshots/timers/sunton-4.3/ring-elsewhere.png) |

## Text alerts

Homespeak's text alerts (`notice`, protocol 1.5; Homespeak `POST /api/events`, #92) show as the design's card: a
severity stripe, the icon, "URGENT · WEATHER", the title, "Until 4:00 AM · National Weather Service, via Home
Assistant", the body (it scrolls when long) and Got it. Urgent takes over everything (the doorbell, a ring and a
voice turn too) until Got it or its expiry, and lights a dark room; normal takes over for 60 s with Minimise, then
waits as a chip (only the chip in a dark room); info is a chip only. A tap on a chip opens it again. Got it on any
screen, or "got it" said to the voice device, takes it down on every screen. The alert's words are shown as they
came, from the server. Renders: `tools/render/alerts.txt`.

A banner (`show: banner` and `show_s`, protocol 1.12, Homespeak #185) is a strip across the top of whatever page is
up, the photos too: the icon, the title and one line of text, for `show_s` seconds (15 when not given), gone at a
tap. It never takes over, leaves no chip and has no Got it; it isn't drawn in a dark room and doesn't wake the
screen. A newer banner replaces the one showing. Older firmware shows it as an info chip until Homespeak closes it.
The office frame's BirdNET line, from the Raspberry Pi app's end-to-end test:
![Banner over the photo](docs/screenshots/alerts/linux/banner-over-photo.png)

| Urgent | Normal | Chips |
|---|---|---|
| ![Urgent alert](docs/screenshots/alerts/sunton-4.3/alert-urgent.png) | ![Normal alert](docs/screenshots/alerts/sunton-4.3/alert-normal.png) | ![Alert chips](docs/screenshots/alerts/sunton-4.3/alert-chips.png) |

## One takeover at a time

The built-in takeovers cover each other in the design's order (Homespeak #91, D103): an urgent alert, the doorbell,
an alarm or timer ringing, a normal alert. The lower one stays live underneath (a timer keeps ringing, as a chip on
the doorbell) and is back when the higher one goes. A voice turn the person started covers a ring and a normal alert
and gives them back when it ends; it never covers an urgent alert. The header chips (timers, rings, alerts, missed
rings) show on every page, the home page included (its clock moves down below them), in the order they came, never
re-sorted; where they don't fit (3 on 800x480, 4 on 1024x600) the last place is "+N". The pairs are in the page
snapshots (`tools/render/takeovers.txt`).

| Home with chips | Doorbell over a ring | A turn over a ring | Urgent over the doorbell |
|---|---|---|---|
| ![Home with chips](test/snapshots/sunton-4.3/takeover-home-chips-more.png) | ![Doorbell over a ring](test/snapshots/sunton-4.3/takeover-doorbell-over-ring.png) | ![A turn over a ring](test/snapshots/sunton-4.3/takeover-turn-over-ring.png) | ![Urgent over the doorbell](test/snapshots/sunton-4.3/takeover-urgent-over-doorbell.png) |

## Protocol 2 (in progress)

A smaller screen protocol: each page's layout is sent once and cached on the screen by hash, then only state
deltas keyed by slot, as CBOR in binary frames on the voice link (about 0.3 KB a minute on the lab wall instead of
6.8 KB). The firmware side is built; screens with a voice link announce it (`p2`), and nothing changes until
Homespeak's screen engine speaks it for a screen. 1.0 over MQTT stays the fallback (after 60 s without the voice
link) and is unchanged for every other screen and the NSPanel. Design, measurements and the exact wire format:
[docs/protocol-2.md](docs/protocol-2.md). A paired screen with no MQTT host, and the protocol-2-only builds
(`NS_P2_ONLY`: `nightstand-p2only`, `nightstand-7b-p2only`, `crowpanel-7-p2only`, with no MQTT client at all), have no
fallback: off the link they show the last page dimmed under "Homespeak unreachable" and keep reconnecting
([docs/pairing.md](docs/pairing.md#the-ns_p2_only-build)).

## Build

```sh
pio test -e native-tests -e native-tests-7b -e native-tests-p2only   # portable core, unit tests (each panel's geometry; NS_P2_ONLY)
pio run -e nightstand                         # 4.3" firmware
pio run -e nightstand-7b                      # 7" firmware
pio run -e crowpanel-7                        # CrowPanel 7.0 (lab wall screen) firmware, without pairing
pio run -e nightstand-p2only                  # 4.3" firmware, protocol 2 only (no MQTT); also -7b-p2only, crowpanel-7-p2only
python3 tools/render/snapshots.py             # every page type and the boot/setup screens for every board, against test/snapshots
tools/linux/build.sh && tools/linux/e2e.sh   # the Raspberry Pi screen app, and its end-to-end test (docs/linux.md)
tools/web/build.sh                            # the UI for the browser (the add-on editor's preview)
python3 tools/render/snapshots.py --web       # the browser build against the same snapshots
```

The page snapshots (`tools/render/README.md`) fail on any changed pixel and on text that does not show in full
(cut off, off the screen, or covered); a deliberate change is accepted with `--update`. The browser build
(`tools/web/README.md`) is what the NSPanel Lovelace UI add-on's editor uses to preview `model: custom` panels;
it draws the same pixels as the firmware.

## OTA update

Once the board is on the LAN, flash new builds over Wi-Fi with `scripts/ota_upload.py`. It does the digest
auth itself (GETs `/update` for the challenge first, since an empty unauthenticated POST resets the board) and
needs the admin password you set in the setup portal. It never takes the password on the command line; give it
either a file whose first line is the password, or the `NIGHTSTAND_ADMIN_PASSWORD` environment variable
(`NIGHTSTAND_ADMIN_TOKEN` is accepted too):

```sh
pio run -e nightstand
python3 scripts/ota_upload.py --password-file ~/.nightstand-admin <board-ip> .pio/build/nightstand/firmware.bin
# a 7" board takes .pio/build/nightstand-7b/firmware.bin instead
# or, with the password already in the environment (from a password manager or secret store):
NIGHTSTAND_ADMIN_PASSWORD=... python3 scripts/ota_upload.py <board-ip> .pio/build/nightstand/firmware.bin
```

The script refuses an image built for another board (each image carries a `NSBOARD=<board>;` marker, compared with
the board's `GET /info`), and the board checks it again. Add `--wait` to follow the update until the board has
confirmed it or rolled back. A board still on firmware from before these checks has no `/info`: pass
`--first-update` once, after checking the image yourself.

The board reboots into the new image on trial. It is kept once it has been healthy for 60 s without a break (MQTT
connected, plus the voice link on a voice screen; Wi-Fi for a board whose MQTT settings are not filled in yet).
A crash or reset before that, or no confirmation within 5 minutes, boots the previous image again. The retained
boot report on `tele/<panel>/boot` says which happened. Details and the test procedure:
[docs/ota-rollback.md](docs/ota-rollback.md).

On Wi-Fi the board scans every channel and joins the strongest access point (never a fixed one), with modem
sleep off (`src/core/wifi_join.h`). Offline for 3 minutes, it drops Wi-Fi and joins again, and again after a wait
that doubles up to 30 minutes, with jitter. It never restarts for being offline: a Homespeak restart or outage leaves
the screen on its last page, clock, timers and alarms, showing offline, while it reconnects (the link backs off from
2 s to 60 s, with jitter: `src/core/link_retry.h`). Offline means MQTT down on a board with a broker. On a paired
screen with no broker, it means Wi-Fi down or no Homespeak link (`src/core/net_health.h`). The host test
`test/test_link_soak` drives a simulated week of outages through this code.

## Security

- First setup runs a WPA2 SoftAP portal (`nightstand-XXXX`) whose random passphrase is new every boot and
  shown only on the screen (with a Wi-Fi QR code), so joining it proves you are at the device. The setup
  form never shows or reuses stored passwords (or a pairing); every password is entered again. Only the Wi-Fi
  network and an admin password (8+ characters, kept in NVS) are asked for; MQTT (with the add-on's panel name), time zone and voice
  are under Advanced and can be left for later on the LAN settings page.
- Wi-Fi only: with Wi-Fi set but no MQTT host and no voice token, the board joins Wi-Fi, looks for Homespeak and
  pairs ([docs/pairing.md](docs/pairing.md)), and serves the settings page (digest auth, the admin password set
  in the portal). The portal asks for that password rather than showing one on screen, so the LAN page is
  never open and no password is ever displayed. An MQTT host needs the add-on's panel name (its topic name, not the
  screen's identity, which is the hardware device ID). (The default CrowPanel build has no pairing and shows "Finish setup at http://<ip>/" as before.)
- Pairing: the screen sends nothing until the server's certificate matches the advert's pin (or a typed pin), and
  the pair link runs with that certificate as its only trust anchor. It shows the server's short pin beside the
  code, so whoever approves on Homespeak's Devices page can see that the screen found the right server. The token
  and the full pin are kept in NVS; a different certificate later stops the link until someone taps Pair again.
- On the LAN, the settings page (`/`, `/config`, `/save`), firmware upload (`/update`) and `/screenshot`
  require HTTP digest auth as user `admin`. POSTs with an `Origin`/`Referer` from another host are refused.
- On the authenticated LAN form, a blank password field keeps the stored value only while the Wi-Fi SSID / MQTT host is unchanged, so a
  stored password is never sent to a new network or broker.
- Voice (optional): the settings page takes a voice server URL (`wss://host:8766`), a voice token
  (made on the server for the screen's device ID, which it connects as) and the server certificate's pin (its SHA-256; blank = the
  live server's, `577fea77…bb61578`). Over wss:// the screen takes the certificate the server presents, keeps it
  only if its SHA-256 is the pin, and then uses it as the link's only trust anchor (mbedTLS), so the token and
  everything after it go only to that server, encrypted; a wrong pin never connects. Plain `ws://host:8765` still
  works while the server allows it. Moving the same host from ws:// to wss:// keeps the stored token. The tile beside
  the clock is the sleep sound by default; the setting "Voice tile beside the clock" can make it a Mute button
  instead, which mutes and unmutes the paired satellite through the server (`mute.set`, protocol 1.1) and turns red
  while it is muted, like the mute mark at the top right ("Muted on device" when the device's own switch muted it). With them the screen shows the voice overlay
  ([docs/voice-assistant-design.md](docs/voice-assistant-design.md)); without them nothing changes. During a
  turn the overlay takes the whole screen; a long answer scrolls by touch, a tap closes it (and cancels the turn),
  and it stays while you read or scroll. Instructions (an answer that doesn't fit on the screen, or a list of
  steps) stay up after the turn with a close button, until closed, until you say "close" or "done", or 15 minutes
  after the last touch (`VoiceState::kHoldMs`). A recipe ("how do I make banana bread", "show me a recipe for
  pancakes") shows as a recipe: the title, an Ingredients list and numbered Instructions in large type, held the
  same way, while the assistant only says a short summary (nightstand-voice's `show_recipe` sends it as `recipe`).
  If noise opens the mic after an answer and nothing is heard, the answer stays as it was. The token is
  kept like the MQTT password: blank keeps it only while the URL is unchanged.
- OTA: a new image must stay healthy (MQTT, and the voice link on a voice screen) for 60 s, within 5 minutes
  and without a reset, or the previous image boots again (a board with no MQTT settings yet only has to reach
  Wi-Fi). Images for another board are refused.
- **Out of scope:** signed OTA images, secure boot and flash encryption. Anyone with the admin password, or
  USB access to the board, can install any firmware; the MQTT and Wi-Fi passwords in NVS are readable over
  USB. Plain MQTT (no TLS) is used.

## License

MIT, Copyright (c) 2026 TaskTask LLC, see [LICENSE](LICENSE) and [NOTICE](NOTICE). The board bring-up code (display, touch, backlight, OTA, setup portal) was
ported from the owner's own [esp32-wireless-thermostat](https://github.com/rgregg/esp32-wireless-thermostat).

Bundled fonts, embedded in the firmware:

- `assets/mdi.ttf`: [Material Design Icons](https://pictogrammers.com/library/mdi/) by Pictogrammers,
  Pictogrammers Free License (icons and font under Apache 2.0), see [assets/LICENSE-mdi.txt](assets/LICENSE-mdi.txt).
  `assets/mdi_subset.ttf` is a cut of it for 4 MB boards (`tools/subset_mdi.py`, icons in `assets/mdi_subset.txt`).
- `assets/roboto_regular.ttf`, `assets/roboto_medium.ttf`: a Latin subset of [Roboto](https://fonts.google.com/specimen/Roboto)
  by Google, Apache License 2.0, see [assets/LICENSE-roboto.txt](assets/LICENSE-roboto.txt).
- `assets/brand_wordmark.ttf`: the letters of "Homespeak" in [Nunito](https://github.com/googlefonts/nunito)
  ExtraBold by the Nunito Project Authors, SIL Open Font License 1.1, see
  [assets/LICENSE-nunito.txt](assets/LICENSE-nunito.txt) (`tools/brand_font.py`).

The Homespeak mark is the icon of [TaskTask/homespeak](https://github.com/TaskTask/homespeak) (MIT, same owner),
drawn in code (`src/ui/theme.cpp`), not embedded as an image.

Libraries fetched at build time (not vendored): [LVGL](https://github.com/lvgl/lvgl) (MIT) and
[PubSubClient](https://github.com/knolleary/pubsubclient) (MIT).
