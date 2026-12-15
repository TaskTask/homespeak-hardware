# The panel UI in a browser

`build.sh` compiles the firmware's UI (`src/ui`, `src/core` without the voice client, LVGL 9.6.0) with
Emscripten into WebAssembly, with no display, touch or network. Fed the add-on's messages, it draws exactly what
the panel draws: `python3 tools/render/snapshots.py --web` checks every page type for every board against the
same snapshots as the desktop render, pixel for pixel.

The NSPanel Lovelace UI add-on (rgregg/nspanel-lovelace-ui) ships the build in its editor to preview
`model: custom` panels (`frontend/nightstand/`, refreshed by its `scripts/update_nightstand_preview.sh`).

```sh
tools/web/build.sh      # Docker with the pinned emscripten/emsdk image; or EMCC=emcc tools/web/build.sh
```

Output in `tools/web/dist/` (not committed):

| file | |
|---|---|
| `nightstand-ui-800x480.mjs/.wasm` | the 800x480 geometry: the 4.3" Sunton and the CrowPanel 7.0 |
| `nightstand-ui-1024x600.mjs/.wasm` | the 1024x600 geometry: the Waveshare 7B |
| `nightstand-ui.js` | the API below |
| `fonts/` | Roboto Regular and Medium, the full MDI icon font and the CrowPanel's subset, the Homespeak wordmark's letters (Nunito), with their licences |
| `build-info.json` | the commit it was built from (and whether the tree was dirty), Emscripten, LVGL |

Panel geometry is fixed when compiling (`core/screen.h`), so there is one build per geometry. The fonts are handed
over at runtime (`NS_FONTS_EXTERNAL` in `ui/theme.cpp`), so the Sunton and the CrowPanel share a build and differ
only in the icon font, as on the boards.

## API (`nightstand-ui.js`)

```js
import { createScreen, BOARDS, boardForScreen } from "./nightstand-ui.js";

const screen = await createScreen("crowpanel-7");       // a key of BOARDS
screen.feed(["dimmode~10~100~6371~~0", "time~9:41 PM~", "pageType~cardData", "entityUpd~...", "sectionUpd~..."]);
screen.draw(canvas);                                     // canvas becomes 800x480; scale it with CSS
screen.tap(400, 240);                                    // -> ["event,buttonPress2,navigate.x,button"]
screen.lint();                                           // text cut off, off screen or covered; [] when clean
screen.reset();                                          // a fresh boot
boardForScreen("1024x600");                              // "waveshare-7b"; null for 800x480 (two boards)
```

Also `openDetail(page, entity)` (the panel opening popupLight / popupShutter itself), `image(jpegBytes)` (a
doorbell camera frame for the doorbell page, `pageType~cardDoorbell`; true when drawn), `advance(ms)`,
`touch(x, y, pressed)`, `pixels()` (RGBA bytes) and `events()`. It runs in Node too (`render.mjs`, used by the
snapshots). A page that loads it under a Content-Security-Policy needs `script-src 'wasm-unsafe-eval'`.

The C side is `web_main.cpp`: `ns_init`, `ns_feed`, `ns_frame` and the rest, each documented there.
