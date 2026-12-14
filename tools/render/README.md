# Desktop renders of the panel UI

`env:native-render` builds the firmware's UI code (`src/ui`, `src/core`, LVGL and the board's fonts) as a desktop
program with no display, touch or network. It reads a file of add-on payloads, one per line, exactly as they
arrive on `cmnd/<panel>/CustomSend`, and saves the screen as a PPM image at each `@shot <file>` line. Lines
starting with `#` are comments. It builds the CrowPanel's 800x480 geometry and icon subset.

```sh
pio run -e native-render
.pio/build/native-render/program tools/render/lab-wall.txt     # writes docs/lab-wall/*.ppm
python3 -c "from PIL import Image; import glob, os
for f in glob.glob('docs/lab-wall/*.ppm'): Image.open(f).save(f[:-4] + '.png', optimize=True); os.remove(f)"
```

`lab-wall.txt` is what the add-on's `cardData` sent for the lab wall screen's three pages (docs/lab-wall-screen.md),
captured by running the add-on's card code over Home Assistant states.

The program embeds the fonts when it is compiled: after changing `assets/*.ttf` (for example regenerating the
icon subset), delete `.pio/build/native-render/tools` so it is rebuilt.
