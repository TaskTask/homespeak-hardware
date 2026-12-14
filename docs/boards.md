# Supported boards

One code base, one PlatformIO environment per board. Everything except the board code (`src/board/`
display, touch, backlight, I2C pins) is shared, and the UI scales to each panel (`src/core/screen.h`).

| Board | Panel | Environment | Firmware image |
|---|---|---|---|
| Sunton ESP32-8048S043C (the bedroom units) | 4.3", 800×480 | `nightstand` | `.pio/build/nightstand/firmware.bin` |
| Waveshare ESP32-S3-Touch-LCD-7B, Touch version | 7", 1024×600 | `nightstand-7b` | `.pio/build/nightstand-7b/firmware.bin` |

```sh
pio test -e native-tests -e native-tests-7b   # unit tests with each panel's geometry
pio run -e nightstand                         # 4.3" firmware
pio run -e nightstand-7b                      # 7" firmware
pio run -e nightstand-7b -t upload            # first flash over USB (7B: the "UART1" Type-C port)
```

After the first flash both boards update over Wi-Fi with `scripts/ota_upload.py` (see the README). **Send each
board its own image.** The OTA page does not check which board an image was built for. A 4.3" image on the 7B
(or the reverse) boots with the wrong panel pins and a dark screen, but it still reaches Wi-Fi and MQTT, so the
3-minute rollback does not save you: recover with a USB flash. The boot log names the
board (`[boot] nightstand-screen <version> (waveshare-7b) ...`).

## Waveshare ESP32-S3-Touch-LCD-7B

Sources (all Waveshare's own):

- Wiki: <https://www.waveshare.com/wiki/ESP32-S3-Touch-LCD-7B> (pin tables, I2C address map, power notes).
- Demo code: <https://github.com/waveshareteam/ESP32-S3-Touch-LCD-7B> (the wiki's demo download), read at commit
  `1317c3c` (2026-12-03): `examples/Arduino/examples/15_LVGL_SLIDER/` `rgb_lcd_port.*`, `io_extension.*`,
  `gt911.*`, `i2c.*`, `15_LVGL_SLIDER.ino`.
- Schematic: `hardware/schematics/ESP32-S3-Touch-LCD-7B-Schematic.pdf` in that repo (also linked from the wiki);
  mechanical drawing and STEP model in `hardware/dimensions/`.

### What the firmware uses

| Function | 7B | Code |
|---|---|---|
| Module | ESP32-S3-WROOM-1-N16R8 (16 MB flash, 8 MB octal PSRAM), same as the Sunton | `platformio.ini` |
| Panel | 1024×600 RGB565, ST7262, PCLK 30 MHz, HSYNC 162/152/48, VSYNC 45/13/3 (pulse/back/front), PCLK active low | `src/board/display.cpp` |
| RGB pins | DE 5, PCLK 7, VSYNC 3, HSYNC 46; B3–B7 14 38 18 17 10; G2–G7 39 0 45 48 47 21; R3–R7 1 2 42 41 40 | `src/board/display.cpp` |
| I2C | one bus, SDA GPIO 8 / SCL GPIO 9, 400 kHz: touch, IO expander, light sensor | `src/main.cpp` |
| Touch | GT911 at 0x5D, INT GPIO 4, reset on expander EXIO1 | `src/board/touch_gt911.cpp` |
| IO expander | Waveshare "IO EXTENSION" chip at 0x24: EXIO1 touch reset, EXIO2 backlight enable, EXIO3 LCD reset, EXIO4 SD CS, EXIO5 USB/CAN select, EXIO6 LCD power; register 0x05 is the backlight PWM | `src/board/io_expander.*` |
| Backlight | see below | `src/board/backlight.cpp`, `src/core/backlight_map.h` |
| BOOT button | GPIO 0, which is also the panel's G3 data line | `src/main.cpp` |

### Backlight: adjustable, 8-bit, inverted

The 7B has a real dimmer, not just on/off:

- The LEDs run off an AP3032 boost converter (schematic sheet "Backlight", U3). Its enable is **DISP = IO
  expander EXIO2** (high = on).
- The level is the expander's **PWM output (EXIO_PWM)**, set by writing one byte to **register 0x05** of the
  chip at **0x24**. The PWM is RC-filtered into the converter's feedback pin, so it is analogue dimming: no PWM
  flicker or audible whine at any level.
- **The register is inverted: 0 is brightest, higher is dimmer.** Waveshare's driver caps it at **247** ("to
  prevent the screen from completely turning off", `IO_EXTENSION_Pwm_Output`), so 0–247 is the usable range
  (about 248 levels); their slider demo maps 100 % → 0 and 0 % → 247.

The firmware keeps its own 0–255 duty (0 off, 255 full) and the same light-sensor curve, readable floor (8 %),
dark-room off, panel blanking and wake-on-tap as the 4.3". On the 7B, duty 0 turns EXIO2 off; duty 1–255 maps
linearly onto register 246–0 (`backlight7b::pwm_for_duty`, unit-tested in `test/test_backlight_map`). The 8 %
floor is register ≈ 227. The expander is written only when the duty changes. The HA backlight sensor reports
the same percentage as on the 4.3".

### Light sensor (VEML7700) wiring

The 7B's GPIOs are nearly all taken by the panel, so the sensor joins the board's one I2C bus through the
**I2C header H1** (4-pin PH2.0, 2.0 mm pitch, on the connector row; silkscreen order **3V3, GND, SDA, SCL**):

| Pigtail wire | Sunton (P4) | 7B (H1) |
|---|---|---|
| black | GND | **GND** |
| red | 3.3 V | **3V3** |
| blue | IO17 (SCL) | **SCL** (GPIO 9) |
| yellow | IO18 (SDA) | **SDA** (GPIO 8) |

- The Sunton's P4 plug (likely JST-SH 1.0 mm) will not fit H1: re-terminate the pigtail with a **PH2.0 4-pin**
  plug, and go by the silkscreen order above, not by wire position in the old plug.
- **Addresses:** VEML7700 0x10, IO expander 0x24, GT911 0x5D (0x14 if it ever comes up on its alternate
  address). No clash.
- The bus runs at 400 kHz (the VEML7700 is rated for it). The board already has pull-ups for touch; the
  module's own pull-ups in parallel are fine. A long or noisy lead that misses readings: drop `kSensorI2cHz`
  in `src/main.cpp` to 100 kHz.
- Do not use the "Sensor"/GPIO header J8 (3V3 / GND / GP6): it has one signal pin.

### Power (5 V from the plinth)

Feed the plinth's rear USB-C 5 V to **J9 "POWER"**, a 2-pin PH2.0 header at the end of the connector row,
silkscreened **GND / 5V**. Wire it like the 4.3" plinth's P1 lead: VBUS → J9 5V, GND → J9 GND (about 26 AWG,
PH2.0 2-pin plug).

- J9 is not a separate output: per the schematic it sits directly on the board's 5 V rail, the same net as the
  "USB" Type-C port's VBUS (no diode, no fuse between them), so feeding J9 is electrically the same as plugging
  5 V into that port. The rail feeds the 3.3 V LDO and the backlight boost. Waveshare rates the board at
  5 V / 350 mA.
- Alternative: a USB-C plug into the board's **"USB"** port. Same rail.
- **Do not plug a computer into the "USB" port while J9 is powered** (two supplies on one rail). For logs and
  USB flashing use the **"UART1"** port: its VBUS reaches the rail through a P-MOSFET ideal diode, so it is safe
  alongside J9.
- Leave the PH2.0 battery socket (J3) empty.

### BOOT button

GPIO 0 is also the panel's G3 data line, so the firmware can only read BOOT before it starts the panel. To
erase the settings, press and hold BOOT just after power-on (as on the 4.3"; holding it *during* reset starts
the ROM download mode). On the 7B the screen stays dark while you hold it; after 3 s it lights with "Settings
erased. Restarting...". On the 4.3" nothing changed.

### Memory

1024×600×2 bytes = 1.23 MB per frame. The firmware renders straight into the RGB driver's two framebuffers (LVGL
full-refresh mode), so there are exactly two full frames and no extra draw buffers or cached screen images.

| | 4.3" | 7B |
|---|---|---|
| Framebuffers (PSRAM) | 2 × 0.77 MB = 1.54 MB | 2 × 1.23 MB = 2.46 MB |
| Bounce buffers (internal DMA RAM) | 2 × 6.4 KB | 2 × 20 KB |
| Code and rodata copied to PSRAM (XIP, `ext_ram`) | 3.0 MB | 3.0 MB |
| PSRAM left (8 MB − the above, before Wi-Fi, LVGL objects and fonts) | about 3.7 MB | about 2.8 MB |
| Static internal RAM (`pio run`, RAM line) | 57,876 B (17.7 %) | 58,420 B (17.8 %) |
| Flash (app partition 6.25 MB) | 3.21 MB (49 %) | 3.20 MB (49 %) |

Transient PSRAM users: `/screenshot` copies one frame (1.23 MB on the 7B) while it streams; the colour-wheel
popup holds a 375×375 canvas (275 KB). Fonts are TrueType rasterised on demand with small glyph caches. The 7B
has PSRAM headroom for this; the panel's DMA reads 1.23 MB per refresh from PSRAM, which is the real limit
(see the checklist). The firmware logs the heap after the panel starts (`[mem] display up: ...`) and free PSRAM
every 5 minutes (`[perf]`).

### Notes for the 7B enclosure

From the Waveshare drawing (`hardware/dimensions/ESP32-S3-Touch-LCD-7B-20251025.pdf`, and the STEP model next to
it) and the PCB silkscreen (schematic page 2):

- Glass 192.96 × 110.76 mm; active area 154.88 × 86.72 mm, not centred on the glass (see the drawing).
  Touch + LCD stack 5.0 mm; the board behind it adds about 8.5 mm. Four M3 mounting holes on the back.
- All the PH2.0 headers sit in one row along one edge of the controller PCB: J9 POWER (GND/5V), J7 RS-485, J6
  CAN, J8 GPIO, **H1 I2C** (light sensor), H3 UART2. Power and sensor leads leave from that edge.
- The two USB-C ports ("USB" and "UART1"), the BOOT/RESET buttons and the microSD slot are on the opposite edge.
  Keep "UART1" reachable for USB flashing and logs if you can.
- The ESP32-S3-WROOM-1 module (with its PCB antenna) sits in the corner next to the USB-C ports. Keep metal
  (ballast, screws, inserts) and thick plastic clear of the antenna end, as the wiki asks.

### Check when the board arrives

Flash over USB (`pio run -e nightstand-7b -t upload` on the "UART1" port, then `pio device monitor`). Things
written from documents and not yet seen on hardware:

1. **Boot log:** `[exio] IO expander 0x24 ready`, `[touch] GT911 reset, address 0x5D` and a GT911 resolution of
   1024x600, `[i2c] sensor bus (SDA 8 / SCL 9): 0x10 0x24 0x5D`, `[lux] VEML7700 found`, and the `[mem] display
   up` line (note free PSRAM and internal RAM).
2. **Picture:** colours right (no red/blue swap), nothing shifted or wrapping, no flicker, tearing or drifting
   picture after an hour. If the image drifts or tears under load (PSRAM bandwidth), lower `pclk_hz` in
   `src/board/display.cpp` from 30 MHz to 24 or 21 MHz.
3. **Backlight range:** with `POST /dark` and a lamp on the sensor, check that the 8 % floor (register ≈ 227) is
   dim but readable, full (register 0) is bright, and duty 0 is fully dark. If the panel goes black before the
   floor, lower `kPwmDimmest` in `src/core/backlight_map.h`; if the floor is too bright, raise it (≤ 255).
   Check for audible whine at mid levels (none expected).
4. **Touch:** taps land where touched in all four corners (`GET /touch` lists raw → mapped points), and the
   header dead band still feels right at 1024×600.
5. **Light sensor:** lux readings in the HA sensor track the room; dark-room off and tap-to-wake work as on the
   4.3"; no `[lux] ... not answering` after a day.
6. **Pages at 1024×600:** home clock, Lights, Windows (cover columns), Climate, Bathroom, light popup with the
   colour wheel, notify popup, screensaver, and the voice overlay (reply, timers, alarm, sounds popup).
   `/screenshot` returns a 1024×600 BMP.
7. **Setup screens:** the Wi-Fi portal screen (text and QR code fit) and the "Finish setup" screen.
8. **BOOT wipe:** hold BOOT just after power-on for 3 s: dark screen, then "Settings erased".
9. **Power:** runs from J9 at 5 V off the plinth socket; measure current at full brightness (Waveshare: about
   350 mA) and check the rail under a Wi-Fi burst (no brown-out resets in the log).
10. **OTA:** one OTA of a new `nightstand-7b` build, and the 3-minute rollback check.
