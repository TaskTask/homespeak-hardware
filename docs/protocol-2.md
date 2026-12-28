# Protocol 2: smaller messages, and internal RAM kept for the network

Date: 2026-12-14. Sections 1 to 5 are the design and its measurements. **The firmware side is now built**
(`src/core/cbor.*`, `src/core/p2.*`, binary frames in `src/board/voice_link.cpp`), and [section 6](#6-wire-format-as-built)
is the exact wire format it speaks; Homespeak's side is not built yet, and no screen runs it. Ryan asked: "since we control both ends... can we further optimize the protocol for the
entity control so that it reduces the space required".

Read with: `docs/design.md`, `src/core/protocol.h`, `src/core/page_model.h`, Homespeak `docs/protocol.md` (the
voice link, 1.1), and the unified-app plan (nspanel-lovelace-ui branch `rgregg/unified-app-plan`,
`docs/plans/2026-12-14-unified-app.md`). Section 2.6 and the phase table of that plan list protocol 2.0 as
"JSON, phase 5". This document proposes a different encoding and an earlier start for part of it.

## Summary

**Internal RAM.** The firmware's own allocations under 16 KB, which includes every LVGL object, style, label
text and font glyph and every `std::string`, go to internal RAM first. They spill to PSRAM only after internal
RAM has run out. That rule comes from `CONFIG_SPIRAM_MALLOC_ALWAYSINTERNAL=16384`, which our
`custom_sdkconfig` inherits from Arduino's defaults. So the UI fills internal RAM to the brim and leaves it
fragmented, and Wi-Fi and lwIP then find only scraps. This matches what voice_dev reports: about 19 KB free, with
a largest block of 7.7 KB. The wire protocol is not the main thing filling internal RAM:

| What fills internal RAM | Size, measured on the desktop build (see [1.2](#12-where-the-firmware-allocates)) |
|---|---|
| LVGL font glyph caches (about 20 Tiny TTF fonts, 128 glyphs each for text, 32 for icons) | **~300 KB** once every page has been drawn |
| Everything else the UI holds: objects, styles, label texts, draw caches | ~290 KB |
| One page rebuild (1.0 list pages rebuild the whole screen on each `entityUpd`; the new screen is built before the old one is deleted) | +7 to 15 KB peak, per update |
| Parsing one 1.0 message (queue copy, `split_tilde` vector, `Command` field strings) | 2 to 3 KB peak, 11 to 23 allocations |
| PubSubClient buffer, 64 KB | 0: it is already in PSRAM, because it is over the 16 KB threshold |

The desktop build has 8-byte pointers, so the device's object overhead is smaller. Glyph bitmaps are the same
size on both. On the device this demand far exceeds the internal heap, which is exactly why internal RAM ends up
full.

**Quick wins in 1.0 ([section 2](#2-quick-wins-in-10-no-protocol-change)).** Two changes, about 20 lines in
total, move nearly all of the UI's heap to PSRAM. The first is LVGL's allocator set to `heap_caps_malloc(...,
MALLOC_CAP_SPIRAM)`. The second is the always-internal threshold lowered from 16 KB to 1 KB. Together they free
internal RAM in the hundreds of KB of demand, which on the device means most of the internal heap the UI holds
today. This, not a new protocol, is what should fix voice_dev's network drops. **Both are on main in 4640415**
(with Wi-Fi modem sleep off), not yet run on a board. They need a device test, watched in the
`[mem] page ...` and `[voice] link up: heap internal ...` lines.

**Wire size.** Protocol 2 sends each page's layout once and caches it on the screen, keyed by hash. After that it
sends only state deltas, keyed by a small slot index, with icons and colours as numbers and no entity IDs. On the
live capture this cuts the lab wall's traffic:

| Lab wall stream (live capture, 20 min) | 1.0 per message | 2.0 per message | Reduction |
|---|---:|---:|---:|
| Servers stats section (a 4-tile `sectionUpd` resent every ~3 s for one changed number) | 287 B | 12 B | 96 % |
| Services status section (11 rows resent for one changed detail) | 647 B | 20 B | 97 % |
| Page load, Servers (header + 2 sections + 4 sparklines) | 1,833 B | 291 B layout (once) + 433 B state | 60 % (76 % with the layout cached) |
| Page load, bedroom grid (4 items) | 314 B | 66 B layout + 45 B state | 65 % (86 % cached) |
| Whole lab wall, per minute | ~6.8 KB (with MQTT overhead) | ~0.3 KB | 95 % |

On the device, a delta becomes an `lv_label_set_text` on an object that already exists. There is no page rebuild
and no allocation beyond the label's new text.

**Encoding.** Almost all of the saving comes from the schema (layout once, slot deltas, codes), not the encoding.
JSON with keys is 4 to 5 times larger than the rest. JSON arrays, tilde text, CBOR, MessagePack and a custom
binary format are within a few bytes of each other on deltas. The exception is sparkline points, where every
binary encoding is 2.5 times smaller than text. **Recommendation: CBOR (RFC 8949), restricted to unsigned and
negative integers, byte and text strings and arrays.** The screen reads it with a small in-place reader: the
sketch is 762 B of ESP32-S3 code, against 4.8 KB for tinycbor and 2.9 KB for MessagePack through ArduinoJson,
which also copies every string. Homespeak writes it with `cbor2`. It is a standard format, so any CBOR tool can
decode a capture.

**Transport.** Screen messages ride on the wss link the screen already keeps to Homespeak for voice. Screen
messages go in binary WebSocket frames; voice keeps its JSON text frames. One TCP and TLS session and one login
replace MQTT plus wss, and PubSubClient leaves the firmware once every screen speaks 2.0.

**Migration ([section 4](#4-migration-plan)).** Homespeak phase 2 moves the screens over on 1.0, as planned. A new
phase "2.5" adds 2.0 behind a `p2` capability on the voice link: voice_dev first, the bedroom second, the lab
wall last. 1.0 over MQTT remains the fallback until phase 5 removes it.

## 1. Measurements

### 1.1 Wire traffic

**Method.** I captured MQTT read-only for 20 minutes, subscribing with the `homeassistant` login through asb
(`home-mqtt-homeassistant`) and publishing nothing. The topics were `cmnd/<panel>/CustomSend`,
`cmnd/<panel>/Image`, `tele/<panel>/RESULT`, `LWT` and `boot` for voice_dev, nightstand_dev and homelab_display.
The add-on's configuration came from its config API with a GET only (`nspanel-config-api`). Page loads that did
not happen during the capture are sized from the captured add-on payloads in `test/fixtures` and
`tools/render/lab-wall.txt`. The script is `tools/protocol2/p2size.py`.

**State of the panels during the capture (2026-12-14, 21:02 to 21:22):**

- **voice_dev** was offline at the start, with retained LWT `Offline` and a retained boot report saying
  `reset: panic` and `rolled_back: true` (from `a893733+panic`). It came back at 21:13 and was reflashed over USB
  to `4640415` at 21:15 (details below the table). Its live configuration is the bedroom set (cardGrid Home and
  Lights, cardEntities Windows, two cardThermo, cardGrid Bathroom, cardDoorbell). **No office pages are in the
  add-on's configuration**, nor in either repo's history, so they are sized here as the same card types. If the
  office pages live somewhere else, rerun `p2size.py` over a capture of them.
- **nightstand_dev** sat on its screensaver except for one visit to Windows at 21:14 (a shutter tap).
- **homelab_display** (CrowPanel 7) showed cardData Servers. It is always on, and it produced almost all the
  traffic.

**Messages per stream (live):**

Capture length: 19.9 min.

| panel, message | count | bytes | avg bytes | per minute | bytes per minute |
|---|---:|---:|---:|---:|---:|
| homelab_display `sectionUpd` #0 | 345 | 98884 | 286 | 17.3 | 4957 |
| homelab_display `sectionUpd` #1 | 29 | 18782 | 647 | 1.5 | 941 |
| homelab_display `time` | 20 | 260 | 13 | 1.0 | 13 |
| homelab_display `trendUpd` #0 | 16 | 2780 | 173 | 0.8 | 139 |
| nightstand_dev `entityUpd` | 5 | 1071 | 214 | 0.3 | 53 |
| nightstand_dev `pageType` | 3 | 55 | 18 | 0.2 | 2 |
| nightstand_dev `time` | 20 | 260 | 13 | 1.0 | 13 |
| voice_dev `date` | 2 | 38 | 19 | 0.1 | 1 |
| voice_dev `dimmode` | 2 | 44 | 22 | 0.1 | 2 |
| voice_dev `entityUpd` | 46 | 11090 | 241 | 2.3 | 555 |
| voice_dev `pageType` | 46 | 812 | 17 | 2.3 | 40 |
| voice_dev `time` | 22 | 286 | 13 | 1.1 | 14 |
| voice_dev `timeout` | 2 | 20 | 10 | 0.1 | 1 |

The lab wall sends about **6 KB a minute** (plus ~36 B of MQTT overhead per message, ~0.7 KB a minute more). At
the same rate, 2.0 would send about **0.3 KB a minute** (deltas in the table below; clock dropped).

What happened on the other two during the capture: voice_dev came online at 21:13 (`fw=a893733`, `reset=poweron`),
went offline at 21:14:58, and came back at 21:15:23 on a USB-flashed `4640415`. From 21:17 something tapped
Home → Lights → back every 4 s. Each tap brought a `pageType` plus a whole `entityUpd` (230 to 237 B) and a full
rebuild, for a page the screen had drawn seconds before. 37 of its 46 `entityUpd` were identical to the previous
one for that page. In 2.0 a revisit is a `show` with a cached hash (~8 B) plus the page's state (~45 B), drawn
from the cached layout; an identical state sends nothing. On nightstand_dev one shutter tap brought the 204 B
Windows page three times in 16 s, with one field changed among the three.

Notes:

- The add-on resends a whole `sectionUpd` whenever any value in it changes. This is rate-limited to 1 per second
  per card (`data_cards.py`, `MIN_SEND_INTERVAL`). On the Servers page, closet power changes every few seconds,
  so 4 tiles' worth of entity IDs, labels and units (287 B) cross the wire about 18 times a minute to change 3
  digits.
- List cards (cardGrid, cardEntities, cardThermo) resend the whole `entityUpd` when any entity on the page changes
  (`panel.py` `ha_event_callback` → `render_current_page(requested=True)`). The firmware then rebuilds the whole
  screen (`ui.cpp` `rebuild()`).
- `time~` and `date~` go to every panel every minute, even an offline one. The firmware already has SNTP and the
  time zone (`configTzTime` in `board/net.cpp`), so 2.0 can drop them.
- Entity IDs make up the bulk of 1.0 payloads. For example, `sensor.frigate_nvidia_geforce_rtx_3080_gpu_load` is
  45 B, sent every 3 s. The screen never needs them: it sends them back only in button events, and a slot index
  does that job.
- Per-publish overhead in 1.0 is about 36 B: the MQTT fixed header plus the 31 B topic
  `cmnd/homelab_display/CustomSend`. On the wss link it is a 2 to 4 B WebSocket header plus a TLS record of about
  22 to 29 B, which several messages can share.

**Page loads, 1.0 against 2.0 layout + state** (bytes on the wire, without time and date):

| Page | 1.0 | JSON with keys, L+S | JSON arrays, L+S | Tilde text, L+S | CBOR, L+S | MessagePack, L+S | Custom binary, L+S |
|---|---:|---:|---:|---:|---:|---:|---:|
| Home (cardGrid, 4 items) | 229 | 163+197 | 97+91 | 85+81 | 66+45 | 66+45 | 66+45 |
| Bedroom grid (4 items) | 314 | 163+197 | 97+91 | 85+81 | 66+45 | 66+45 | 66+45 |
| Windows (cardEntities, 3) | 289 | 104+181 | 58+115 | 50+109 | 35+91 | 35+91 | 35+89 |
| Bedroom AC (cardThermo) | 345 | 292+179 | 186+93 | 162+85 | 122+54 | 122+54 | 120+52 |
| Screensaver (weather, 5 slots) | 277 | 114+222 | 63+121 | 51+109 | 38+70 | 38+70 | 38+70 |
| Lab wall: Servers | 1,833 | 576+1,241 | 400+975 | 343+908 | 291+437 | 291+437 | 291+433 |
| Lab wall: Network and power | 1,175 | 559+663 | 403+462 | 339+412 | 293+223 | 292+223 | 292+219 |
| Lab wall: Cameras and alerts | 1,156 | 605+572 | 419+316 | 356+259 | 305+204 | 305+203 | 305+203 |

L is the layout, sent only when the screen does not already hold that hash. S is the page's initial state. The
lab wall's state is mostly sparkline points: 48 points × 4 trends on Servers. In binary each point is one byte; in
text it is "123," (about 3.6 B).

**Deltas, live (average bytes per message):**

| stream | msgs | fields changed/msg | 1.0 avg | json-keyed avg | json-array avg | tilde-text avg | cbor avg | msgpack avg | binary avg |
|---|---:|---:|---:|---:|---:|---:|---:|---:|---:|
| homelab_display sectionUpd#0 | 344 | 1.0 | 287 | 64 | 23 | 13 | 12 | 12 | 12 |
| homelab_display sectionUpd#1 | 28 | 1.5 | 648 | 83 | 35 | 23 | 21 | 20 | 20 |
| homelab_display time | 20 | 1.0 | 13 | 70 | 29 | 19 | 17 | 17 | 17 |
| homelab_display trendUpd#0 | 12 | 2.4 | 173 | 252 | 190 | 174 | 69 | 69 | 68 |
| nightstand_dev entityUpd (same page again) | 3 | 0.3 | 212 | 56 | 25 | 17 | 17 | 17 | 17 |
| nightstand_dev time | 20 | 1.0 | 13 | 70 | 29 | 19 | 17 | 17 | 17 |
| voice_dev date | 2 | 1.0 | 19 | 77 | 36 | 26 | 24 | 24 | 24 |
| voice_dev entityUpd (same page again) | 37 | 0.0 | 233 | 38 | 12 | 5 | 5 | 5 | 5 |
| voice_dev time | 22 | 1.0 | 13 | 70 | 29 | 19 | 17 | 17 | 17 |

"(same page again)": an `entityUpd` for a page already on the screen. 0.0 fields changed means it was identical,
and 2.0 would send nothing at all; the 5 B shown is the cost of an empty delta. `time` stays a delta here for
comparison, but in 2.0 the screen keeps its own clock (SNTP), so it goes away.

### 1.2 Where the firmware allocates

**The rule that decides internal RAM or PSRAM.** In ESP-IDF 5.5, `heap_caps_malloc_default()`
(`components/heap/heap_caps.c`) sends a request of up to `CONFIG_SPIRAM_MALLOC_ALWAYSINTERNAL` bytes to internal
RAM, and anything larger to PSRAM. Each side falls back to the other only when it fails. The Arduino-ESP32 sdkconfig
we build on (`framework-arduinoespressif32-libs/esp32s3/sdkconfig`) sets it to **16384**, and our
`custom_sdkconfig` in `platformio.ini` does not override it. `CONFIG_SPIRAM_MALLOC_RESERVE_INTERNAL=32768` keeps
32 KB for DMA-capable and explicitly internal requests. `malloc`, `new`, `std::string` and LVGL's
`LV_STDLIB_CLIB` all come through this path.

**One 1.0 message on its way in** (`board/net.cpp` → `main.cpp on_payload` → `core/protocol.cpp` →
`core/page_model.cpp` → `ui/*`):

| Step | Allocation | Where it lands |
|---|---|---|
| PubSubClient reads the packet | 64 KB buffer, allocated once (`setBufferSize(65535)`) | PSRAM (over 16 KB) |
| `on_message` → `g_in.emplace_back(payload, len)` | a copy of the payload, plus deque nodes (512 B) | internal (under 16 KB) |
| `parse_command` → `split_tilde` | `vector<string_view>`, grown by doubling (log₂ n reallocations) | internal |
| `Command::fields` | `vector<std::string>` (24 B each on the ESP32) plus one block per field over 15 chars | internal |
| `PanelState::apply` | the page model's strings, kept | internal |
| `ui::rebuild()` (list, thermo, popup pages) | a whole new screen of LVGL objects, built **before** the old one is deleted | internal |
| `lv_label_set_text`, `ui::keep()` | label texts, kept for each screen | internal |
| Drawing | Tiny TTF glyph bitmaps (cache per font and size) and draw caches | internal until full |
| `WebSocketsClient` (voice) | each frame's payload, plus a copy into `g_in` | internal (JSON frames are small; `level` arrives about 10 times a second while listening) |
| mbedTLS (wss) | session buffers | PSRAM (`CONFIG_MBEDTLS_EXTERNAL_MEM_ALLOC=y` since 613cdaf) |
| Wi-Fi, lwIP | pbufs, management | PSRAM first (`CONFIG_SPIRAM_TRY_ALLOCATE_WIFI_LWIP=y`); RX/TX DMA buffers internal |

**Estimated parse cost of 1.0 on the ESP32.** These figures come from the field counts in the capture
(model: `tools/protocol2/parsecost.py`):

| Message | Fields | Allocations | Transient peak |
|---|---:|---:|---:|
| `sectionUpd` stats (287 B) | 39 | ~13 | ~2.1 KB |
| `sectionUpd` status (647 B) | 51 | ~23 | ~3.0 KB |
| `entityUpd` bedroom grid (297 B) | 38 | ~11 | ~2.0 KB |
| `entityUpd` thermostat (326 B) | 59 | ~11 | ~2.5 KB |

**The UI's heap, measured.** I built the firmware's own UI code (`native-render-sunton`: `src/ui`, `src/core`,
LVGL 9.6, the 4.3" fonts) with a malloc counter (`tools/protocol2/memshim.c`). It counts live bytes in
allocations under 16 KB, the ones that go internal on the device. I ran `tools/render/pages.txt` twice, which
draws every page type: screensaver, grid, entities, two thermostats, the light and shutter popups, a notification,
the doorbell, and the three lab wall data pages.

| Point | Live bytes under 16 KB (x86-64) | LVGL objects on screen |
|---|---:|---:|
| After `ui_init` | 53 KB | 3 |
| After the bedroom pages | 287 KB | 20 |
| After the lab wall pages (every page drawn once) | 590 KB | 97 |
| Second pass, caches warm | 575 to 615 KB | — |
| Same run with the glyph cache cut to 1 glyph per font | 283 KB at the end | 97 |

- About **300 KB is Tiny TTF glyph caches**: 20 font and size combinations, 128 glyphs each for Roboto and 32 for
  MDI. Every new page with a new size or new characters adds more. Glyph bitmaps are the same size on the ESP32.
- Rebuilding a page costs a transient **+7 to 9 KB** for a grid or entities page (16 to 26 objects) and **+14 KB**
  for the doorbell page, because the new screen exists before the old one is deleted. On list pages this happens on
  every `entityUpd`, which means every state change on the page.
- Parsing a message is small next to that: 1.3 to 3 KB peak on the host, freed at once.

On the ESP32, pointers are 4 bytes, so objects and strings take roughly 60 to 70 % of the host figures. Glyph
bitmaps take 100 %. Even halved, the UI's demand is several times the board's internal heap of about 300 KB. Under
the 16 KB rule, internal RAM is always full of UI memory, and Wi-Fi and lwIP get what is left, in pieces. More
pages, such as voice_dev's new office pages, mean more glyph sizes and more objects, and so a worse squeeze.

## 2. Quick wins in 1.0 (no protocol change)

Ordered by internal RAM saved for the effort. **Q1 and Q2 are on main in 4640415** (`board/lv_mem_psram.cpp`,
`CONFIG_SPIRAM_MALLOC_ALWAYSINTERNAL=1024`), built for every board but not yet run on one; Q3 to Q7 are open. Each can be tested on voice_dev and watched in the
`[voice] ... heap internal N free (min M, largest L)` line and the `[net] offline ...` line.

| # | Change | Internal RAM saved (estimate) | Risk / cost |
|---|---|---|---|
| Q1 | **LVGL in PSRAM**: `LV_USE_STDLIB_MALLOC LV_STDLIB_CUSTOM` with `lv_malloc_core`/`lv_realloc_core`/`lv_free_core` calling `heap_caps_*(…, MALLOC_CAP_SPIRAM \| MALLOC_CAP_8BIT)`, falling back to the default heap | Everything LVGL holds: objects, styles, label texts, glyph caches, draw caches. On the device that is most of the internal heap the UI holds today (its demand is in the hundreds of KB) | About 15 lines. Drawing reads glyphs from PSRAM through the 64 KB data cache. Check frame time on the 7B and the `/screenshot` path. The framebuffers are already in PSRAM. |
| Q2 | **`CONFIG_SPIRAM_MALLOC_ALWAYSINTERNAL=1024`** (from 16384) in `custom_sdkconfig` | Every `std::string`, `vector` and `deque` over 1 KB: the MQTT and voice queues, parsed payloads, doorbell bookkeeping. 2 to 3 KB of churn per message, and the fragmentation it causes | One line. Anything that must be internal already asks for it (task stacks, DMA, Wi-Fi). Check OTA writes, ISRs, and flash operations with the cache disabled. With `SPIRAM_FETCH_INSTRUCTIONS`/`RODATA` the cache stays on during flash writes, and the doorbell frame and mbedTLS already live in PSRAM. |
| Q3 | **Fewer glyph caches**: fewer distinct font sizes (20 today), and 32 to 64 glyphs per text font instead of 128 | Up to ~150 KB of glyph cache, wherever it lives | Some re-rendering of glyphs. Moot for internal RAM after Q1, still worth it for PSRAM. |
| Q4 | **No rebuild on a value change**: when an `entityUpd` keeps the page's layout (same items, types and names), update the existing labels and icons in place, as cardData sections already do | The transient +7 to 15 KB per update, and the fragmentation it leaves | Moderate. The page model already holds the old and new items, so comparing them is cheap. |
| Q5 | **No copy into `std::string` on receive**: `on_message` copies into a PSRAM ring (a 16 KB arena); `parse_command` returns views into it; `Command::fields` becomes `std::string_view` | ~1 KB per message (the copy, plus 24 B per field) | Small. `PanelState` copies what it keeps, as now. |
| Q6 | **Drop `level` early on the voice link**: coalesce levels in `on_event` (keep the newest) instead of queuing each one as a `std::string` | A few hundred bytes of churn per second while listening | Trivial. |
| Q7 | **Add-on**: send `time~` only to online panels; leave cardData sections unsent when only a sub-second-noisy value moved (round watts to 5) | Wire only | Add-on side; optional. |

PubSubClient's buffer is **already in PSRAM**: 65,535 B is over the threshold. mbedTLS has been in PSRAM since
613cdaf. So "move the MQTT buffer to PSRAM" saves nothing more.

Q1 and Q2 together are the fix to try before any protocol work (now in 4640415; device test pending). If voice_dev still drops off with them in, the
cause is somewhere else (Wi-Fi itself, the router, lwIP), and the internal heap logs will show it.

## 3. Protocol 2 design

### 3.1 Principles

1. **Layout once, state often.** A page's structure is sent once and cached on the screen, keyed by a hash of its
   encoded bytes. That structure is page type, title, navigation, sections, item kinds, icons, labels and units.
   After that only state travels.
2. **Slots, not entity IDs.** Each stateful thing on a page has a small index (0 to 255), assigned by the server.
   Events from the screen name the slot, and the server maps it back to the entity. The screen never sees
   `sensor.frigate_nvidia_geforce_rtx_3080_gpu_load`.
3. **Codes, not names.** Icons are 16-bit MDI indexes (code point − 0xF0000). Colours are RGB565 numbers (as now)
   or a palette index. Levels, status states (up, warn, down, unknown) and item kinds are small integers.
4. **The server formats.** Values arrive as display strings ("552 W", "10 min runtime"), as in 1.0. The firmware
   stays a renderer, and number and unit formatting stays in one place (Python).
5. **Apply in place.** A delta changes the text or style of an object that already exists. A page is rebuilt only
   when its layout hash changes.
6. **Zero copy.** The screen parses straight out of the receive buffer, which is in PSRAM after Q2. Strings are
   views until they are handed to LVGL, which copies them into its own heap, in PSRAM after Q1.

### 3.2 Messages

Every message is a CBOR array whose first element is the message kind. The second element is the page ID: a small
integer, chosen by the server per screen.

**Server to screen:**

| Kind | Array | Meaning |
|---|---|---|
| 1 `layout` | `[1, page, hash, type, title, nav, sections...]` | A page's structure. `hash` is a 32-bit FNV-1a of the encoded layout. Sent only when asked for (`need`), or pushed for the next page in a carousel. |
| 2 `show` | `[2, page, hash, seq]` | Show this page. If the screen lacks `hash`, it answers `need`. |
| 3 `state` | `[3, page, seq, [[slot, fid, value], ...]]` | Full state of the page (after `show` or `resync`). |
| 4 `delta` | `[4, page, seq, [[slot, fid, value], ...]]` | Only what changed. `fid` names the field: 0 value, 1 sub, 2 level, 3 icon, 4 colour, 5 state, 6 detail, 7 permille, 8 summary, 9 points, 10 lo, 11 hi. A field the screen does not know is skipped. |
| 5 `screen` | `[5, key, value]` | Settings that are not part of a page: dim levels, timeout, background, clock format. These replace `dimmode~`, `timeout~` and `color~`. |
| 6 `popup` | `[6, kind, slot, [...]]` | Detail popups (light, shutter, thermostat modes, notify), same idea. |
| 7 `frame` | `[7, seq, chunk, of, bytes]` | Doorbell JPEG, in chunks of 8 KB or less. |

**Screen to server:**

| Kind | Array | Meaning |
|---|---|---|
| 32 `hello` | `[32, {proto}, fw, board, w, h, caps, cached hashes...]` | First message. `cached` lists the layouts it already holds, so the server skips them. |
| 33 `need` | `[33, hash]` | Send this layout. |
| 34 `ack` | `[34, page, seq]` | Applied through `seq` (see [3.5](#35-backpressure-and-acks)). |
| 35 `resync` | `[35, page]` | A gap or a bad message: send `state` again. |
| 36 `tap` | `[36, page, slot, action, value?]` | Replaces `event,buttonPress2,<entity>,<action>`. |
| 37 `open` | `[37, page, slot]` | Replaces `pageOpenDetail`. |
| 38 `sleep`, 39 `frameAck`, 40 `sensor` | … | Sleep reached, doorbell frame drawn, lux and backlight readings (Homespeak publishes these to HA). |

Example. The Servers stats tile "Closet power" (page 2, section 0, slot 0) goes from 552 W to 558 W:

```
1.0  (287 B + 36 B MQTT): sectionUpd~0~stats~~~4~4~sensor.server_closet_power_power~~Closet power~558~W~~0~1~sensor.apcups_load~~UPS load~29~%~...
2.0  (12 B, CBOR):        [4, 2, 7, [[0, 0, "558"]]]   = 84 04 02 07 81 83 00 00 63 35 35 38
```

### 3.3 Encoding

Sizes are in [1.1](#11-wire-traffic). Code size is ESP32-S3 `.text` from
`xtensa-esp32s3-elf-g++ -Os -mlongcalls`, measured on single files before link-time garbage collection, so
treat it as an upper bound. The current 1.0 parser and page model are 4.9 KB + 14.6 KB.

| Encoding | Delta size | Reader code | Allocations on parse | Strings | Tools | Notes |
|---|---|---:|---|---|---|---|
| JSON with keys (the old "JSON 2.0" plan) | 4 to 5× the others | 6.9 KB (ArduinoJson, already linked) | a `JsonDocument` (internal heap) | copied | everything | the biggest and the most allocation |
| JSON arrays | +2 to 10 B | 6.9 KB (already linked) | `JsonDocument` | copied | everything | |
| Tilde text (1.0 style) | +1 to 4 B; trend points 2.5× | 0.4 KB | none | in place | `mosquitto_sub`, the render tool | needs `~` and newline escaping; binary data (frames, points) does not fit |
| MessagePack (ArduinoJson) | = CBOR | +2.9 KB on top of JSON | `JsonDocument` | **copied** (ArduinoJson 7 has no zero-copy mode) | many | |
| CBOR, tinycbor | = binary | 4.8 KB | none | in place | many (RFC 8949) | `espressif/cbor` is in `custom_component_remove`; it would have to be vendored |
| **CBOR subset, our own reader** | = binary | **0.76 KB** (sketch, tested on the host with ASan) | none | in place | many | uint, negint, bytes, text, array; definite lengths only |
| Custom binary (varints) | smallest, by 0 to 2 B | 0.36 KB | none | in place | ours only | nothing to gain over CBOR but 400 B |

Parse time is negligible for all of them at 240 MHz (tens of bytes, a few microseconds). The difference that
matters is allocation: the JSON and MessagePack readers build a document on the heap for each message, and with
the 16 KB rule that heap is internal.

**Choice: the CBOR subset.** It has the smallest size of any standard format, a reader under 1 KB that allocates
nothing and leaves strings in the receive buffer, and debugging with any CBOR tool (`python -m cbor2.tool`,
cbor.me). It is easy to write in Homespeak (`cbor2.dumps`). Byte strings carry sparklines and doorbell frames
without base64. Arrays with field IDs let either side add fields: an unknown `fid` or extra trailing elements are
skipped. The reader must check the whole message before applying any of it (one validation pass, then one apply
pass), so a truncated message changes nothing.

### 3.4 The layout cache

- Layouts are 35 to 305 B each, and a screen has 3 to 8 pages. The cache is a 16 KB PSRAM arena, evicting the
  least recently used, keyed by `hash`. The screen lists the hashes it holds in `hello`, so after a reconnect
  nothing is resent. After a reboot the screen asks again (`need`): a page costs ~300 B once.
- **Not in flash.** Writing layouts to flash buys under 2 KB per boot and costs flash wear, a filesystem, and room
  the CrowPanel's 4 MB does not have. No.
- A page edited in Homespeak gets a new hash. The next `show` carries it, and the screen asks for the new layout
  and rebuilds that page. Slots are per layout, so the server never applies a delta to a layout the screen does
  not have. A `show` always comes first.

### 3.5 Backpressure and acks

- Each page's state has a `seq`, incremented by each `state` or `delta`. The screen acks the highest `seq` it has
  applied: after each `state`, otherwise at most every 500 ms while deltas are coming in, and on idle.
- The server keeps at most **4 unacked messages** per screen. Beyond that it **coalesces**: it keeps the newest
  value per (slot, fid) and sends one delta when an ack comes in. A slow screen gets fewer, fuller deltas, never a
  queue. This replaces the screen's current answer to overload, which is a 64-message inbound deque that drops
  the oldest.
- A gap in `seq`, or a message that does not parse, gets `resync` from the screen and a full `state` from the
  server.
- Doorbell frames keep their own ack (`frameAck`, as today). A frame goes out in chunks of 8 KB or less, so voice
  messages are not stuck behind a 60 KB frame on the shared link. The server sends the next frame only after the
  screen's `frameAck` (5 s timeout for a lost ack), and re-encodes frames to about 20 KB.
- On a weak Wi-Fi link a frame can take many seconds to arrive, and whatever the server sends after it waits
  behind it (voice_dev, RSSI about -75, 2026-12-16: a quarter of its 1400-byte packets lost, 40 KB in about 20 s).
  So the screen calls its link dead only when nothing at all has come from the server for 45 s
  (`core/link_liveness.h`, a ping every 15 s), not when one pong is 5 s late, and the server allows a screen 60 s.

### 3.6 Versions and fallback

This follows the voice link's rules (Homespeak `docs/protocol.md`, "Versions"): `{major, minor}`, a different
major stops the link (close code 4001), and new fields and messages are minor.

- The screen adds a `p2` capability to both announcements: `caps=...+p2` in 1.0's `event,startup`, and
  `caps.screen: "2.0"` in the voice `hello`.
- Homespeak's screen engine answers on the voice link with a `layout`/`show` for screens that have `p2` and are
  enabled for it in `devices.yaml`, per screen. Otherwise it keeps sending 1.0 on MQTT.
- **Fallback.** While a screen is on 2.0 it ignores `CustomSend` but stays subscribed. If the wss link is down
  for more than 60 s, it goes back to 1.0 by sending `event,startup` on MQTT, and the add-on or Homespeak serves
  it as today. When the link comes back and 2.0 resumes, it stops answering 1.0. A screen is never driven by both
  at once: the server stops 1.0 for a screen when it sees that screen's 2.0 `hello`.
- The firmware keeps the 1.0 code (~20 KB) until every screen has run 2.0 for a few weeks (phase 5). The CrowPanel
  has about 100 KB free in its slot, so both fit.

### 3.7 One link for voice and screens

Today a voice screen keeps two connections: MQTT (plain TCP, PubSubClient) and wss to Homespeak (TLS, pinned
certificate). In 2.0 the screen protocol travels on the wss link:

- **Framing.** Voice keeps JSON **text** frames, unchanged. Screen protocol 2 uses **binary** frames. A screen link
  carries no audio (Homespeak `docs/protocol.md`, "Screen ↔ server"), so binary frames are free for it. Neither
  side needs a channel byte.
- **In Homespeak.** The `/v1/screen` endpoint lives in the voice engine today. It hands binary frames to the screen
  engine over the supervisor's local IPC and sends its replies back. The voice engine keeps running when the
  screen engine restarts (the plan's isolation rule). If the screen engine is down, frames are dropped and the
  screen's `resync` brings it back. The alternative, a second endpoint served by the screen engine, keeps two TLS
  sessions and loses most of the gain.
- **Gains.** One TCP and TLS session instead of two connections. One login and pin instead of an MQTT password
  plus a voice token. One reconnect path (`net_watchdog` and the voice task stop arguing about which link is
  "online"). The screen link is encrypted, where MQTT is plain today. PubSubClient goes away (its 64 KB PSRAM
  buffer and its code). HA discovery of the screen's sensors moves into Homespeak (unified-app plan, phase 3), fed
  by the `sensor` message.
- **Costs.** Screens without voice still need the link: every custom screen gets a Homespeak device token (phase
  3's adoption already does this). One link going down takes both voice and screen down. Today they fail
  separately. The 1.0 fallback covers the screen side.
- **Internal RAM.** With mbedTLS in PSRAM, a TLS session costs only small internal structures (and Q1/Q2 move the
  rest). The saving from sharing is one TCP connection's lwIP state and one network task's stack (`net`, 8 KB,
  internal). That is modest. The main gain is operational.

### 3.8 The screen's side, in memory terms

- Receive: the WebSocket payload buffer is in PSRAM (Q2), and the reader walks it in place.
- Page model: a fixed array of slot records per page (field values as short strings in a PSRAM arena), not a
  `std::vector<Item>` of `std::string`s rebuilt on each message.
- UI: one LVGL object per slot field, registered at build time. A delta is `lv_label_set_text`, `lv_obj_set_style_*`
  or a glyph change on that object. A rebuild happens only for a new layout hash.
- No `std::string` is created per field. 2 to 3 KB of churn per message drops to zero.

## 4. Migration plan

This fits the unified-app plan's phases (`docs/plans/2026-12-14-unified-app.md`, section "Phases").

| When | What | Screens |
|---|---|---|
| **Now (1.0)** | Q1 + Q2 are in the firmware (4640415): test them on a board. Then Q4 and Q5. Measure internal heap on voice_dev for a week with its office pages. | voice_dev first, then nightstand_dev, then homelab_display (CrowPanel: check the slot size after each) |
| **Phase 2 (as planned)** | Homespeak's screen engine speaks **1.0** on MQTT, so the screens move with no firmware change. Record each screen's traffic for a day (the plan's phase 0 item). Those recordings become the 2.0 test fixtures. | all three, one at a time |
| **Phase 2.5 (new, 2 to 3 weeks)** | Homespeak: CBOR encoder, layout and slot table per page, delta engine with coalescing and acks, binary frames on `/v1/screen`, a `p2` switch per screen in `devices.yaml`. Firmware: CBOR-subset reader, layout cache, slot UI with in-place updates, `p2` capability, fallback to 1.0. The render tool (`tools/render`) learns a text form of 2.0 so snapshots cover both. | voice_dev, then the bedroom after a week, then the lab wall after another |
| **Phase 3** | Discovery and sensors through Homespeak; per-device tokens. Screens on 2.0 send lux and backlight by `sensor`. | |
| **Phase 5** | Remove 1.0 and PubSubClient from the firmware once every screen has had 2.0 for a few weeks. Keep a 1.0 build tagged for rollback. The plan's "JSON 2.0" becomes this CBOR 2.0; screen classes and per-class layouts can ride in `layout` (a field for the class). | all |

The NSPanel (kitchen_panel) stays on the add-on and 1.0, as the plan says.

## 5. Open questions

1. **Office pages.** They are not in the add-on's live configuration. Where are they configured, and what card
   types do they use? If they are cardData, the lab wall numbers apply.
2. **voice_dev's state right now.** At 21:02 it was offline with a `panic` boot report and a rollback from
   `a893733`, and at 21:15 it was reflashed over USB to `4640415`. Settle which build it runs before Q1/Q2 go on
   it, so the two causes don't get mixed up.
3. **Q1 and drawing speed.** Glyphs and objects in PSRAM: measure frame time on the 7B (1024×600) and the
   CrowPanel before rolling out.
4. **The voice-link coupling.** Is one link down for both voice and screen acceptable, given the MQTT fallback?

## 6. Wire format, as built

This is what the firmware speaks (`src/core/p2.h`), and what Homespeak's encoder must send. Where it differs from
the sketch in [3.2](#32-messages), this section wins. `tools/protocol2/p2enc.py` is a reference encoder for it, and
the native test `test_p2_fixtures` checks that the firmware reads its output of every 1.0 fixture into the same
page model as the 1.0 parser does ([tools/protocol2/README.md](../tools/protocol2/README.md)).

Replayed through it, 20 minutes of the lab wall at the design capture's rates (`p2replay.py --synthetic`) go from
6.45 KB a minute on 1.0 (with MQTT headers) to 0.32 KB on 2.0 (with WebSocket headers), 95 % less; the stats
update averages 13 B. Page loads are a little bigger than the sketch's positional estimate, because each state
field carries its slot and fid: the Servers page is 320 B of layout (once) and 535 B of state, against 291 and
433 in [1.1](#11-wire-traffic).

### 6.1 Framing and values

- Every message is **one CBOR array** in **one binary WebSocket frame** on `/v1/screen`. Element 0 is the kind.
- Only the subset: unsigned and negative integers, byte strings, text strings, arrays; definite lengths; at most
  8 levels deep. A map, tag, float, `true`/`false`/`null` or an indefinite length makes the whole message invalid.
  Encode with the shortest heads (`cbor2` does by default; never send Python `bool` or `None`).
- The screen checks the whole message before applying any of it. A message that is not valid CBOR in the subset,
  or whose shape is wrong (a text where a number belongs, too few elements), changes nothing, and the screen sends
  `resync` for the shown page.
- Readers skip what they do not know: extra trailing elements of any array, unknown message kinds, unknown
  `screen` keys, and an unknown `fid` in a change. That is how either side adds things in a minor version.
- **Icons** are an unsigned MDI index, the code point minus `0xF0000` (`mdi:lightbulb` U+F0335 is `0x335`); 0 is
  no icon. Where 1.0 put text in an icon's place (a grid sensor's value, a weather day), the icon is a text
  string instead. **Colours** are RGB565 unsigned integers, as in 1.0. **Text** is UTF-8, with `\n` for a line
  break.

### 6.2 Server to screen

| Kind | Message | Notes |
|---|---|---|
| 1 | `[1, page, hash, type, title, nav, body, ...]` | A layout. `page` 0..255 is the server's page ID for this screen. `hash` is 32-bit FNV-1a over the encoded bytes from `type` to the end of the message; the screen refuses a layout whose bytes do not match. Sent only to answer `need`, or ahead of time for a page the screen will show next. |
| 2 | `[2, page, hash, seq]` | Show this page. If the screen holds `hash` it builds the page from the cached layout and waits for its `state` (the old page stays on screen until then); else it answers `need`. `seq` is informational. |
| 3 | `[3, page, seq, changes]` | The page's full state; every slot's fields. Always follows a `show`, and a `layout` sent to answer `need`. Resets the screen's `seq` for the page. Acked at once. |
| 4 | `[4, page, seq, changes]` | Changes since `seq - 1`. A delta for another page is dropped; a repeat (`seq` not above the last) is dropped; a gap makes the screen `resync`. |
| 5 | `[5, key, value]` | Screen settings: key 1 dim `[dim %, active %, background RGB565]` (as `dimmode~`), 2 sleep timeout in seconds, 3 the screensaver's date text (send it when it changes, once a day), 4 clock style, 1 for 12-hour, 5 density (0 comfortable, 1 compact), 6 home layout (0 classic, 1 split: the clock and the sensors as chips on the left, the page buttons on the right). Density sizes the home, grid and entities pages from the panel's pixel density: comfortable keeps the 4.3"'s physical tile size (the 4.3" draws exactly as before), compact fits more; grids reflow to as many columns as fit and a long entities list takes two columns on a wide canvas. Keys 5 and 6 only to a screen whose caps say `layout`; older firmware skips unknown keys. No `time`: the screen keeps its own clock (SNTP). |
| 6 | `[6, kind, slot, fields]` | A popup's content: kind 1 light, 2 shutter (`fields` are 1.0's `entityUpdateDetail` fields after the entity, text or integers; shown only if the screen opened that slot's popup), 3 notify (`slot` unused, `fields` are all of 1.0's notify fields; opens the popup). Sent again while it is open to update it. |
| 7 | `[7, seq, chunk, of, bytes]` | A doorbell JPEG, or a photo on the photo page, in chunks of 8 KB or less, `chunk` 0..`of`-1 in order. A missing chunk drops that frame. The screen answers each drawn frame with `frameAck` (a photo once it is on the panel, after its transition). |
| 8 | `[8]` | Release: the server no longer drives this screen on protocol 2 (its `protocol: 2` was turned off). The screen goes back to 1.0 at once and announces on MQTT. Any later server message takes it again. |
| 9 | `[9, set, [[id, size], ...]]` | **cachePlan** (SD card cache, only to a screen whose caps say `cache`; [plan](plans/2026-12-18-sd-cache.md)): the items of `set` (1 photos) the screen should hold. `id` is 16 bytes, the first half of the SHA-256 of the item's bytes. The screen deletes held items not in it and answers `cacheState`. |
| 10 | `[10, id, offset, bytes]` | **cachePut**: a chunk (4 KB or less) of item `id`, written to `<id>.tmp`; renamed into place once all of it is there and its hash matches `id`. Answered by `cacheAck`. |
| 11 | `[11, seq, id]` | **frameFromCache**: show held item `id` as photo frame `seq` (opened with the key, then as a `frame`). Answered by `frameAck` once it is on the panel, or `cacheMiss`. |
| 12 | `[12, key]` | **cacheKey**: the 32-byte AES-256-GCM key the photo items are sealed with (`"NSC1" | nonce 12 | ciphertext | tag 16`, additional data `"NSC1"`). Sent after every hello; kept in RAM only, forgotten when the link drops. |

`changes` is `[[slot, fid, value], ...]`. **Layout bodies** (`nav` is `[prev, next]`, each `[]` or
`[slot, icon, colour]`):

| type | page | body |
|---|---|---|
| 1, 2, 3 | cardGrid, cardGrid2, cardEntities | `[[slot, kind, icon, colour, name], ...]`. `kind`: 0 delete (an empty place), 1 light, 2 switch, 3 shutter, 4 button, 5 text, 6 input_sel, 7 number, 8 fan, 9 media_pl, 10 timer; or the 1.0 type as text. |
| 4 | cardThermo | `[slot, unit_icon, min, max, step, detail, lbl_current, lbl_state, lbl_action, [[slot, icon, hvac_mode], ...]]`. Temperatures in tenths. `detail` 1 if there is a thermostat popup. At most 8 modes. |
| 5 | cardData | `[layout, page_index, pages, header_slot, [[slot, type, title, columns, [[slot, icon, label, unit, trend], ...]], ...]]`. `layout` as 1.0 (`top-bottom`, ...). Section `type`: 1 stats, 2 status, 3 trend, 4 gauge, 5 alerts (or text). `trend` 1 if a stats tile has a sparkline. At most 4 sections. Alerts sections list no items: their rows are state. |
| 6 | screensaver | `[[weather slot, ...], [status slot, status slot]]`. `title` is empty. |
| 7 | cardDoorbell | `[timeout_s]`. `title` is the caption. No state. |
| 8 | cardPhoto | `[transition, show, weather slot, taken slot, place slot]`: the photo screensaver (Homespeak). `transition` 0 cut, 1 dip (the backlight dims 0.3 s, the photo swaps, 0.3 s back up), 2 cross-fade (0.8 s); anything else is a dip. `show` bits: 1 the time, 2 the date (the screen's own clock, as on the screensaver). `title` is empty. The photos come as `frame` messages: a full-screen baseline JPEG made for the board. A tap anywhere sends `bExit` with target `screensaver`. Only for a screen whose hello caps say `photo`. |

**Fields by slot** (a `fid` a slot does not use is skipped):

| slot | fids |
|---|---|
| nav button | 3 icon, 4 colour |
| list item | 0 value (text), 1 name, 3 icon, 4 colour |
| thermostat (its main slot) | 0 current (text, "66 °F"), 5 state text, 11 setpoint (int, tenths), 10 low setpoint (int, tenths; -1 for one setpoint) |
| thermostat mode | 4 colour, 12 active (0/1) |
| data header | 0 problem count (uint), 2 problem level |
| data section | 8 summary, 13 rows (alerts: `[[state, label, sub], ...]`, state 0 note, 1 warning, 2 serious, 3 critical) |
| data item | 0 value, 1 sub (stats sub, status detail, gauge sub, trend's first stat), 6 trend's second stat, 2 level, 3 icon, 5 status state (0 up, 1 warn, 2 down, 3 unknown, or text), 7 gauge permille, 9 sparkline points (bytes, 0..254, 255 no data, at most 240), 10 / 11 sparkline low / high labels |
| weather | 0 value, 1 name, 3 icon (or text), 4 colour |
| photo weather | 0 value ("54°F"), 3 icon (or text), 4 colour; with no icon and no value it is not shown |
| photo taken, photo place | 0 value (text; empty: not shown) |
| screensaver status | 3 icon, 4 colour |

A change to a data item or section redraws that section in place. Any other change rebuilds the page, as 1.0's
`entityUpd` does today ([Q4](#2-quick-wins-in-10-no-protocol-change) is still to do).

### 6.3 Screen to server

| Kind | Message | Notes |
|---|---|---|
| 32 | `[32, [2, 0], fw, board, width, height, caps, [hash, ...]]` | On every link up, right after the voice JSON hello. `caps` as 1.0's startup (`cardData+touch+doorbell+lux+voice`), plus `photo` (the photo page; not in 1.0's caps), `layout` (screen keys 5 density and 6 home layout), `cache` (the SD card cache: the Sunton 4.3" with protocol 2, card or not), `swipe` (a nav tap that was a swipe says so, `swipe_next` / `swipe_prev`), `backlight-pwm` (the backlight dims; the CrowPanel 7.0's is on or off, so it doesn't say it) and `ota` (it takes `fw.offer`). Homespeak shows only what a screen says it can do (TaskTask/homespeak D124, `docs/protocol.md` "What a device can do"); a server that doesn't know a name ignores it. The hashes are the cached layouts, most recently used first (at most 32). |
| 33 | `[33, hash]` | Send this layout. Answer with the `layout`, then the page's `state`. |
| 34 | `[34, page, seq]` | Applied through `seq`: at once after a `state`; after deltas, 100 ms after the last one or at most every 500 ms. |
| 35 | `[35, page]` | Send the page's `state` again: a gap, a refused message, or the 1.0 `renderCurrentPage`. |
| 36 | `[36, page, target, action, value?]` | A tap: 1.0's `buttonPress2`. `target` is the slot, or text for a 1.0 name that is not a slot (`screensaver`, `popupNotify`, `cardDoorbell`). `action` and `value` are 1.0's strings (`OnOff`, `button`, `brightnessSlider`, `tempUpd`, `bExit`, ...). A sideways swipe on a page is a `button` tap on that side's nav slot with `value` `swipe_next` (right to left, the right-hand slot) or `swipe_prev` (left to right, the left-hand slot), so a server can tell it from a tap; one that reads only `action` navigates as for a tap. |
| 37 | `[37, page, slot]` | Open the slot's popup (1.0 `pageOpenDetail`). Answer with `popup`. |
| 38 | `[38, page]` | The sleep timeout passed on the page (1.0 `sleepReached`). |
| 39 | `[39, seq]` | Doorbell frame `seq` drawn, or photo `seq` on the panel. |
| 40 | `[40, kind, value]` | **sensor**: one reading, all integers. Kind 1 lux in hundredths of a lux (the subset has no floats; only with a VEML7700 fitted, caps `lux`), 2 backlight 0-100 %, the level applied, 3 Wi-Fi RSSI in dBm, live, 4 uptime in seconds (reserved, not sent yet). Sent while protocol 2 drives the screen: on change within the 1.0 MQTT path's dead bands (`core/lux_report.h`: 10 % or every 30 s; `core/backlight_report.h`: a point, at most every second, or every 30 s; `core/rssi_report.h`: 3 dB at most every 30 s, or every 5 min), and every known reading again with the server's first message on each link (or after a release, when it takes the screen again), so a reconnect restores them. The board reads RSSI on its network task once a second, never from the UI loop. A server ignores a kind it doesn't know. Homespeak publishes them to Home Assistant (TaskTask/homespeak #163, D142). |
| 41 | `[41, set, status, free MB, [id, ...]]` | **cacheState**: the card's status (0 ready, 1 no card or it does not answer, 2 no FAT filesystem, 3 failed), free space under the 1 GB cap, and the plan's items it lacks (as many as fit). Sent after `hello` on every link up, after each `cachePlan`, and whenever the card is mounted, pulled or fails. |
| 42 | `[42, id, offset]` | **cacheAck**: item `id` is on the card up to `offset` (its size: complete and checked; less: send from there; 0: start again, or not planned). Held back while the voice overlay or the doorbell has the screen, so the transfer pauses. |
| 43 | `[43, seq, id]` | **cacheMiss**: `frameFromCache` named an item the screen does not hold or cannot open; the server sends that photo live. |

### 6.4 Negotiation and fallback

- The screen speaks protocol 2 when its voice link is configured. It then says so twice: `caps=...+p2` in 1.0's
  `event,startup` on MQTT, and `"caps":{"screen":"2.0"}` in the voice link's JSON `hello`, followed by the binary
  `hello` above. Today's Homespeak and add-on ignore all three.
- The server answers only for screens switched to protocol 2 (Homespeak `devices.yaml`, `protocol: 2`). Its first
  binary message makes protocol 2 drive the screen: from then on the screen ignores `CustomSend` and image frames
  on MQTT and stops announcing there. The server must stop 1.0 for that screen when it gets the binary `hello`.
- If the voice link stays down for 60 s, the screen goes back to 1.0: it announces with `event,startup` on MQTT
  and takes whatever 1.0 sends. When the link is back, it sends `hello` again, and the server's first answer
  switches it to protocol 2 again. The layout cache survives all of this; a reboot empties it.

### 6.5 The screen's memory

- Received frames are copied into PSRAM by the link task and handed to the main loop through a 16-entry ring
  (itself in PSRAM). The session, its layout cache (16 KB budget, at most 32 layouts, least recently used
  evicted), its two 256-entry slot tables and the doorbell frame buffer (60 KB, allocated on the first frame) are
  all in PSRAM (`p2::set_allocator`). The reader allocates nothing and reads strings in place.
- What does go to internal RAM is the same as 1.0: the page model's strings (`PanelState`) and LVGL's text, which
  4640415 already sends to PSRAM for anything over 1 KB and for all of LVGL.
- Code size (crowpanel-7, against main at 5642a85): +19.0 KB `.flash.text`, +3.4 KB `.flash.rodata`, +56 B
  internal `.bss`. On top of the design-system redesign (664c9e5) the image is 1,976,560 B, 97.3 % of the
  1,984 KB OTA slot, leaving about 55 KB. Removing 1.0 in phase 5 gives back about 20 KB.

## 7. Server side: plan against Homespeak's screen engine

Not built. Planned against Homespeak main at 595adfa (phase 2, PR #11 merged): `src/homespeak/screens/`
(`engine.py`, `render.py`, `service.py`), a separate `screens` process with its control API on 127.0.0.1:8791,
while the `voice` process owns `/v1/screen`. Today's engine renders each page to 1.0 tilde messages
(`render()` → `Frame.messages`) and publishes them on MQTT; `protocol: 2` in `screens/<name>.yaml` is stored
and reported, and `driver_for` answers `2-pending` (decision D30).

**Keep `render()` as the one source of truth.** The protocol 2 driver takes the same `Frame.messages` and
translates them with a port of `tools/protocol2/p2enc.py` (`Screen.feed`), which `test_p2_fixtures` already holds
to the firmware. Translation costs microseconds per update, needs no second renderer, and keeps 1.0 and 2.0
pixel-identical by construction. Rendering straight to protocol 2 can come in phase 5, when 1.0 goes.

| Piece | Where | What |
|---|---|---|
| Encoder and translator | `screens/p2.py` | `p2enc.py` ported (MIT, same owner), plus per page a slot → entity map (list items, thermostat and its modes, data items, nav `navigate.<page>`, the data header's problems target), and per screen the layouts the screen holds (from `hello`), the page shown, `seq`, the last value sent per (slot, fid), and pending changes. Golden test: Homespeak's `render()` on the nightstand-screen fixtures' pages, translated, must equal `test/fixtures/p2/*.p2` byte for byte (vendored). |
| Driver choice | `render.driver_for`, `engine.show` / `refresh_current` / `tick` | `"2"` when the doc says `protocol: 2`, the screen is enabled, and its binary `hello` is in; else 1.0 as today. `_publish_frame` sends a 2.0 frame's messages to the relay instead of MQTT. Never both: a screen on 2.0 gets nothing on `cmnd/<topic>/CustomSend`. |
| Events | `engine.on_p2` | `tap` → slot to entity → the existing `_press(name, entity, action, value)` (a text target is passed as is: `screensaver`, `popupNotify`, `cardDoorbell`). `open` → `_detail` → `popup` (kind from the item: light 1, shutter 2), `fields[1:]` of `light_detail` / `shutter_detail`. `sleep` → as `sleepReached`. `resync` → the page's full `state`. `need` → `layout`, then `state`. `ack` → release the window. `frameAck` → the camera loop's waiter, as now. |
| Window | `p2.py` | At most 4 unacked `state`/`delta` per screen. Beyond that, merge into pending (newest value per slot and fid) and send one delta on the next ack. A screen that acks nothing for 10 s gets a full `state` on its next ack or `resync`. |
| Settings | `tick` | `time~` becomes one `[5, 4, 12h]`; `date~` a `[5, 3, text]` when it changes; `dimmode~` and the brightness schedule `[5, 1, [dim, active, bg]]`; `timeout~` `[5, 2, s]`. Unchanged settings are not resent. |
| Doorbell | `_camera_loop` | The same loop; each JPEG as `frame` chunks of 8 KB on the relay instead of `cmnd/<topic>/Image`. |
| Release | `reload` | A screen whose `protocol: 2` is turned off (or that is disabled) while its link is up gets `[8]` and is served 1.0 from its next `event,startup`. |
| Relay | `voice/app.py screen_ws` ↔ `screens/service.py` | The voice process opens one local WebSocket per screen to the screens process (`ws://127.0.0.1:8791/p2?name=<screen>`, the control token), on the screen's first binary frame, and passes binary frames both ways; text frames stay in the voice process. It keeps the screen's last `hello` and replays it whenever the relay reconnects, so a restarted screens process picks the screen up again (the screen sends `hello` only when its own link comes up). Screens process down: frames are dropped; the voice side keeps working (the isolation rule). Screen link closed: the relay closes, and the screens process forgets the screen's 2.0 state; if the screen falls back it announces on MQTT and gets 1.0. |
| Status | `engine.status` | `protocol` reports what is live per screen (`1.0`, `2`), the layouts the screen holds, bytes sent per minute, unacked count. |

**Steps** (after a go-ahead, each with tests, on Homespeak's own review practice): (1) `p2.py` and its golden
test; (2) the relay, both processes, with a fake screen in the tests; (3) the driver, events and window in the
engine; (4) settings, popups and doorbell frames; (5) status, docs (`docs/screens.md`, `screen-protocol-2.md`,
the `devices.yaml` mention there is really `screens/<name>.yaml`), then voice_dev on a USB-flashed firmware.

## Appendix: reproducing the numbers

- **Wire sizes:** `python3 -I tools/protocol2/p2size.py . <capture.tsv>`. The capture is `mosquitto_sub -F
  '%U\t%t\t%l\t%r\t%p'` on the topics in [1.1](#11-wire-traffic). It holds house data, so it is not committed.
- **UI heap:** build `tools/protocol2/memshim.c` as `libmemshim.so`, link `native-render-sunton` with
  `-L<dir> -lmemshim -Wl,-rpath,<dir>`, have `render_main.cpp` print `shim_live_small` after each payload, and run
  `tools/render/pages.txt` twice.
- **Code size:** the readers in [3.3](#33-encoding), compiled one file at a time with
  `xtensa-esp32s3-elf-g++ -Os -mlongcalls -ffunction-sections -fdata-sections -c`, then `xtensa-esp32s3-elf-size`.
  ArduinoJson 7.4.3; tinycbor from `espressif__cbor` 0.6.1.
