# Nightstand Screen Firmware Implementation Plan

> **For agentic workers:** REQUIRED SUB-SKILL: Use superpowers:subagent-driven-development (recommended) or superpowers:executing-plans to implement this plan task-by-task. Steps use checkbox (`- [ ]`) syntax for tracking.

**Goal:** Firmware for the Sunton ESP32-8048S043C that acts as an NSPanel Lovelace UI panel over MQTT. The
existing add-on and web editor drive it, and a VEML7700 sets the backlight (fully dark in a dark room).

**Architecture:** A portable C++ core (protocol parsing, page models, brightness, wake guard, clock fallback) is
unit-tested natively against golden messages captured from the real add-on. A thin ESP32 layer (RGB panel + LVGL,
GT911 touch, PWM backlight, VEML7700, Wi-Fi/MQTT/SNTP, SoftAP portal, OTA) feeds it. Board code is copied from
[esp32-wireless-thermostat](https://github.com/rgregg/esp32-wireless-thermostat), not shared.

**Tech Stack:** PlatformIO, pioarduino platform `55.03.37` (same as the thermostat), Arduino framework, C++17,
LVGL 9.x with `tiny_ttf` for MDI icons, PubSubClient, Unity (native tests), Python 3 + paho-mqtt (fixture capture).

**Spec:** `docs/design.md`.

## Global Constraints

- The firmware makes no outbound HTTP. SNTP (UDP) is allowed.
- No entities, panel names, hosts or credentials are compiled in. Everything per-device comes from NVS, set
  through the portal.
- The panel announces `event,startup,55,eu`. Its add-on config sets `updateMode: manual`.
- MQTT topics: subscribe `cmnd/<panel>/CustomSend`; publish `{"CustomRecv":"<event>"}` to `tele/<panel>/RESULT`.
- Logical layout is EU (480×320), scaled to the 800×480 panel.
- Pins (from the thermostat): backlight GPIO 2 (LEDC, 250 Hz, 8-bit; the driver needs a ~30 µs on-pulse, so the
  lowest duty steps are black); GT911 at 0x5D on SDA 19 / SCL 20, RST 38; sensor I2C SDA 18 / SCL 17;
  VEML7700 at 0x10.
- Dark room ⇒ backlight duty 0, even on the screensaver. The first tap on a dark or unreadable screen only
  wakes it.
- The UI and main loop never block on the network.
- Repo `rgregg/nightstand-screen` (since 2026-12-20 `TaskTask/homespeak-hardware`). Ask the owner for visibility (private is the default) before creating it. Keep
  infra hostnames and IPs out of it.

## Review Focus

1. **Add-on restarts while the panel is up.** The panel gets `pageType~pageStartup`, so it must go back to
   sending `event,startup,55,eu` every 5 s until a `pageType~` other than `pageStartup` arrives. (Test in
   Task 3: `test_pageStartup_restarts_handshake`.)
2. **Malformed, truncated or unknown messages** (unknown `pageType`, an entity type such as `media_pl`, too few
   `~` fields) are ignored, with no crash and no change to the current page. (Tests in Tasks 3–4.)
3. **Taps while MQTT is down** are dropped, not queued. Otherwise stale toggles would fire on reconnect. The
   screen shows an offline mark. (Task 5: `test_outbox_drops_when_disconnected`.)
4. **The light sensor is missing or reads fail.** Brightness falls back to the add-on's dimmode value; it never
   goes dark for lack of data. (Task 5: `test_no_lux_uses_addon_value`.)
5. **A lamp fading, or a passing headlight, near the dark threshold** must not make the screen flicker on and
   off. (Task 5: `test_hysteresis_holds_state`.)

## File Structure

```
nightstand-screen/
  platformio.ini            envs: native-tests, nightstand
  docs/design.md, docs/plan.md
  src/core/                 portable; compiled in both envs
    protocol.{h,cpp}        split/parse CustomSend; build CustomRecv events; startup handshake
    page_model.{h,cpp}      typed models for each page, parsed from entityUpd/entityUpdateDetail/etc.
    icons.{h,cpp}           NSPanel PUA char <-> MDI codepoint
    brightness.{h,cpp}      lux -> duty, ceiling, dark hysteresis, smoothing
    wake_guard.{h,cpp}      swallow-first-tap rule
    clock_source.{h,cpp}    add-on time vs local SNTP fallback
    outbox.{h,cpp}          event send gate (drop when offline)
    panel_config.{h,cpp}    validated config (panel name -> topics)
  src/board/                ESP32 only
    display.{h,cpp}         RGB panel + LVGL init/flush (from thermostat init_display_and_lvgl)
    touch_gt911.{h,cpp}     (from thermostat gt911_read/poll_touch)
    backlight.{h,cpp}       LEDC on GPIO 2
    veml7700.{h,cpp}        driver (Adafruit_VEML7700 lib is acceptable)
    net.{h,cpp}             Wi-Fi, MQTT, SNTP, LWT, discovery
    config_store.{h,cpp}    NVS
    portal.{h,cpp}          SoftAP captive portal (from thermostat softap_provisioning.cpp, extended)
    ota.{h,cpp}             web upload /update (from thermostat ota_web_updater.cpp)
  src/ui/                   LVGL screens, one file per page + theme.{h,cpp} + nav.{h,cpp}
  src/main.cpp
  assets/mdi.ttf            materialdesignicons-webfont.ttf (Apache-2.0)
  tools/capture_fixtures.py
  test/fixtures/*.txt       one CustomSend payload per line
  test/test_*/              Unity suites
```

---

### Task 1: Repo, build envs, and board bring-up

**Files:**
- Create: `platformio.ini`, `src/board/display.*`, `touch_gt911.*`, `backlight.*`, `src/main.cpp`,
  `docs/design.md`, `docs/plan.md`, `README.md`, `.gitignore`, `test/test_smoke/test_main.cpp`

**Interfaces:**
- Produces:
  - `bool display_init();` and `lv_display_t* display_get();`
  - `void touch_init(); bool touch_read(int16_t* x, int16_t* y);` (display coordinates)
  - `void backlight_init(); void backlight_set_duty(uint8_t duty);`

- [ ] **Step 1:** Ask the owner for repo visibility. Create `rgregg/nightstand-screen` and copy in the design and plan.
- [ ] **Step 2:** Write `platformio.ini`. `nightstand` copies `[env:esp32-furnace-thermostat]`
  (`platform`, `board`, flash/PSRAM settings, `custom_sdkconfig`, `custom_component_remove`), drops the AHT/Si7021
  libs, and uses `lvgl/lvgl@^9.2` plus `knolleary/PubSubClient@^2.8`. `native-tests` uses `platform = native`,
  `test_framework = unity`, `build_src_filter = +<core/>`.
- [ ] **Step 3:** Write `test_smoke` with `TEST_ASSERT_TRUE(true)`. Run `pio test -e native-tests`. Expected:
  1 test passed.
- [ ] **Step 4:** Port the RGB panel timing and pins from the thermostat's `init_display_and_lvgl()`
  (`src/thermostat/esp32s3_thermostat_firmware.cpp:2751`) to LVGL 9 (`lv_display_create` +
  `lv_display_set_flush_cb`, PSRAM draw buffers). Port GT911 from `gt911_read`/`poll_touch` (`:2233–2300`) and
  the backlight from `init_backlight`/`apply_backlight`.
- [ ] **Step 5:** In `main.cpp`, add a bring-up screen: a label showing the last touch x,y, and a serial I2C scan
  of bus SDA 18 / SCL 17 at boot. Run `pio run -e nightstand`. Expected: success.
- [ ] **Step 6 (with the owner):** Flash over USB (`pio run -e nightstand -t upload`, or esptool). Expected: the screen renders, touch coordinates track a finger to all four corners, and serial
  prints `0x10` (VEML7700).
- [ ] **Step 7:** Commit `feat: board bring-up (display, touch, backlight)`, then push.

### Task 2: Golden fixtures from the real add-on

**Files:**
- Create: `tools/capture_fixtures.py`, `test/fixtures/*.txt`, `test/fixtures/README.md`

**Interfaces:**
- Produces fixture files, one raw CustomSend payload per line, in arrival order: `startup.txt`,
  `screensaver.txt`, `grid_bedroom.txt`, `grid_bathroom.txt`, `entities_shades.txt`, `thermo_ac.txt`,
  `thermo_floor.txt`, `popup_light_left.txt`, `popup_shutter_east.txt`, `notify.txt`, `pagestartup.txt`.

- [ ] **Step 1 (with the owner):** In the add-on editor, add a panel `nightstand_dev` (`model: eu`,
  `updateMode: manual`, topics `cmnd/nightstand_dev/CustomSend` / `tele/nightstand_dev/RESULT`) with these cards:
  - `cardGrid` "Bedroom": `light.bedside_left` "Left Lamp", `light.bedside_right` "Right Lamp",
    `light.bedroom_main` "Room Lights", `switch.bedroom_tree` "Tree"
  - `cardGrid` "Bathroom": the four bathroom lights and `switch.towel_heater`
  - `cardEntities` "Shades": `cover.window_1`, `cover.window_2`
  - `cardThermo`: `climate.bedroom_ac`, and a second `cardThermo` for `climate.floor_heat`
  - a screensaver with weather

  Create a dedicated MQTT login for the dev panel.
- [ ] **Step 2:** Write `capture_fixtures.py --host --user --panel nightstand_dev --out test/fixtures`. It reads
  the password from a prompt or env, never argv. It acts as the panel: it publishes a step's events to the RESULT
  topic, then records every CustomSend payload until 3 s pass with no new message, and writes that step's file.
  Steps:
  - `event,startup,55,eu`
  - `event,buttonPress2,screensaver,bExit,1`
  - `navigate` button events to each card
  - `event,pageOpenDetail,popupLight,iid.<x>` for the left lamp
  - `event,pageOpenDetail,popupShutter,iid.<x>` for the east shade
  - a `notify` (trigger it from HA, per the fork's `docs/notifications.md`)
  - restart the add-on → `pagestartup.txt`

  Scrub hostnames from the output.
- [ ] **Step 3:** Run it. Expected: every file is non-empty; `grid_bedroom.txt` contains `entityUpd~Bedroom~` and
  `Left Lamp`; `startup.txt` contains `dimmode~`, `timeout~` and `time~`.
- [ ] **Step 4:** Commit `test: golden add-on fixtures for bedroom pages`, then push.

### Task 3: Protocol core

**Files:**
- Create: `src/core/protocol.{h,cpp}`, `src/core/icons.{h,cpp}`, `test/test_protocol/test_main.cpp`

**Interfaces:**
- Consumes: Task 2 fixtures (tests load them from `test/fixtures` via a `NS_FIXTURE_DIR` build flag).
- Produces:
  - `std::vector<std::string_view> split_tilde(std::string_view payload);` (keeps empty fields)
  - `enum class CmdKind { PageType, EntityUpd, EntityUpdateDetail, EntityUpdateDetail2, Time, Date, WeatherUpdate, Dimmode, Timeout, Color, StatusUpdate, Notify, Unknown };`
  - `struct Command { CmdKind kind; std::vector<std::string> fields; };` (`fields` excludes the keyword)
  - `Command parse_command(std::string_view payload);`
  - `std::string ev_startup();` returns `event,startup,55,eu`
  - `std::string ev_button(std::string_view entity, std::string_view action, std::string_view value = {});`
    returns `event,buttonPress2,<entity>,<action>[,<value>]`
  - `std::string ev_open_detail(std::string_view page, std::string_view iid);`
  - `std::string ev_sleep_reached(std::string_view page);`
  - `std::string wrap_custom_recv(std::string_view ev);` returns `{"CustomRecv":"..."}` with JSON escaping
  - `class Handshake { void on_command(const Command&); bool should_send_startup(uint32_t now_ms); };` sends
    every 5000 ms while it is in the startup state.
  - `uint32_t icon_to_mdi(uint32_t nspanel_cp);` returns `nspanel_cp + 0xF0001 - 0xE000`, and
    `bool utf8_next(std::string_view, size_t& i, uint32_t& cp);`

- [ ] **Step 1: Write failing tests:**
  - `test_split_keeps_empty_fields`: `split_tilde("a~~b")` gives `{"a","","b"}`.
  - `test_parse_every_fixture_line_known`: no line in any fixture parses to `Unknown`.
  - `test_unknown_keyword`: `parse_command("bogus~1")` gives `.kind == Unknown`.
  - `test_events_format`: `ev_button("iid.3","OnOff","1") == "event,buttonPress2,iid.3,OnOff,1"`, and
    `wrap_custom_recv("a\"b") == "{\"CustomRecv\":\"a\\\"b\"}"`.
  - `test_handshake_until_page`: `should_send_startup` is true at t=0 and t=5000, false at t=2000, and false after
    `pageType~screensaver`.
  - `test_pageStartup_restarts_handshake`: after `pageType~screensaver`, feeding the lines of
    `pagestartup.txt` makes it true again.
  - `test_icon_mapping`: `icon_to_mdi(0xE6B4) == 0xF06B5` (lamp), and `icon_to_mdi(0xE1C8) == 0xF01C9`.
- [ ] **Step 2:** Run `pio test -e native-tests -f test_protocol`. Expected: FAIL (undefined symbols).
- [ ] **Step 3:** Implement the interfaces above.
- [ ] **Step 4:** Run the same command. Expected: all pass.
- [ ] **Step 5:** Commit `feat(core): NSPanel protocol parsing and events`, then push.

### Task 4: Page models

**Files:**
- Create: `src/core/page_model.{h,cpp}`, `test/test_page_model/test_main.cpp`

**Interfaces:**
- Consumes: `Command`, `split_tilde`, `utf8_next` (Task 3).
- Produces:
  - `struct NavButton { std::string entity; uint32_t icon; uint16_t color; };` (empty `entity` = none)
  - `struct Item { std::string type, entity, name, value; uint32_t icon; uint16_t color; };` (`type` from the
    wire: `light`, `switch`, `shutter`, `text`, `button`, `number`, `input_sel`, `delete`, …)
  - `struct CardList { std::string title; NavButton prev, next; std::vector<Item> items; };` (grid and entities)
  - `struct Thermo { std::string title, entity; /* current, target(s), min, max, step, hvac modes with icon+state, action text */ };`
    The field set comes from `ha_cards.py`'s cardThermo render and `thermo_*.txt`.
  - `struct Screensaver { std::string time, date; std::vector<std::pair<std::string,uint32_t>> weather; /* main + forecast slots */ };`
  - `struct PopupLight { std::string entity; bool on; int brightness /*-1 = disabled*/; int color_temp /*-1*/; bool color_enabled; };`
  - `struct PopupShutter { std::string entity; int position; uint32_t icon_up, icon_stop, icon_down; bool up_en, stop_en, down_en; bool tilt; int tilt_pos; };`
  - `struct Notify { std::string id, heading, text, b1, b2; uint16_t heading_color, text_color; uint32_t timeout_s; };`
  - `struct Dimmode { uint8_t dim_pct, active_pct; uint16_t bg; };`
  - `class PanelState { void apply(const Command&); /* current page name + the models above */ };`
    `apply` ignores commands with too few fields and keeps the previous model.

- [ ] **Step 1: Write failing tests** (feed fixtures through `PanelState::apply`):
  - `test_grid_bedroom`: page is `cardGrid`, title `Bedroom`, 4 non-`delete` items, `items[0].name == "Left Lamp"`,
    and `items[0].type == "light"`.
  - `test_entities_shades`: 2 `shutter` items. Each `value` splits on `|` into 6 fields (3 icons + 3
    enable/disable).
  - `test_thermo_ac`: entity `climate.bedroom_ac`; target within [min, max].
  - `test_popup_light`: entity matches the left lamp; brightness in 0..100 or -1.
  - `test_popup_shutter`: position in 0..100.
  - `test_screensaver_time_date`: time and date are non-empty after `startup.txt` + `screensaver.txt`.
  - `test_dimmode`: `dimmode~10~100~6371` gives `{10,100,6371}`.
  - `test_truncated_entityupd_keeps_previous`: apply `grid_bedroom.txt`, then `entityUpd~X~` gives an unchanged
    model.
  - `test_unknown_item_type_kept_as_opaque`: an item type `media_pl` parses, and the UI later draws it as blank.
- [ ] **Step 2:** Run `pio test -e native-tests -f test_page_model`. Expected: FAIL.
- [ ] **Step 3:** Implement. Field positions come from the fixtures and `ha_cards.py`. The HMI README is
  secondary and partly stale for cardThermo.
- [ ] **Step 4:** Run. Expected: all pass.
- [ ] **Step 5:** Commit `feat(core): page models from add-on messages`, then push.

### Task 5: Brightness, wake guard, clock fallback, outbox

**Files:**
- Create: `src/core/brightness.*`, `wake_guard.*`, `clock_source.*`, `outbox.*`,
  `test/test_behaviour/test_main.cpp`

**Interfaces:**
- Produces:
  - `struct BrightnessCfg { float dark_on_lux = 0.5f, dark_off_lux = 1.5f; uint8_t min_readable_pct = 8; float full_lux = 300.f; float tau_s = 1.5f; };`
  - `class Brightness { uint8_t update(std::optional<float> lux, uint8_t addon_ceiling_pct, bool screensaver, bool awake_override, float dt_s); bool is_dark() const; };`
    Returns a duty of 0–255:
    - **Dark:** 0, unless `awake_override`.
    - **No lux:** the add-on ceiling.
    - **Otherwise:** a log-scaled curve from `min_readable_pct` at `dark_off_lux` up to the ceiling at
      `full_lux`, run through an exponential filter.
  - `class WakeGuard { bool on_touch_down(uint8_t current_duty, uint8_t readable_duty); };` returns true when the
    touch should be delivered to the UI. False means it was swallowed and the caller must wake the screen.
  - `class ClockSource { void on_addon_time(std::string s, uint32_t now_ms); std::string display(uint32_t now_ms, const std::tm* local /*null if SNTP unsynced*/); };`
    Uses the add-on string unless it is more than 120000 ms old; then local `%H:%M`; then the stale add-on string
    if there's no SNTP.
  - `class Outbox { void set_connected(bool); bool send(std::string ev); /* returns false and drops when disconnected */ std::vector<std::string> drain(); };`

- [ ] **Step 1: Write failing tests:**
  - `test_dark_is_zero`: lux 0.1, screensaver, ceiling 100 gives 0.
  - `test_awake_override_in_dark`: the same input with `awake_override` gives a duty ≥ `min_readable_pct`.
  - `test_hysteresis_holds_state`: a lux sequence 0.4 → 1.0 → 0.8 → 1.0 stays dark; 1.6 leaves dark; then 1.0
    stays lit.
  - `test_ceiling_caps`: lux 10000, ceiling 40 gives a duty ≤ 40% of 255 after settling.
  - `test_no_lux_uses_addon_value`: `nullopt`, ceiling 70 gives 70% after settling.
  - `test_smoothing_no_jump`: from settled 100%, one 0.05 s step to a target of 20% changes the duty by less than
    10%.
  - `test_wake_guard`: duty 0 gives false; duty ≥ readable gives true.
  - `test_clock_fallback`: the add-on time at t=0 is shown at t=60000; at t=130000, with the local tm 03:07, it
    shows `03:07`; with no SNTP it shows the add-on string.
  - `test_outbox_drops_when_disconnected`: `send` while disconnected returns false; after reconnect, `drain()`
    is empty.
- [ ] **Step 2:** Run `pio test -e native-tests -f test_behaviour`. Expected: FAIL.
- [ ] **Step 3:** Implement.
- [ ] **Step 4:** Run. Expected: all pass.
- [ ] **Step 5:** Commit `feat(core): brightness, wake guard, clock fallback, outbox`, then push.

### Task 6: Config, portal, networking, OTA

**Files:**
- Create: `src/core/panel_config.*`, `src/board/config_store.*`, `portal.*`, `net.*`, `ota.*`,
  `test/test_config/test_main.cpp`

**Interfaces:**
- Consumes: `Handshake`, `wrap_custom_recv`, `Outbox`, `ClockSource::on_addon_time`.
- Produces:
  - `struct PanelConfig { std::string wifi_ssid, wifi_pass, mqtt_host; uint16_t mqtt_port = 1883; std::string mqtt_user, mqtt_pass, panel; };`
  - `std::optional<std::string> validate(const PanelConfig&);` returns an error message or nullopt
  - `std::string send_topic(const PanelConfig&)` returns `cmnd/<panel>/CustomSend`; `recv_topic` returns
    `tele/<panel>/RESULT`
  - `bool config_load(PanelConfig&); void config_save(const PanelConfig&); void config_wipe();`
  - `void net_begin(const PanelConfig&, void (*on_payload)(std::string_view)); void net_loop(); bool net_mqtt_connected(); void net_publish_event(const std::string& ev); void net_publish_lux(float);`

- [ ] **Step 1: Write failing tests:**
  - `test_panel_name_rules`: `nightstand_left` is valid; empty, `a/b`, `a+b`, `a#b` and names over 32 chars are
    invalid.
  - `test_topics`: `send_topic` gives `cmnd/nightstand_left/CustomSend`, and `recv_topic` gives
    `tele/nightstand_left/RESULT`.
  - `test_requires_ssid_and_host`: a missing SSID or host is invalid.
- [ ] **Step 2:** Run `pio test -e native-tests -f test_config`. Expected: FAIL. Implement. Run again.
  Expected: pass.
- [ ] **Step 3:** Port `softap_provisioning.cpp`:
  - AP SSID prefix `nightstand`.
  - The form has all the `PanelConfig` fields; it validates with `validate()` and saves through `config_store`.
  - The same form is served at `/config` in STA mode. Password fields left blank keep their stored value. (That
    was the thermostat's LMK-wipe bug; don't repeat it.)
  - On boot, if BOOT (GPIO 0) is held for 3 s, wipe the config and reboot into the portal.
  - The portal screen shows the AP name and a QR code (LVGL `lv_qrcode`, `WIFI:S:<ssid>;T:nopass;;`).
- [ ] **Step 4:** Write `net`. It handles:
  - Non-blocking Wi-Fi and MQTT reconnects with backoff. MQTT buffer at least 4096 bytes (`entityUpd` lines are
    long).
  - LWT `tele/<panel>/LWT` with `Offline`/`Online`, retained.
  - SNTP via `configTzTime` with a timezone string stored in config. Default `PST8PDT,M3.2.0,M11.1.0`.
  - HA discovery for `sensor.<panel>_lux` (`device_class: illuminance`, unit `lx`), published every 30 s and
    whenever the value changes by more than 10%.

  Port the OTA web upload (`ota_web_updater.cpp`).
- [ ] **Step 5 (with the owner):** Flash, join `nightstand-XXXX`, and enter Wi-Fi, MQTT (the dev panel login) and panel
  `nightstand_dev`. Expected: the add-on log shows the startup, and `mosquitto_sub -t 'cmnd/nightstand_dev/#'`
  shows `time~`/`dimmode~`. Holding BOOT returns to the portal. An OTA upload of the same build succeeds.
- [ ] **Step 6:** Commit `feat: provisioning portal, MQTT/SNTP networking, OTA`, then push.

### Task 7: UI: theme, screensaver, grid, entities, navigation

**Files:**
- Create: `src/ui/theme.*`, `nav.*`, `screensaver.*`, `card_list.*` (grid + entities), `assets/mdi.ttf`,
  and modify `src/main.cpp`

**Interfaces:**
- Consumes: `PanelState` models, `icon_to_mdi`, `Outbox::send`, `ev_*`, `WakeGuard`.
- Produces:
  - `void ui_init(); void ui_render(const PanelState&); /* rebuilds only what changed */`
  - `lv_font_t* ui_icon_font(int px);` (a `tiny_ttf` instance per size, cached)
  - `lv_color_t rgb565_to_lv(uint16_t);`
  - `int S(int eu_px);` returns `eu_px * 3 / 2`. The EU 480×320 layout scales uniformly to 720×480, centered
    with 40 px side margins. Backgrounds fill the full 800 px; only the layout grid is inset.

Behaviour:
- **Screensaver:** shows time, date and weather. A tap sends `ev_button("screensaver","bExit","1")`.
- **Grid:** 3×2 tiles, each with an icon (in the wire color) and a name. A tap sends
  `ev_button(entity,"button")`. A long press (≥ 600 ms) on a light sends `ev_open_detail("popupLight", entity)`.
- **Entities:** 4 rows.
  - `shutter` rows: three icon buttons that send `up`/`stop`/`down`.
  - `light`/`switch` rows: a toggle that sends `OnOff,<0|1>`; tapping the row name opens the detail popup.
  - `text` rows show their value.
  - `button` rows send `button`.
- **Nav arrows:** send `ev_button(nav.entity,"button")`. Swiping left or right does the same.
- **Sleep timer:** on `timeout~N`, after N s with no touch, send `ev_sleep_reached(current_page)`. `timeout~0`
  disables it.
- **Wake guard:** every touch goes through `WakeGuard` first.
- **Offline mark:** a small icon in a corner while `!net_mqtt_connected()`.

- [ ] **Step 1:** Build. Run `pio run -e nightstand`. Expected: success. Also run
  `pio test -e native-tests`. Expected: all suites pass.
- [ ] **Step 2 (with the owner, on the bench):** Flash and walk through the dev panel. Expected:
  - The screensaver shows the clock and weather, and a tap goes to the Bedroom grid.
  - Tapping "Left Lamp" toggles the real lamp.
  - The arrows reach Bathroom and Shades, and a shade's ▲/■/▼ moves it.
  - Icons match the editor preview.
  - After the add-on's sleep timeout it returns to the screensaver.
- [ ] **Step 3:** Commit `feat(ui): screensaver, grid, entities, navigation`, then push.

### Task 8: UI: thermostat, light popup, shade popup, notify

**Files:**
- Create: `src/ui/thermo.*`, `popup_light.*`, `popup_shutter.*`, `notify.*`

**Interfaces:**
- Consumes: the `Thermo`, `PopupLight`, `PopupShutter` and `Notify` models; `ev_button`.

Behaviour:
- **Thermo:** −/+ change the target locally, and 1.5 s after the last press send `tempUpd,<value×10>`. The ×10
  scaling must be confirmed against `ha_control.py`'s `tempUpd` handler before coding. Mode buttons send
  `hvac_action,<mode>`.
- **popupLight:** an on/off button (`OnOff`), a brightness slider (`brightnessSlider,<0-100>`, sent on release),
  a color-temp slider when enabled (`colorTempSlider`), and a color wheel when enabled
  (`colorWheel,x|y|wh`). A back button closes it locally and sends `ev_button("popupLight","bExit")`. Check the
  exact exit event against the fixtures and `panel.py`.
- **popupShutter:** a position slider (`positionSlider,<0-100>` on release), ▲/■/▼, and tilt controls when
  present.
- **Notify:** heading, text, and two buttons that send `notifyAction,yes|no`. It auto-closes after
  `timeout_s`.

- [ ] **Step 1:** Run `pio run -e nightstand` and `pio test -e native-tests`. Expected: success and all pass.
- [ ] **Step 2 (with the owner):** On the bench:
  - **AC:** raising the setpoint by 1° changes `climate.bedroom_ac`'s target in HA.
  - **Light popup:** a long press on the left lamp opens it, and the brightness slider changes the lamp.
  - **Shade popup:** setting the east shade to 50% moves it.
  - **Notify:** a notify sent from HA appears, and "yes" reaches HA.
- [ ] **Step 3:** Commit `feat(ui): thermostat and detail popups`, then push.

### Task 9: Light sensor and backlight on the device

**Files:**
- Create: `src/core/veml7700.*` (register math, auto-range, poll loop; unit-tested in `test/test_veml7700`),
  `src/board/light_sensor.*` (the Wire bus). Modify `src/main.cpp`.

**Interfaces:**
- Consumes: `Brightness::update`, `Dimmode` (the ceiling is `active_pct` when awake and `dim_pct` on the
  screensaver), `backlight_set_duty`, `net_publish_lux`, `WakeGuard`.

Behaviour:
- **Sensor:** reads the VEML7700 about once a second with auto gain/integration (so it resolves below 1 lux).
  Three failed reads in a row pass `nullopt`.
- **Wake:** a swallowed tap sets `awake_override` for the add-on's `timeout~` seconds (default 20).
- **Readable level:** `readable_duty` is `min_readable_pct` of 255.

- [ ] **Step 1:** Build. Run `pio run -e nightstand`. Expected: success.
- [ ] **Step 2 (with the owner, in the bedroom at night):**
  - With the lights off, the screen goes fully black within about 2 s.
  - A tap shows a readable page and does not toggle anything; it goes black again after the timeout.
  - A bedside lamp on means the screen is lit and readable.
  - Daylight means full (ceiling) brightness.
  - `sensor.nightstand_dev_lux` appears in HA.

  Tune `BrightnessCfg` constants here, and record the final values in the repo README.
- [ ] **Step 3:** Commit `feat: VEML7700 auto-brightness with dark-room off`, then push.

### Task 10: Rollout to both nightstands

**Files:**
- Modify: `README.md` (setup, wiring, portal, add-on config).

- [ ] **Step 1 (with the owner):** Create one MQTT login per panel. In the editor,
  copy the dev panel to `nightstand_left` and `nightstand_right`, each with `updateMode: manual`, and that
  side's lamp first on its own grid. Delete `nightstand_dev`.
- [ ] **Step 2:** Flash the second board and run the portal on both. Expected: both panels are online in the
  add-on, and each shows its own first tile.
- [ ] **Step 3:** Write the README. It covers: wiring (3.3V→VIN, GND, IO18→SDA, IO17→SCL), the BOOT-wipe, OTA,
  the add-on settings, and the tuned brightness constants.
- [ ] **Step 4:** Commit and push the README. File an issue for the enclosure design (separate brainstorm).
