# Desktop renders of the panel UI

The `native-render` envs build the firmware's UI code (`src/ui`, `src/core`, LVGL and the board's fonts) as a
desktop program with no display, touch or network, one per board:

| env | board | panel |
|---|---|---|
| `native-render-sunton` | `sunton-4.3` | 800x480, full icon font |
| `native-render` | `crowpanel-7` | 800x480, icon subset |
| `native-render-7b` | `waveshare-7b` | 1024x600, full icon font |

The program reads a file of add-on payloads, one per line, exactly as they arrive on `cmnd/<panel>/CustomSend`,
and saves the screen as a PPM image at each `@shot <file>` line. Lines starting with `#` are comments. Other
directives: `@include <file>`, `@open <page> <entity>` (the panel opening popupLight or popupShutter itself, as
a tap does), `@image <file.jpg>` (a doorbell camera frame for the doorbell page, as on `cmnd/<panel>/Image`;
`test/fixtures/doorbell.jpg` is drawn by `doorbell_fixture.py`, not a photo), `@voice <json>` (a message from
the voice server to the screen: the voice overlay is drawn over the page; `voice.txt` draws a recipe), `@wait <ms>`
(the clock moves on), `@tap chip|rings|cancel|minimise|alert|gotit|alert-minimise [<id>]` (a finger on the timer and
alert screens: a timer chip, a ring chip, a timer's ×, Minimise, an alert's chip, Got it) and `@dark 0|1` (the light sensor says the room is dark; `timers.txt` draws the timer
screens into `docs/screenshots/timers/<board>`, `alerts.txt` the alerts into `docs/screenshots/alerts/<board>`), `@density comfortable|compact` and `@home classic|split` (the screen's density and home layout, as Homespeak's screen keys 5 and 6 set them; they hold until `@reset`) and `@reset` (a fresh boot). The firmware's own screens: `@boot wifi=0|1 mqtt=0|1 voice=-1|0|1
version=... board=... panel=... id=... homespeak=0|1 ssid=... ip=...` (the boot screen's stages; `homespeak=1` is a
screen with no MQTT, footed with its device ID `id`), `@setup <ssid> <pass>` (the setup
portal), `@finish <ssid> [<ip>]` (finish setup), `@pair-search`, `@pair-code <code>|<pin>|<server>|<device ID>` and `@pair-problem` (pairing, docs/pairing.md), `@offline` (the offline page) and `@message <title>|<detail>`; `@theme <id>` draws with another
theme (`classic`); `@mem <label>` logs the heap in use (glibc).

```sh
pio run -e native-render
.pio/build/native-render/program tools/render/lab-wall.txt     # writes docs/lab-wall/*.ppm
python3 -c "from PIL import Image; import glob, os
for f in glob.glob('docs/lab-wall/*.ppm'): Image.open(f).save(f[:-4] + '.png', optimize=True); os.remove(f)"
```

`lab-wall.txt` is what the add-on's `cardData` sent for the lab wall screen's three pages (docs/lab-wall-screen.md),
captured by running the add-on's card code over Home Assistant states.

## Page snapshots

`pages.txt` draws every page type (screensaver, home, grid, entities, two thermostats, the light and shutter
popups, a notification and the three data pages) from captured add-on payloads (`test/fixtures`, `lab-wall.txt`).
`snapshots.py` draws it for every board and compares each page with `test/snapshots/<board>/<page>.png`:

```sh
python3 tools/render/snapshots.py            # fails on a changed pixel or a new lint problem
python3 tools/render/snapshots.py --update   # accept a deliberate change (review the PNGs in the diff)
python3 tools/render/snapshots.py --web      # the browser build (tools/web) against the same snapshots
```

A failed page's new drawing is left in `test/snapshots/failed/<board>/` (not committed). `boot.txt` (the boot
screen through its stages, the setup portal, finish setup and a message) and `takeovers.txt` (the built-in
takeovers over each other in their order, a voice turn over them, and the header chips over the home page) are drawn
too, by the desktop render only: the browser build shows the add-on's pages. A full-screen opaque view on the top
layer (a takeover, the voice overlay) hides the page under it on purpose, so the lint doesn't call that page covered.

`mem.txt` draws the boot screens and every page ten times over and logs the heap after each round; the figure
levels off as the font caches fill (the board keeps LVGL's heap in PSRAM and logs internal RAM on every page
change):

```sh
.pio/build/native-render/program tools/render/mem.txt /tmp/mem | grep '^\[mem\]'
```

Every shot is also **linted** (`lint.cpp`): a label whose text is cut off by its own box (without "..."), that
runs off the screen or outside a parent that clips it, or that is covered by a later object with a background
or by another label's letters is reported, and fails the snapshots unless `test/snapshots/known-lint.txt` lists
it. This catches a clipped "PM" or a value running into its neighbour on one board but not another.

The program embeds the fonts when it is compiled: after changing `assets/*.ttf` (for example regenerating the
icon subset), delete `.pio/build/native-render*/tools` so it is rebuilt.
