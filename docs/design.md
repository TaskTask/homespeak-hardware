# Nightstand Screen — Firmware Design

Status: draft (2026-11-29). Enclosure is a separate, later design.

## Intent

Two bedside touchscreens, one on each side of a bed. Each one controls what the
`dashboard-bedroom` HA dashboard controls today: lights, the shades and HVAC. Each one also works as a clock that
follows the room's light, and is fully dark at night until tapped. The screens are set up and changed with the **existing NSPanel Lovelace UI add-on and its web editor**
(a fork of the upstream add-on: [rgregg/nspanel-lovelace-ui](https://github.com/rgregg/nspanel-lovelace-ui)). Adding a button means editing it in the editor; it never
means reflashing firmware.

The way to get there: the boards run new firmware that **acts like an NSPanel display**. To the add-on, each
screen is just another panel.

## Goals

- Speak the NSPanel Lovelace UI panel protocol over MQTT, so the unmodified add-on drives the screen.
- Render the card types the bedroom needs: screensaver, `cardGrid`, `cardEntities`, `cardThermo`, the light
  detail popup (`popupLight`), the cover/shade popup (`popupShutter`), page navigation, and `popupNotify`
  (the add-on's message/prompt page).
- Adjust the backlight automatically from a room light sensor, so the screen is barely visible in the dark and
  readable in daylight.
- Report the lux reading and the actual backlight level to Home Assistant.
- OTA updates once flashed. The first flash is over USB-C.

## Non-goals (v1)

- Media, alarm, power, QR and unlock cards. They can be added later, card by card.
- Any change to the add-on or editor. A larger-screen panel model (more rows or tiles per page) is a possible
  later add-on change, done only if the EU layout feels cramped.
- An on-device settings UI beyond what Wi-Fi/MQTT provisioning needs.
- The enclosure (a separate design; see Constraints for what it must provide).

## Anti-goals

These would make it a failure even if it technically works:

- **A screen that lights up the bedroom at night.** In a dark room the backlight is off, with no glow at all.
- **Accidental actions in the dark.** A tap on a sleeping or screensaver screen only wakes it. It must never
  toggle the thing under your finger.
- **Wedging like the furnace display.** No blocking network calls in the UI or main loop: weather comes from
  the add-on, and the firmware fetches nothing itself. A watchdog reboot must not be the normal recovery path.
- **Two code paths to configure the panel.** All page content comes from the add-on. No entities are
  hard-coded in the firmware.

## Hardware

- **Board:** Sunton `ESP32-8048S043C` (DIYmalls `ESP32-8048S043C-I`): ESP32-S3, 16 MB flash, OPI PSRAM,
  800×480 16-bit RGB panel, GT911 capacitive touch, CH340 USB-C. It's the same board as the furnace thermostat
  display. Two are needed, one per nightstand.
- **Light sensor:** a small generic VEML7700 module (16.5 × 16.6 mm, I2C address 0x10; not the Adafruit
  STEMMA QT board), one per screen, on the board's 4-pin I2C header `P4` (GND / 3.3V / IO17 SCL / IO18 SDA; per
  the thermostat firmware, `kSensorI2cSda = 18`, `kSensorI2cScl = 17`). That's the same header and pins the
  thermostat uses for its AHT20. The lead is a 4-pin pigtail: its plug goes into P4 (a smaller connector than P1,
  likely JST-SH 1.0 mm pitch) and its wires are soldered to the module's VIN / GND / SCL / SDA pads (board
  3.3V→VIN, GND→GND, IO18→SDA, IO17→SCL; any 3Vo pad stays unconnected). (Pins are set in software, so a swapped
  pair is fixable in firmware.) The firmware reads it about once a second with its own driver
  (`src/core/veml7700.*`, Wire bus in `src/board/light_sensor.cpp`): auto gain and integration time over eight
  ranges, from 0.0042 lx/count (gain 2, 800 ms) for a dark bedroom up to ~140 klx, with Vishay's resolution table
  and high-lux correction (app note 84323, rev 06-Mar-2025). Gain 1 and 2 are kept below ~100 lx, where the app
  note says they stay linear. If the sensor stops answering (3 failed reads), a dark room stays dark, a lit one
  dims to the readable floor (never brighter), and the driver retries every 5 s; a sensor missing at boot is not
  polled at all and the backlight follows the add-on's dimmode. At boot the backlight stays off until the sensor's
  first reading (`src/core/brightness.h`).
- **Power:** USB-C from a wall adapter at the nightstand, into a panel-mount USB-C receptacle on the back of the
  plinth. From the 2026-12-08 dry fit its VBUS and GND are wired to the board's 4-pin `P1` header (silkscreened 5V
  and GND, 1.25 mm pitch; a side-entry header on the USB-C edge, below the receptacle, pins GND / RXD / TXD / 5V top
  to bottom seen from the back), not to the board's own USB-C, which stays free for flashing with the back cover off
  (day-to-day updates are OTA).

## Approaches considered

| | Approach | Trade-off |
|---|---|---|
| **A (chosen)** | Custom PlatformIO/Arduino + LVGL firmware that acts like an NSPanel over MQTT (Tasmota-style topics). Board setup code is copied from `esp32-wireless-thermostat`. | Every card has to be drawn in LVGL. The add-on and editor work unchanged, and the board code is already proven. |
| B | ESPHome + LVGL, using the add-on's `use_ha_api` mode (`esphome.nspanel.data` events). | Wi-Fi, OTA and the HA link come free, but ESPHome LVGL is static YAML. Building pages at runtime from protocol strings would be all C++ lambdas, which fights the framework. |
| C | Add a new larger-screen panel model to the add-on and editor | Not on its own; a possible follow-up on top of A. |

Decision: A.

## Decisions made

- **Protocol mode:** MQTT. The panel subscribes to `cmnd/<panel>/CustomSend` and publishes
  `{"CustomRecv":"..."}` to `tele/<panel>/RESULT`, the same as a Tasmota NSPanel. Each screen is configured as
  its own panel in `panels.yaml` / the editor.
- **Panel model:** report and lay out as `eu` (landscape 480×320), scaled to 800×480 (about 1.67×, with a slight
  letterbox or stretch, builder's call). The add-on decides how many entities go on a page from the model, so
  EU page sizes apply: 4 rows on entities, 6 tiles on a grid.
- **Firmware updates:** the add-on tries to push Nextion `.tft` updates. The panel reports display version
  **55** (`DISPLAY_VERSION` in the fork's `firmware.py`) in its `event,startup,<ver>,eu` message, and the panel
  config sets `updateMode: manual`, so the add-on never tries to flash a TFT.
- **Device type (2026-12-13):** the screens are their own device type in the add-on, `model: custom` (fork
  `docs/superpowers/specs/2026-12-13-device-type-design.md`). The startup event keeps the NSPanel fields above and
  adds `device=nightstand-screen,fw=<version>,screen=<w>x<h>,board=<board>,reset=<reason>,caps=cardData+touch+doorbell[+lux][+voice]`
  (`core/protocol.cpp`; `reset=` since 2026-12-14: why the board last restarted, `poweron`, `software`, `panic`,
  `task_wdt`, `int_wdt`, `brownout`, ..., also on the `[boot]` log line, so a panic whose text went to the UART
  shows up over MQTT; `doorbell` since 2026-12-14, see the doorbell page below; `board=` since 2026-12-14: `sunton-4.3`, `crowpanel-7` or `waveshare-7b`, so the add-on's
  editor previews the page with that board's fonts, `tools/web`). An add-on that does not read the extra fields sees an EU NSPanel, as before. The fork's
  add-on never offers a TFT update or sends Tasmota button rules to a device that announces itself, and allows
  `cardData` only on `model: custom`. `updateMode: manual` is then no longer needed; with `model: eu` it still
  works as before.
- **Doorbell page (2026-12-14):** `cardDoorbell`, a page the add-on shows when a doorbell rings (an `event.*` or
  `binary_sensor.*` entity in its `cardDoorbell` card), with that card's camera. It is never part of the page
  carousel (no arrows, no swipes). The add-on fetches the camera from Home Assistant (the screen never holds a
  Home Assistant token), scales each frame to fit the announced `screen=` size and sends it as a baseline JPEG on
  its own topic, `cmnd/<panel>/Image`, as `<seq>\n<JPEG>` (`core/doorbell.h`, at most 60 KiB: the MQTT buffer is
  64 KiB). The panel decodes it with LVGL's TJpgDec into one RGB565 buffer in PSRAM (freed when the page closes)
  and answers `event,frameAck,<seq>`; the add-on sends the next frame only after the ack (or 1 s without one), so
  frames never queue behind a slow decode. MQTT, not an HTTP endpoint the screen pulls from: the screen already
  has an authenticated MQTT session, the add-on would otherwise need a port opened and a token on every screen,
  and the add-on knows exactly when the page is up and stops the moment it closes. The page is
  `entityUpd~<caption>~<nav>~<timeout s>`; the panel closes it itself after the timeout (default 30 s, 0 = only
  a tap) or on a tap anywhere (`bExit`), and the add-on goes back to the page that was showing. A ring wakes the
  screen like a tap: a dark room's backlight comes up to the readable floor while the page is up. The sleep
  timer does not run on it (it has its own timeout). Screens without the `doorbell` capability (NSPanels, older
  firmware) are never sent it.
- **Brightness:** the add-on still decides the panel's state. `dimmode~<dim>~<active>~…` gives the sleeping and
  active brightness. Within that, the light sensor sets the actual backlight PWM through a lux→brightness
  curve, and the add-on's value for the current state (sleeping: the screensaver, or any page untouched past the
  timeout; else active) is the ceiling. **Below a dark-room lux threshold the
  backlight is fully off (a deliberate decision)**, even on the screensaver; there is no faint night clock. A tap
  wakes the screen to a readable level for the add-on's timeout, then it goes dark again. Hysteresis around the
  threshold stops a lamp's fade or a passing headlight from flicking it on and off. Changes are smoothed (no
  visible stepping). Going dark waits: the light has to stay below the threshold (0.5 lx) for 5 s in a row
  (`BrightnessCfg::dark_delay_s`), so a shadow over the sensor does not black the screen out; meanwhile the
  backlight only eases toward the readable floor. Waking is immediate, on the first reading above 1.5 lx. The
  first reading after power-on still goes dark at once, so a restart at night does not light the room.
- **Lux to HA:** publish lux as an MQTT-discovery sensor, one per panel (`sensor.<panel>_illuminance`, on
  `tele/<panel>/lux`): every 30 s, and at once on a change over 10%.
- **Backlight to HA:** publish the duty actually applied as a % sensor (`sensor.<panel>_backlight`, on
  `tele/<panel>/backlight`, 0 when the backlight is off), with or without a light sensor. It goes out on any
  change of a whole point, at most once a second so a smoothed fade doesn't flood the broker, and every 30 s.
- **Boot report to HA:** retained JSON on `tele/<panel>/boot` (`fw`, `board`, `reset`, `partition`, `ota`,
  `rolled_back`, `rolled_back_from`, `bootloader`), published at every MQTT session and when a fresh image is
  confirmed. HA gets three diagnostic sensors from it: Firmware, Last restart and Firmware update (`pending`,
  `valid`, `usb`, or `new` for a bootloader without rollback), with the whole report as attributes. A rolled-back update
  shows as `rolled_back: true` until the next update. See [ota-rollback.md](ota-rollback.md).
- **Tap to wake:** the first touch on the screensaver, a dimmed screen, or (with the screensaver disabled) a
  page left alone past the timeout only wakes it. That is the standard
  NSPanel behavior; keep it. *(Claude's call)* The rule also covers an active page that the light sensor has
  turned below a readable level: the firmware swallows that tap and brightens to readable, whatever the
  add-on's page state is.
- **Clock during outages** *(Claude's call)*: the firmware keeps local time through SNTP (UDP, non-blocking;
  not HTTP). While the add-on is sending `time~`, the panel shows the add-on's string. If no `time~` arrives for
  more than 2 minutes, the panel renders its own HH:MM so the bedside clock never freezes on a wrong time.
- **Popups render the full protocol** *(Claude's call)*: `popupLight` and `popupShutter` draw whatever
  features the add-on sends for the entity (brightness, color temperature, color; position, tilt), not a
  brightness-only or position-only subset.
- **Two screens, two panels:** identical firmware. Each screen's identity (topic name) comes from runtime
  config, not a build flag.
- **Repo:** a new repo, `rgregg/nightstand-screen` (since 2026-12-20 `TaskTask/homespeak-hardware`). Board/display/touch/backlight/OTA/provisioning code is
  copied from `esp32-wireless-thermostat` rather than shared as a library.

## Navigation: home and four pages (2026-12-09)

The panel opens on a **home page**: a clock and date over four buttons, **Lights, Windows, Climate, Bathroom**.
Each button opens a page holding today's controls. Each page has a home button (top left; swiping right does the
same), and the panel goes back home by itself after **30 s** without a touch. There is no separate screensaver;
home is the resting page.

**Header buttons (2026-12-09).** The home/back button, and the right-hand link (Heated Floors), are visible
84x60 px tiles held 16 px below the top and lined up with the grid's left edge (47 px in), clear of the bezel's lip,
with 48 px icons. Each has an invisible touch area from the tile out to its top corner of the panel and down to the
body (155x84 px), so a sloppy tap at the edge still lands. The title bar is 78 px tall, so the body starts 18 px
lower than before. Popups and the climate mode screen use the same back tile.

Almost all of this is add-on config (the panel's entry in the add-on's `panels.yaml`). A trimmed example, with
generic entity ids:

```yaml
nightstand:
  panelRecvTopic: tele/nightstand/RESULT
  panelSendTopic: cmnd/nightstand/CustomSend
  model: custom             # this firmware (see "Device type"); model eu with updateMode manual also works
  timeFormat: '%-I:%M %p'
  sleepTimeout: 30
  screensaver:
    type: screensaver
    disable: true
  cards:
  - type: cardGrid
    title: Home
    key: home
    entities:
    - entity: navigate.lights
      name: Lights
      icon: mdi:lightbulb-group
    - entity: navigate.windows
      name: Windows
      icon: mdi:window-shutter
  hiddenCards:
  - type: cardGrid
    title: Lights
    key: lights
    entities:
    - entity: light.bedside_left
      name: Left Lamp
      icon: mdi:lamp
    - entity: light.bedside_right
      name: Right Lamp
      icon: mdi:lamp
    navItem1:
      icon: mdi:home
  - type: cardEntities
    title: Windows
    key: windows
    entities:
    - entity: cover.window_1
      name: Main
    - entity: cover.window_2
      name: Side
    navItem1:
      icon: mdi:home
  defaultCard: navigate.home
```

The settings that matter:

- `cards:` holds a single `cardGrid` (`key: home`) of four `navigate.<key>` buttons, and `defaultCard: navigate.home`.
- The pages are `hiddenCards`, each with `navItem1: {icon: mdi:home}`, so the add-on gives them a `navigate.UP`
  button drawn as a house: Lights (`cardGrid`), Windows (`cardEntities`), Climate (the Bedroom AC `cardThermo`,
  whose `navItem2` button on the right opens Heated Floors; that page's back arrow returns to the AC) and Bathroom
  (`cardGrid`).
- `screensaver.disable: true` and `sleepTimeout: 30`. With the screensaver disabled, the add-on answers
  `sleepReached` by going to `defaultCard` and clearing its page history, which is the 30 s return home. The
  screensaver's weather entities are left in the config, unused, in case it is turned back on.

What config can't do is in the firmware:

- **The clock on home.** A `cardGrid` that arrives with no prev/next buttons is the panel's only top-level card,
  so the firmware treats it as home: with 1 to 4 buttons it draws the clock and date (the add-on's `time~`/`date~`,
  or the SNTP fallback) above one row of buttons, and no title bar. Any other grid draws as before. This keeps
  the rule that all page content comes from the add-on: which buttons home has, and where they go, is config.
- **Sleeping without a screensaver.** "Sleeping" used to mean the screensaver page. It now also means any page left
  alone past the add-on's timeout. While sleeping the add-on's dim level is the backlight ceiling (active level
  while awake). Whether the first tap only wakes the screen is decided by the backlight alone, when the finger goes
  down: below the readable floor (off in a dark room) the tap is swallowed and wakes the screen; at or above it
  the screen can be seen and aimed at, so the tap acts normally however long the page was left alone. The dark
  room still turns the backlight fully off, and power-on still starts dim.

**Header dead band (2026-12-09).** A finger reaching for the home/back button in the top-left corner,
past the enclosure's thicker left and top lip, lands lower than aimed, and used to press the tile under it
(Left Lamp). On every page with a title bar the nav touch areas end at 81 px (4 px under the 76 px tile),
the content starts at 108 px, and a press that starts in the 27 px band between does nothing, even if it then
slides onto a tile. The nav touch areas are raised above anything the page drew, and controls have no slop
above their top edge. A press on the content within 300 ms of a new screen appearing is ignored too (the header
stays live), so a double tap on home cannot land on the next page's tile. Rules in `src/core/layout.*` and
`PressFilter` in `src/core/interaction.*`, tested in `test/test_layout` and `test/test_interaction`. The GT911
reports a 480x272 space (config v0x41, axes swapped in the controller), scaled to 800x480 with no offset; the
rounding is under 2 px and upward. `GET /touch` (admin) lists the last 8 real presses as raw -> mapped points.
Screenshots: `docs/screenshots/home-nav/` (01-home, 12-windows, 20-climate-ac, 20b-climate-ac-modes).

**Window controls (2026-12-09).** A `cardEntities` page whose rows are all covers, 1 to 3 of them (the
Windows page), is drawn as one column per cover: icon and name on top (a tap opens `popupShutter`), then up, stop
and down stacked to the bottom of the page at full column width, up and down taller than stop (3 : 2 : 3). Any
other page with covers (more than 3, or mixed with other rows) keeps rows, but its rows grow into free height
and the up/stop/down buttons are 120 px wide and up to the row's height. Pages without covers are unchanged. The
geometry is in `src/core/layout.*`, tested in `test/test_layout`.

**12-hour clock (2026-12-09).** `timeFormat: '%-I:%M %p'` on the panel; home draws "1:08" large with the
AM/PM small beside it (split off the add-on's `time~`), and the SNTP fallback clock follows the add-on's 12-hour
style. A 24-hour `timeFormat` still works as before. The Windows covers are named Main (`cover.window_1`) and
Side (`cover.window_2`) with `name:` in the config.

**Climate pages (2026-12-09).** The firmware draws `cardThermo` as: one status line ("Cooling · 68 °F";
Off when the off mode is active, else the add-on's hvac_action such as Cooling, Heating or Idle), the setpoint
large between big - and + buttons (dimmed while off, `--` when there is none), a Turn on / Turn off button, and a
Mode button showing the current mode. Mode opens a panel-local mode screen (the add-on still sees cardThermo):
the entity's modes as large labelled buttons, the current one outlined, a back button; picking one sends it and
returns. Everything goes back through the add-on's existing events: `hvac_action <mode>` (set_hvac_mode),
`tempUpd` / `tempUpdHighLow`, so the add-on is unchanged. Turn off sends `off`. Turn on sends the last non-off
mode this panel saw active for the entity, kept in NVS (namespace `hvac`, key `m` + FNV-1a of the entity id) so
it survives a reboot; with nothing remembered it uses the entity's first non-off mode (for the bedroom AC that is
heat_cool, the order HA lists). `climate.turn_on` was not used: the add-on has no panel event for it, and
whether it resumes the last mode depends on the integration. The logic is in `src/core/climate.*` and the
geometry in `src/core/layout.*`, tested in `test/test_climate` and `test/test_layout`. The add-on's thermostat
detail popup (preset/fan/swing modes) is not reachable from this page.

Choices the owner may want different: the clock style (large 12 h `1:08 PM` from the add-on's `timeFormat`, date
underneath, no weather), Climate opening straight onto the AC with a button to Heated Floors (rather than a page
with two buttons), and the tile icons.

## What the bedroom pages hold (from `dashboard-bedroom`, 2026-11-29)

- Lights: `light.bedside_left`, `light.bedside_right` (one lamp per side),
  `light.bedroom_main`, `switch.bedroom_tree`
- Bathroom: `light.bathroom_main`, `light.bathroom_shower`,
  `switch.closet_lights`, `light.bathroom_vanity`, `switch.towel_heater`
- Shades: `cover.window_1`, `cover.window_2`. On the dashboard these are open/close/50%/stop buttons; on
  the panel they become cover rows plus `popupShutter`.
- HVAC: `climate.bedroom_ac`, `climate.floor_heat` (floor heat), one `cardThermo` each.
- Not in v1: the dashboard's alarm panel and the temperature/humidity trend tiles.

## Protocol references

The add-on is the source of truth for what the panel receives and must send back:

- Commands sent to the panel: `nspanel-lovelace-ui/rootfs/usr/bin/mqtt-manager/libs/panel_cmd.py` (`pageType~`,
  `entityUpd~`, `entityUpdateDetail~`, `entityUpdateDetail2~`, `time~`, `date~`, `weatherUpdate~`, `dimmode~`,
  `timeout~`, `color~`, `statusUpdate~`).
- Events from the panel: `panel.py` `customrecv_event_callback` (`startup`, `sleepReached`, `buttonPress2`,
  `pageOpenDetail`, …).
- Page payload layouts: `ha_cards.py`, `panel_cards.py`, and the original Nextion HMI sources in `HMI/` and
  `HMI/code_gen/pages`.
- Icons are sent as MDI glyph characters (`libs/icon_mapping.py`), and colors are RGB565 integers. The firmware
  needs an LVGL font with those MDI glyphs at the same code points.
- `tests/` and `test-msg-gen.py` in the fork can drive a panel with recorded or generated messages.

## Constraints

- No outbound HTTP from the firmware.
- The UI must stay responsive while MQTT or Wi-Fi is down: show the last-known page, mark the panel offline, and
  reconnect in the background.
- Secrets (Wi-Fi, MQTT credentials) stay out of the repo; nothing per-device is compiled in.
- **First-boot setup (approved):** with no saved settings, the screen shows "Join Wi-Fi
  `nightstand-XXXX`" plus a QR code and runs a SoftAP captive portal. The form collects Wi-Fi SSID/password,
  MQTT host/user/password, and panel name (which sets the `cmnd/<panel>/` and `tele/<panel>/` topics). Saving
  reboots onto Wi-Fi and sends `event,startup`. The same settings page stays available at the device IP. Holding
  BOOT at power-on wipes the settings. It extends the thermostat's `softap_provisioning.cpp`; no BLE provisioning.
  Since 2026-12-11 only Wi-Fi and an admin password are required in the portal; the board then joins Wi-Fi,
  shows "Finish setup at http://<ip>/" and the rest (MQTT, panel name, voice) is filled in on the LAN page.
- **Board choice (2026-11-29):** stay on the Sunton ESP32-8048S043C. The Waveshare ESP32-S3-Touch-LCD-4.3 that
  was considered switches its backlight through the CH422G IO expander, which is on/off only with no PWM, so it
  can't do lux dimming without a hardware mod.
- With MQTT auth on the broker, each panel gets its own MQTT login.
- **Enclosure requirements set by this design:** a small aperture for the VEML7700 in the bezel, away from the
  screen edge, with a light-tight pocket so the backlight can't reach the sensor; power in (the plinth's rear
  USB-C, wired to P1); and access to (or a pinhole for) the BOOT/RST buttons.

## Left to the builder

- Firmware structure, LVGL version (the thermostat uses LVGL 8.3), and how pages are built from protocol messages.
- Exact scaling and font sizes from EU layout to 800×480, and the visual style, as long as it reads as the
  NSPanel card design.
- The lux→brightness curve and smoothing constants (tune on the real panel in a dark room).
- Whether to include a desktop (SDL) preview build like the thermostat's.
- The test approach: protocol parsing and page-model code should be unit-testable on native.

## Rollout

1. Build and flash one board. Add it as a panel in the add-on (from the bench, then the bedroom), and recreate
   the bedroom pages in the editor.
2. Flash the second board and configure the other side.
3. Enclosure design (separate brainstorm), then print.

**Dark blank (2026-12-09).** When the dark room has faded the backlight to off, the panel also rests on
plain black: a full-screen black object on LVGL's system layer (above the page and the offline icon), and the
page, clock, boot screen stages and offline badge stop redrawing behind it. MQTT, the panel state and touch keep running.
On wake (a tap, or the room getting lit) the black layer goes, the page is brought up to date (even under the
waking finger) and pushed to the panel with `lv_refr_now`, and only then does the backlight rise, so a lit panel
never shows black or a stale page. The waking tap is still only a wake (the backlight is below the readable floor
at touch-down), and the black layer is clickable as well. Only the normal panel UI blanks: the boot hold and the
setup screen never go below the readable floor, and the BOOT-wipe prompt runs before the loop. The offline icon
state does blank, since it only blanks when the backlight is off for the dark room anyway. Rules in
`src/core/panel_blank.h`, tested in `test/test_behaviour`. `POST /dark?s=N` (admin) makes the backlight see a dark
room for N seconds (0 ends it; the screen goes dark after the 5 s dark delay), for checking this from the bench; `/screenshot` reads the panel's front
framebuffer, so it shows the black.
