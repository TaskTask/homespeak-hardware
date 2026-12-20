# Design system

Every screen the firmware draws, on every board, takes its colours, type sizes, spacing, corner radii and motion
from one place: `src/ui/theme.h` (tokens and helpers) and `src/ui/theme.cpp` (the themes and the Homespeak mark).
A look is changed there and nowhere else. The firmware is the screen firmware of
[Homespeak](https://homespeak.app), and its own screens (boot, setup, messages) carry the Homespeak brand.

| | 800x480 | 1024x600 |
|---|---|---|
| Boot | ![](../test/snapshots/sunton-4.3/boot-home-assistant.png) | ![](../test/snapshots/waveshare-7b/boot-home-assistant.png) |
| Setup portal | ![](../test/snapshots/sunton-4.3/setup-portal.png) | ![](../test/snapshots/waveshare-7b/setup-portal.png) |
| Home | ![](../test/snapshots/sunton-4.3/home.png) | ![](../test/snapshots/waveshare-7b/home.png) |
| Thermostat | ![](../test/snapshots/sunton-4.3/thermo-ac.png) | ![](../test/snapshots/waveshare-7b/thermo-ac.png) |

Every page for every board is in `test/snapshots/<board>/`, drawn by the firmware's own UI code on the desktop
(`tools/render/README.md`).

## Brand

- **Mark.** The Homespeak icon from `TaskTask/homespeak` (`brand/homespeak.svg`, MIT, same author): a house whose
  door is a voice (three level bars) on a rounded deep-teal tile. The firmware draws it with LVGL shapes
  (`ui_brand_mark(parent, px)`: a gradient rounded rectangle, a triangle and lines for the roof, rounded bars),
  so it is sharp at any size and costs no image in flash and no buffer in RAM.
- **Wordmark.** "Homespeak" in Nunito ExtraBold, the rounded face the brand names. Only its letters are embedded
  (`assets/brand_wordmark.ttf`, 2.9 KB, built by `tools/brand_font.py`; SIL Open Font License 1.1,
  `assets/LICENSE-nunito.txt`). `ui_font_brand(px)` falls back to Roboto Medium where a build has no wordmark font.
- **Where it shows.** The boot screen (mark, wordmark, version, the stages), the setup portal and "finish setup"
  screens (mark and wordmark top left, numbered steps, a QR code on a white card), and full-screen messages
  ("Settings erased"). The add-on's pages carry no logo: they belong to the home, not the brand.

## Colour

A theme (`ThemeSpec`) sets the colours. The page background stays the add-on's dimmode background (protocol 1.0's
`dimmode~...~<bg>`), and surfaces are mixed from it with the theme's tint, so every background the add-on offers
still reads.

| Token | `homespeak` (default) | `classic` | Used for |
|---|---|---|---|
| `theme_bg()` | the add-on's background | same | page background |
| `theme_surface()` | bg + 10% `#A8D0DA` | bg + 7% white | tiles, buttons, cards |
| `theme_surface_pressed()` | bg + 20% tint | bg + 22% white | a surface under a finger |
| `theme_line()` | bg + 16% tint | bg + 12% white | hairline edges, tracks, rules |
| `theme_text()` | `#EEF3F4` | `#FFFFFF` | primary text |
| `theme_text_dim()` | `#A3B4B9` | `#A8A8A8` | secondary text |
| `theme_text_faint()` | `#667A80` | `#606060` | captions, disabled controls |
| `theme_accent()` / `theme_on_accent()` | `#F7C873` / `#123847` | `#03A9F4` / white | the accent and text on it |
| `theme_ok/warn/serious/bad()` | `#6CC28F` `#E7B25A` `#F0905F` `#FF7A70` | the add-on's mockup colours | status levels |
| `theme_boot_bg()` | `#0F1D22` | black | boot and setup screens |

The amber accent is the icon's house; it is also kind to eyes at night, where a nightstand screen lives. Entity
icons keep the colour the add-on sends (on/off colours from the card config).

`theme_select("classic")` switches theme; nothing in protocol 1.0 sends a theme yet, so the firmware runs
`homespeak`. Homespeak can pick one later by name (a new theme is one more `kThemes` entry).

## Type

Roboto Regular and Medium (a Latin subset), MDI icons, and the wordmark face. Sizes are EU px (the NSPanel's
480x320 grid), scaled to the panel with `S()`; the firmware's own screens use `P()` (800x480 px, scaled).

| Token | EU px | 4.3" / 7B px | Used for |
|---|---|---|---|
| `type::kDisplay` | 96 | 144 / 180 | the clocks |
| `type::kHero` | 72 | 108 / 135 | the thermostat setpoint |
| `type::kHeadline` | 30 | 45 / 56 | a notification's heading |
| `type::kTitle` | 22 | 33 / 41 | title bars |
| `type::kBody` | 20 | 30 / 37 | entity names, values, button labels |
| `type::kLabel` | 18 | 27 / 33 | tile names, secondary text |
| `type::kCaption` | 16 | 24 / 30 | captions over values |
| `type::kMicro` | 14 | 21 / 26 | the smallest print |

Fonts are TTFs in flash rendered by LVGL's tiny_ttf, one instance per size, with their glyph caches in PSRAM.

## Space, shape and motion

- Spacing: `space::k1..k6` = 4, 8, 12, 16, 24 EU.
- Radii: `radius::kTile` 14 (tiles, cards, nav tiles), `radius::kButton` 12, `radius::kChip` 10; pills and
  chips are fully round.
- Surfaces (`ui_surface`): the surface colour with a 1 px hairline edge.
- Pressed (`ui_pressable`, applied by `make_button`): the pressed surface and an accent edge, eased in over
  `kPressMs` (90 ms) and out over `kReleaseMs` (160 ms). Only the pressed object redraws.
- Icon chips (`icon_chip`): an entity's icon on a round chip; when the entity is on, the chip and the tile's
  edge take a tint of the icon's colour, so on/off reads at a glance. An entity sent without an icon, or with one
  the font lacks, gets one for its type.
- Primary action (`set_button_primary`): the filled accent, once per screen (a notification's main button).
- Disabled (`set_button_disabled`): flat on the background, faint icon, not clickable.
- The active boot stage turns an accent arc (`lv_spinner`); nothing else animates continuously. Pages change
  without a screen transition: a fade would hold two screens and redraw the whole panel for every frame.

## Boot screen

Shown from power-on until the add-on draws its first page. The row of stages: **Wi-Fi**, **Server** (MQTT),
**Voice** (only with a voice server set) and **Home Assistant** (waiting for the add-on). Done stages are filled
amber with the line to the next one amber; the active one turns its arc; later ones are faint. Under them one line
says what it is doing ("Joining Wi-Fi "HomeNet"...", "Connecting to the server...", "Waiting for Home Assistant
to send a page..."), and the footer gives the panel name, IP address and board. A screen with no MQTT (paired with
Homespeak) shows **Pages** for the last stage, "Waiting for Homespeak to send a page...", and its device ID in place
of the panel name. `ui_set_boot_status(BootStatus)`
feeds it once a second (`main.cpp`).

## Memory and flash

- No images: the mark is shapes; QR codes are LVGL's (drawn into a canvas buffer from LVGL's heap).
- LVGL's heap, the font instances and their glyph caches are in PSRAM (`board/lv_mem_psram.cpp`); the themes
  and fonts are read-only data in flash. The design system adds about 200 bytes of static internal RAM (the boot
  status strings and the shared press transitions).
- The firmware logs internal RAM on every page change (`[mem] page ...`). On the desktop,
  `tools/render/mem.txt` draws every page ten times over and logs the heap after each round: the figure levels
  off as the font caches fill, as it did before the design system.
- Flash: the CrowPanel image grew by 14,220 bytes (1,939,290 -> 1,953,510 of its 2,031,616-byte OTA slot,
  95.5% -> 96.2%): the wordmark font, the boot/setup screens and LVGL's spinner.
