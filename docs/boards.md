# Supported boards

One code base, one PlatformIO environment per board. Everything except the board code (`src/board/`
display, touch, backlight, I2C pins) is shared, and the UI scales to each panel (`src/core/screen.h`).
The home, grid and entities pages scale from the panel's pixel density instead (`list_scale` in `src/core/screen.h`):
at the default density, comfortable, a tile is the same physical size as on the 4.3" (the 4.3" and the CrowPanel draw
exactly as before), and the bigger canvas holds more: a grid reflows to as many columns as fit (5 by 3 on the 7B) and a
long entities list goes to two columns. Compact (Homespeak's per-screen density setting) fits more again. The split
home (Homespeak's home layout setting, off by default) puts the clock and sensor chips left and the page buttons right.

| Board | Panel | Environment | Firmware image |
|---|---|---|---|
| Sunton ESP32-8048S043C (the bedroom units) | 4.3", 800×480 | `nightstand` | `.pio/build/nightstand/firmware.bin` |
| Waveshare ESP32-S3-Touch-LCD-7B, Touch version | 7", 1024×600 | `nightstand-7b` | `.pio/build/nightstand-7b/firmware.bin` |
| Elecrow CrowPanel 7.0 (basic, 4 MB flash; the lab wall screen) | 7", 800×480 | `crowpanel-7` | `.pio/build/crowpanel-7/firmware.bin` |

```sh
pio test -e native-tests -e native-tests-7b   # unit tests with each panel's geometry
pio run -e nightstand                         # 4.3" firmware
pio run -e nightstand-7b                      # 7" firmware
pio run -e nightstand-7b -t upload            # first flash over USB (7B: the "UART1" Type-C port, switch on UART1)
pio run -e crowpanel-7                        # CrowPanel 7.0 firmware (4 MB flash)
```

After the first flash every board updates over Wi-Fi with `scripts/ota_upload.py` (see the README). Each image
carries its board's marker (`NSBOARD=sunton-4.3;`, `waveshare-7b`, `crowpanel-7`; `NS_BOARD_ID` in
`src/core/screen.h`), and both the script and `/update` refuse an image for another board. That matters because a
4.3" image on the 7B (or the reverse) boots with the wrong panel pins and a dark screen but still reaches Wi-Fi and
MQTT, so rollback ([ota-rollback.md](ota-rollback.md)) would keep it. Firmware from before the marker accepts any
image, so check the first update to it by hand. The boot log names the board
(`[boot] nightstand-screen <version> (waveshare-7b) ...`).

## The SD card slot (Sunton 4.3" and Waveshare 7B)

The 4.3" has a microSD slot wired for SPI: **CS GPIO 10, MOSI 11, SCK 12, MISO 13**, free of the panel, touch,
light sensor and backlight. 10, 11 and 13 carry the slot's pull-ups; 12 floats. The protocol 2 firmware uses it for
the photo cache (`src/board/sd_card.*`, `core/card_cache.*`, [plan](plans/2026-12-18-sd-cache.md)): a FAT card
(FAT32; exFAT is not built into this framework's FatFs) mounted in its own task at 20 MHz, retried after 30 s,
2 min, 10 min and then every 10 min, never formatted on its own. The settings page shows the card's state, its FAT
volume and free space, and the card's own size and partition table (also logged after each mount: `[card] card N MB;
partitions: ...`). Its **Erase and format the SD card** button (admin, `POST /card-format` with `confirm=ERASE`)
makes the whole card one FAT32 partition with 32 KB clusters, whatever it held, and mounts it again: the 7B's card
came with an old Linux install whose 16 MB boot partition was all the firmware could mount (2026-12-20). Photos live under `/nscache/photos/`, sealed, named by id.
A card that stops answering may need the board unplugged: an EN reset (USB flashing) does not cut the card's power.
`tools/sd_probe` (read-only) and `tools/sd_format` (one-off FAT32, only a card that does not mount) are the bench
tools; flash either to app0 over USB and flash the firmware back (both are 4.3"-only: SPI with CS on GPIO 10).

The **7B** uses its slot for the same cache, through **1-bit SDMMC: CLK GPIO 12, CMD 11, D0 13**, with the card's
DAT3/CS pin on the IO expander's **EXIO4, held high** from boot (as Waveshare's own `07_SD` demo does it). A card that
sees DAT3 high at its first command answers in SD mode, so no chip select is driven per transaction and the SD
task never touches the I2C bus or the expander bits beside it (backlight, LCD reset, touch reset, USB select, LCD
power). SPI was not an option: GPIO 10 is the panel's B7 line on this board. Same FAT32 rule, mount task, retries,
folder and 20 MHz clock (`SDMMC_HOST_DEFAULT`, internal pull-ups on CMD and D0); the task's stack is 6 KB here. It
mounts only once the expander has answered at boot. The 256 KB read buffer comes from PSRAM on the first photo
from the card: on 2026-12-20 the 7B (p2only, f645c18) had 2.61 MB of PSRAM free, about 2.35 MB with it.
The CrowPanel 7.0 has no slot.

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
| IO expander | Waveshare "IO EXTENSION" chip at 0x24: EXIO1 touch reset, EXIO2 backlight enable, EXIO3 LCD reset, EXIO4 SD DAT3/CS (kept high: SD mode), EXIO5 USB/CAN select (kept low: USB), EXIO6 LCD power; register 0x05 is the backlight PWM | `src/board/io_expander.*` |
| Backlight | see below | `src/board/backlight.cpp`, `src/core/backlight_map.h` |
| BOOT button | GPIO 0, which is also the panel's G3 data line | `src/main.cpp` |
| microSD | 1-bit SDMMC, CLK 12 / CMD 11 / D0 13, DAT3 on EXIO4 (see [the SD card slot](#the-sd-card-slot-sunton-43-and-waveshare-7b)) | `src/board/sd_card.*` |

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
  alongside J9. Its bridge reaches the ESP32 only with the board's UART selection switch on UART1
  ([USB ports](#usb-ports-flashing-and-logs)).
- Leave the PH2.0 battery socket (J3) empty.

### USB ports: flashing and logs

The board has two USB-C ports: **"UART1"**, a CH343 USB-serial bridge to UART0 (the firmware's log, auto-reset
for esptool), and **"USB"**, the ESP32-S3's own USB (GPIO 19/20, through the USB/CAN switch that EXIO5 sets).
Waveshare's wiki says UART1 shares its UART with the UART2 header (H3), chosen by a small **UART selection switch**
on the board.

- **Set the UART selection switch to UART1.** On the first 7B (`nightstand-a884fc`, 2026-12-18) it came on the
  other setting: the CH343 enumerated on the Mac (1a86, "USB Single Serial") but the ESP32 never answered and sent
  no boot output. With the switch on UART1, esptool's auto-reset and 460800 baud work, and the log is there.
- **The "USB" port also flashes:** in download mode (hold BOOT, press and release RESET, release BOOT) it shows up
  as Espressif 303a:1001 (USB-Serial/JTAG). One 16 MB read through it stopped twice at about 10 % ("No more data
  to read"); UART1 in 1 MB pieces was reliable. The firmware's own log is on UART1 only (panics and IDF logs go to
  both).
- **EXIO5 stays low (USB):** Waveshare's demos drive every expander pin high, which puts GPIO 19/20 on the CAN
  transceiver and drops the "USB" port's link the moment the firmware starts. CAN is unused, so the firmware keeps
  EXIO5 on USB.
- The factory image of the first board is backed up (16 MB, sha256 `fde3f47d1a3b185bb5996ce4562fd3f90a92ff4fe35bbcd3eab025890351174b`) on the Mac mini:
  `~/Library/Caches/macmini-7b/backups/waveshare-7b-factory-a884fc.bin`.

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

The photo screensaver keeps full-panel RGB565 buffers while its page is up (`core/screen.h` `kPhotoBuffers`): two on
the 800x480 boards, **one on the 7B** (1.23 MB), where two never fitted beside everything else and no photo was drawn
until 191d3af (2026-12-20). With one, a cross-fade dips instead. On the 7B with the photo page up and the card's 256 KB
read buffer taken, about 0.9 MB of PSRAM stays free (internal heap about 94 KB).

Wi-Fi's info and warning log lines are off (`esp_log_level_set("wifi", ESP_LOG_ERROR)` in `setup()`): the framework's
prebuilt linker script leaves their format strings out of the image, and with rodata in PSRAM they printed the
framebuffer, which hung the 7B's boot with some code layouts (9cb8801).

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
  The enclosure has no opening for them ([parts-family.md](parts-family.md#enclosure-design-rules)): USB flashing
  and logs on "UART1" are done with the back cover off, with the UART selection switch on UART1
  ([USB ports](#usb-ports-flashing-and-logs)).
- The ESP32-S3-WROOM-1 module (with its PCB antenna) sits in the corner next to the USB-C ports. Keep metal
  (ballast, screws, inserts) and thick plastic clear of the antenna end, as the wiki asks.

### Check when the board arrives

Flash over USB (`pio run -e nightstand-7b -t upload` on the "UART1" port with the UART selection switch on
UART1, then `pio device monitor`; see [USB ports](#usb-ports-flashing-and-logs)). Things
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
   header dead band still feels right at 1024×600. `POST /touch-test?s=600` (admin) puts the touch test on the
   screen for 10 minutes: a grey ring in each corner turns green when tapped, and every tap leaves a red dot with
   its x,y (taps do nothing else meanwhile; `s=0` ends it).
5. **Light sensor:** lux readings in the HA sensor track the room; dark-room off and tap-to-wake work as on the
   4.3"; no `[lux] ... not answering` after a day.
6. **Pages at 1024×600:** home clock, Lights, Windows (cover columns), Climate, Bathroom, light popup with the
   colour wheel, notify popup, screensaver, and the voice overlay (reply, timers, alarm, sounds popup).
   `/screenshot` returns a 1024×600 BMP.
7. **Setup screens:** the Wi-Fi portal screen (text and QR code fit) and the "Finish setup" screen.
8. **BOOT wipe:** hold BOOT just after power-on for 3 s: dark screen, then "Settings erased".
9. **Power:** runs from J9 at 5 V off the plinth socket; measure current at full brightness (Waveshare: about
   350 mA) and check the rail under a Wi-Fi burst (no brown-out resets in the log).
10. **OTA:** one OTA of a new `nightstand-7b` build, and the rollback check ([ota-rollback.md](ota-rollback.md)).

### First board: `nightstand-a884fc` (2026-12-18/19)

Bring-up of the first 7B, on Homespeak protocol 2 (`nightstand-7b-p2only`). What was seen against the checklist
above:

| | Result |
|---|---|
| Module | ESP32-S3 (QFN56) rev v0.2, embedded PSRAM 8 MB, 40 MHz crystal, flash 0x46/0x4018 16 MB; MAC 28:84:85:a8:84:fc |
| Factory image | backed up before the first flash (see [USB ports](#usb-ports-flashing-and-logs)) |
| First flash | 1cda129 over UART1: erase, then bootloader + partitions + app; boots `ota:"valid"`, `app_rollback:true`, bootloader v5.5.2 (real rollback for later OTAs) |
| Boot log (1) | `[exio] IO expander 0x24 ready`; GT911 at 0x5D, resolution 1024x600; I2C bus 0x24 0x5D; no VEML7700 fitted, so the backlight follows Homespeak's brightness settings; `[mem] display up: psram free 2772760 of 5242880, internal free 210028` |
| Picture (2), pages (6) | home clock, Lights, Window (shade buttons), Climate and the front-door doorbell camera all drawn from Homespeak; `/screenshot` returns 1024x600 BMPs; colours right. The layout is the 800x480 one scaled up, so everything is large (layout options for Ryan, item 137). Not yet watched for an hour for drift/tearing |
| Touch (4) | GT911 answers with the panel's 1024x600 resolution; corner taps still to check in person (`GET /touch`) |
| Backlight (3) | not yet checked by eye; with no light sensor, Homespeak's screen and sleep brightness set the level |
| Wi-Fi | IoTDevices, 192.168.42.79, RSSI -40 dBm at the desk |
| Setup screens (7) | the setup portal screen came up with its network name, passphrase and QR code; Ryan joined it from a phone |
| Pairing | the screen paired, but Homespeak refused the link with 404 "unknown screen" until it had a device record ("Office 7-inch screen", display only): approval onto a screen-only row made no device. The firmware logged nothing while refused; it now logs the reason (b426e7f) |
| Not done | BOOT wipe (8), J9 power and current (9), OTA and rollback check (10) |

## Elecrow CrowPanel 7.0 (basic)

The lab wall screen: the basic CrowPanel 7.0 (DIS08070H, ESP32-S3-WROOM-1-**N4R8**: 4 MB flash, 8 MB octal PSRAM;
7" 800×480 RGB panel, GT911 touch), not the CrowPanel *Advance* 7.0. Build env `crowpanel-7` (`-DNS_BOARD_CROWPANEL_7`).
Its data pages are described in [lab-wall-screen.md](lab-wall-screen.md).

Sources: the `crowpanel-7` build of rgregg/marina-board-screen (`firmware/src/main.cpp`, runs on this board, tested
on a v3.0), Elecrow's wiki page for the 7.0" HMI display, and Elecrow's forum.

| Function | CrowPanel 7.0 | Code |
|---|---|---|
| Panel | 800×480 RGB565, PCLK 15 MHz, HSYNC 40/48/40, VSYNC 1/31/13 (front/pulse/back), PCLK active low; about 30 Hz | `src/board/display.cpp` |
| RGB pins | DE 41, **PCLK 0**, VSYNC 40, HSYNC 39; B0–B4 15 7 6 5 4; G0–G5 9 46 3 8 16 1; R0–R4 14 21 47 48 45 (the Sunton 7" data pins) | `src/board/display.cpp` |
| I2C | the I2C header bus, SDA 19 / SCL 20, 400 kHz, as `Wire`: touch, the v3.0 PCA9557 (0x18), optional light sensor | `src/main.cpp` |
| Touch | GT911, reset through the PCA9557 (IO0 reset, IO1 INT; v3.0) or GPIO 38 (older boards, as marina does); address probed, 0x5D then 0x14 | `src/board/touch_gt911.cpp` |
| Backlight | GPIO 2, **on/off** (below) | `src/board/backlight.cpp` |
| BOOT button | GPIO 0, which is also the panel's pixel clock: read before the panel starts, as on the 7B | `src/main.cpp` |
| Not used | speaker amp (I2S: GPIO 17 DIN, 18 LRCLK, 42 BCLK), microSD (10–13), GPIO 38 header | |

### Backlight: on/off only (to confirm on the bench)

Elecrow's answer on its forum ("DIS08070H: CrowPanel 7.0" HMI ESP32 Display - How to change screen brightness?",
2024) is that GPIO 2 turns the backlight on or off and "the brightness can not be adjusted"; asked again about
PWM, "No, the GPIO2 can't generate PWM signal". marina-board-screen only drives it HIGH. Some ESPHome configs put an
LEDC output on GPIO 2, but nobody reports it actually dimming on this board. So the firmware treats it as a
switch: duty 0 is off, any other duty is full brightness, and `backlight_duty()` reports 255 or 0 (so the tap
gate and the HA backlight sensor see what the panel shows). Dark-room off, the black blank layer and tap to wake
work as on the other boards; there is no dim level in between.

To test PWM anyway, build with `-DNS_CROWPANEL_BL_PWM` added to the env's `build_flags`: the board then uses the
Sunton's 250 Hz LEDC code. If that dims smoothly without flicker or whine, it can become the default. If it does
not, real dimming needs a hardware change (a PWM-capable path into the backlight driver's enable or feedback).

### Flash: 4 MB, two OTA slots

`partitions_4MB.csv`: NVS 20 KB, otadata 8 KB, **two 1.94 MB app slots** (0x1F0000 each), 64 KB coredump, no
filesystem. The 16 MB boards' image (3.1 MB) does not fit a slot, almost all of it the 1.3 MB Material Design
Icons font. The CrowPanel build embeds `assets/mdi_subset.ttf` instead: 451 icons, 62 KB, chosen in
`assets/mdi_subset.txt` (the add-on's default icons, every icon the firmware draws itself, and home-lab /
network / storage / camera / alert icons). An icon the add-on sends that is not in the subset draws as nothing:
add its name to the list and run `python tools/subset_mdi.py`. The setup screens use the Roboto TTF already
embedded for the UI (they used LVGL's built-in Montserrat 28 and 36), which saves about 90 KB on every board.

| | `crowpanel-7` |
|---|---|
| App image | 1,859,658 B |
| App slot | 2,031,616 B (91.5 % used, **172 KB free**) |
| Static internal RAM | 57,732 B (17.6 %) |
| PSRAM | 2 × 0.77 MB framebuffers, as on the 4.3" |

If the data pages outgrow the 172 KB: drop the coredump partition (+32 KB per slot), or leave the voice link out
of this build (WebSockets client and the voice overlay; the wall screen has no microphone).

### Check when the board is flashed

1. Boot log: `[boot] nightstand-screen <version> (crowpanel-7)`, the I2C scan on SDA 19 / SCL 20 (0x5D or 0x14,
   and 0x18 on a v3.0), `[touch] GT911 address ...` and a GT911 resolution of 800x480, and `[mem] display up`.
2. Picture: colours right (no red/blue swap), not shifted, no flicker or drift after an hour (the timings are
   marina's, proven on this board).
3. Touch: taps land where touched in all four corners (`POST /touch-test`, then `GET /touch`).
4. Backlight: on at boot; `POST /dark?s=30` turns it off and a tap wakes it.
5. Setup: the Wi-Fi portal screen (QR code fits), then the "Finish setup" page; BOOT held just after power-on
   erases the settings (the screen stays dark while it is held, as on the 7B).
6. One OTA of a new `crowpanel-7` build and the rollback check ([ota-rollback.md](ota-rollback.md)).
