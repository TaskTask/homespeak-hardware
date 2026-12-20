# reSpeaker Flex XVF3800 Linear-4 for the voice plinth: check and test fit

Status: research and a CAD fit study, 2026-12-17; since then the **full plinth** of the
[parts family](parts-family.md). The Flex is ordered (delivery date unknown); no device was touched. CAD is
`enclosure/plinth_flex.py` (board data and sources in `enclosure/respeaker_flex.py`, checks in
`enclosure/tests/test_flex.py` and `test_family.py`, pictures from `enclosure/render_flex.py` and
`render_parts.py`). Print files: `nightstand_plinth_full.stl`, `nightstand_plinth_full_base.stl`,
`nightstand_plinth_full_strip_gasket_tpu.stl` (plus the medium plinth's TPU feet and speaker gasket).
**Not to be printed until the Flex's photo-estimated sizes are measured and the echo bench test passes**
(the list is in [parts-family.md](parts-family.md), "Measure when the Flex arrives").

**Built since the study (phase 2 of the parts family):**
- **Strip mount:** the two printed pins now go only 0.6 into the strip's M3 holes, so the strip slides down the band
  over its own parts; a relief behind its FPC connector lets the connector pass; and two **keeper fingers on the
  base** (6 wide, centred on the strip's M3 holes) press the strip 0.1 into its TPU gasket when the base goes on.
  Tests check the slide-in path, the press and that the fingers clear the body. The fingers are 6 × 2.3 and stand 30 tall on the base:
  springy on purpose, but slender to print (the base is 34 tall with them). Print the base with a brim and check the
  fingers came out straight.
- **Joint:** the base has the two Ø7 access holes on the tongue-screw axes and the slot a 0.6 × 45° lead-in.
- The 7B's foot now runs its whole flat bottom edge, so it fills the full plinth's 116-wide seat cut.

The text below is the study as written.

## Recommendation

**Use the Flex: buy the "Linear-4 with XIAO ESP32S3" version (Seeed SKU 100026178, $60.90).** It fits the voice
plinth if the plinth grows 8 mm wider (116 instead of 108) and 0.8 mm taller (40.0 instead of 39.2). Everything else
stays: the slab, the slot, the speaker (still firing down), the rear USB-C socket, the light sensor, the mute switch,
the base on M3 button heads into 5 mm heat-set inserts.

Why this one:
- **You can get it, and you can't get the Lite with a XIAO.** Seeed lists the Flex. The Pi Hut and OpenELAB (US)
  show it in stock. The Lite with XIAO is sold out at both of those resellers.
- **The XVF3800 is the better chip.** It has 4 mics with beamforming, AEC, noise suppression, AGC, de-reverb, VAD and
  DoA, and it does all of it on the chip. Seeed tuned the Flex's firmware for the same 4 Ω 5 W Seeed speaker the
  plinth uses.
- **It wires up the same way as the round XVF3800 board with a XIAO.** Its I2S and I2C pins are the same, so
  formatBCE's ESPHome components for that board are a working reference.
- **The "with XIAO" version saves soldering.** The XIAO is soldered flat onto pads (there is no socket), and it ships
  with the I2S firmware already on it. The XIAO arriving Dec 21–28 can then go on the ReSpeaker Lite you already have.

What could change this:
- **US stock and delivery are not confirmed** (see Price and stock). Check Seeed's cart before you decide.
- **AEC on an XVF3800 with a XIAO is not proven yet** (see Firmware). This is the same open risk as with the Lite, so
  the first bench test stays an AEC test.
- **If 116 × 93 × 40 is too big,** waiting for the Lite is the only way to keep 108 × 93 × 39.2. Other options are
  listed at the end.

## 1. Price and stock (checked 2026-12-17)

| Where | Flex Linear-4 (no XIAO) | Flex Linear-4 with XIAO | ReSpeaker Lite |
|---|---|---|---|
| Seeed (seeedstudio.com) | $54.90, SKU 100099135 | $60.90, SKU 100026178 | $24.90 USB version (107990273). The kit with XIAO (110061601) page refused us (HTTP 429). |
| OpenELAB (US) | $68.99, shows available | $69.99, shows available | Kit with XIAO: **out of stock** |
| The Pi Hut (UK) | – | £57.00, **in stock** | Lite with XIAO: **sold out** |
| Digi-Key | no listing found (the site blocked us) | – | – |
| Mouser | Mouser hosts the Circular-4 datasheet. No Linear-4 listing confirmed (search timed out). | – | – |
| Amazon US | not checked (search blocked) | – | – |

- Seeed's prices are from its product pages and its datasheets (dated 2026-11-11), and exclude VAT.
- **Not confirmed:**
  - Seeed's stock count. Its pages load stock with JavaScript, so we couldn't read it. A web-search snippet said "in
    warehouse".
  - The delivery date to the US. Seeed ships from China or a US warehouse, and checkout tells you which.
  - OpenELAB's real lead time. Its store reports "available", but an older listing said pre-order, 6–8 weeks.
- A China shipment ordered now likely arrives after the holidays. **Check Seeed's cart for the warehouse and date.**

## 2. Size (from Seeed's STEP and DXF files)

![Front of the Flex plinth](flex/img/flex_outside_front.png)

**Mic strip:**
- **PCB:** 110.0 × 11.0. The DXF says 1.2 thick, the STEP 1.51.
- **Mics:** 4 PDM MEMS, 33.0 apart, 5.5 from each end.
- **Mounting holes:** 2 × Ø3.3 (M3), 62.5 apart.
- **The mics are bottom-port.** The Ø0.6 ports go through the PCB to the side with the Seeed logo, which faces the
  sound. All parts are on the other side, and the tallest is 1.39.
- **FPC connector:** 24-pin, 0.5 mm pitch, flip lock, 15.5 × 4.9 × 2.0. It sits at the middle of one long edge, and
  the cable leaves sideways.

**Core board:**
- **PCB:** 70.5 × 52.2 × 1.51, with 4 × Ø3.3 holes on 62.5 × 44.2. No part is within 4 mm of a hole.
- **Tall parts:**
  - Two 100 µF capacitors, 7.8 above the PCB.
  - The 12 V screw terminal. It isn't in the STEP; from the photos it's about 8.5 tall.
  - The speaker JST, 6.1, with 1.6 of solder tails below.
  - The 3.5 mm jack, 6.0. It overhangs the board's edge by 2.0.
  - The XMOS USB-C. It overhangs by 1.3.
- **The XIAO:** soldered flat on castellated pads, its USB-C about 1.5 past the board's edge.
- **Parts Seeed's STEP leaves out:** the FPC connector, the terminal block and the XIAO. They are modelled from the
  photos, ±1 mm.

**Cable:** a 20 cm 24-pin 0.5 mm FFC, keyed and in the box. The fit uses about 9 cm, so 11 cm folds under the board.
A 10 cm cable would be tidier, but Seeed doesn't say which contact type (same side or opposite) it needs. Use theirs.

## 3. Connecting the XIAO

**Pins (the XIAO version comes with these wired):**

| Signal | XIAO pin (GPIO) | Notes |
|---|---|---|
| I2S BCLK | D9 (GPIO8) | |
| I2S LRCLK | D8 (GPIO7) | |
| I2S data, XVF3800 → XIAO (mics) | D6 (GPIO43) | |
| I2S data, XIAO → XVF3800 (playback) | D7 (GPIO44) | Also the AEC reference |
| I2S MCLK | D10 (GPIO9) | 24.576 MHz from the XVF3800. formatBCE doesn't use it. |
| I2C SDA / SCL | D4 / D5 (GPIO5 / GPIO6) | XVF3800 at 0x2C, AIC3104 codec at 0x18 |
| XVF3800 reset | one XIAO pin (Seeed doesn't say which) | |
| Free | D0, D2, D3 (pads beside the XIAO, with a GND) | The mute switch goes on one of them |

Sources: Seeed's Flex+XIAO examples, the board's pinout photo, the Flex firmware README, and formatBCE's
round-XVF3800 config, which uses the same pins.

**I2S:**
- **The XVF3800 is the I2S master,** so the XIAO is the slave. The 16 kHz images run BCLK at 1.024 MHz and the 48 kHz
  images at 3.072 MHz (64 × LRCLK). Data is 32-bit stereo.
- One Seeed example sets the ESP32 as master. The README and the other examples say slave: go by the README.
- The Seeed shop page says "max 16 kHz", but the Flex repo ships 16 kHz and 48 kHz I2S images.

**Power:**
- **5 V is enough.** It goes in through the USB-C, the PH2.0 4-pin socket (5V, D-, D+, GND) or the 5V_IN pins on
  the 20-pin header.
- 12 V on the screw terminal is only for the full 10 W.
- The amp (TI TPA3139D2) runs from 3.5–14.4 V. At 5 V it gives about 3 W into 4 Ω, as with the Lite.
- **For the plinth:** solder the rear socket's 5 V pair to the 5V_IN and GND header holes (through-hole, documented).
  Feeding it through the XIAO's 5V pad, as the Lite design does, is likely fine. Check with a meter that the pad is
  on the board's 5 V rail first.
- The XVF3800's current draw isn't published. Budget 0.3 A in place of the XU316's 0.2 A, for about 1.95 A in all
  (fine on 5 V / 3 A).

**There is no XIAO socket.** The no-XIAO version (100099135) has bare castellated pads, and the XIAO has to be
hand-soldered flat onto them. That's why the recommendation is the "with XIAO" version.

## 4. Firmware

- **What the XVF3800 does on its own.** Seeed's I2S images do all the processing on the chip: beamforming, AEC,
  noise suppression, AGC, de-reverb, VAD and DoA.
  - The current images are v1.0.4 in `respeaker/reSpeaker_Flex`. For this board use
    `respeaker_flex_i2s_l16k2ch_v1.0.4.bin` or `l48k2ch`. The `l` means the linear array.
  - Never flash a circular (`c`) image on this board.
  - Settings persist across power cycles.
  - The XIAO version ships with the I2S firmware on it.
- **AEC.** The XIAO's I2S playback (D7) goes into the XVF3800. The XVF3800 uses it as the echo reference and passes
  it on to the AIC3104 DAC and the amp.
  - XMOS: the reference must be on the left (0) channel. A bulk-delay setting lines it up with the real speaker path.
  - Seeed's v1.0.0 notes say the acoustic model was tuned on "the Seeed Bazaar 4Ω5W speaker", the speaker the
    plinth uses.
  - This is the same design as the Lite's (XU316): every sound we play goes through the XMOS chip.
- **What our XIAO firmware has to do:**
  - Run I2S as the slave, full duplex, at 16 or 48 kHz, 32-bit stereo.
  - Read the processed channel or channels, and send all playback through I2S.
  - Over I2C at 0x2C: read the firmware version at boot, mute the mics in the DSP, and pick the output route and the
    AGC gain. Optionally, set the AIC3104's output levels (0x18; the v1.0.4 firmware also has `AIC3104_*_LEVEL`
    commands).
  - Firmware updates of the XVF3800 go over I2C from the XIAO (the I2S image supports I2C DFU only). Safe mode, by
    holding BOOT at power-on, takes USB DFU as well.
  - The Flex has no LED ring. The screen shows the state, which the plinth design already does.
- **Examples:**
  - Seeed has Arduino examples for the Flex with a XIAO: I2S full duplex, record and playback, AIC3104 volume, GPIO,
    DoA/VAD, and HTTP, UDP and MQTT streaming.
  - XMOS publishes the XVF3800 user and programming guides (v3.2.1).
  - There is no official ESPHome config for the Flex. formatBCE's `respeaker_xvf3800` and `aic3104` ESPHome
    components (formatBCE/Respeaker-ESPHome-integration; the old repo moved there) drive the same chips on the same
    pins. They are the best reference, but they were written for the round board, with its LED ring and its own
    firmware image.
- **Is AEC proven?** Not on a measured bench. In the Home Assistant thread for formatBCE's integration, pages 6–9
  (Apr–Oct 2026):
  - **The complaints are all about external speakers.** Users found "AEC not working" when they played through a WiiM
    or the 3.5 mm jack. formatBCE: "with external speakers it won't work, as there's no reference signal".
  - **Seeed on speaker placement:** formatBCE passes on that "Seeed devs state that AEC works when speaker is under
    the device, vertical, while device is horizontal". The plinth's down-firing speaker under the board is close to
    that.
  - **Channels:** one user found the wake word "works vastly better" on channel 1 of the 48 kHz image, and channel 1
    has lower gain.
  - **The Flex:** formatBCE calls it "compatible software wise" with the round board. No one reports running a Flex
    with the integration.
  - Nobody reports barge-in (talking over TTS) working or failing, and nobody tunes the bulk delay.
  - So keep the design doc's plan: **the first bench test is an AEC test** with the speaker in the plinth.

**What exists in our code today:**
- No ESP32 code for either ReSpeaker exists yet in homespeak-hardware (then nightstand-screen), nightstand-voice or homespeak. The only use is
  homespeak's laptop client, which opens the ReSpeaker Lite as a USB mic (2 channels, 16 kHz, channel 0).
- The plan for the XIAO voice firmware (`docs/voice-assistant-design.md`) fits the Flex nearly unchanged: `audio_in`
  reads I2S from the XMOS, `audio_out` writes I2S to it, and the XMOS does AEC and drives the amp.
- What changes:
  - The DSP image: Seeed's Flex I2S image instead of the Lite's 48 kHz "micro wake word" image.
  - The I2C commands: the XVF3800's resource and command IDs, not the XU316's.
  - Pins: the I2S and I2C pins are already wired on the Flex, and three XIAO pins are free. The Lite design had to
    take D3 back from a button.

## 5. Test fit

The study keeps the plinth's depth (93) and everything outside the voice parts. Three changes come from the Flex:

1. **Width 116 (was 108).** The strip is 110 long and lies across the front face, so the inside must be 111. The slab
   (150.65) still overhangs both ends.
2. **Height 40.0 (was 39.2).** The core board lies flat over the speaker, parts up, under the top. From the bottom:
   - the speaker's back at 24.6, 0.9 of air to the board's screw heads (2.6 to its PCB);
   - the PCB from 27.2;
   - the tallest part, the terminal block, up to 37.2;
   - 1.2 of air;
   - a 1.6 top.
3. **The inside is laid out again:**
   - **Speaker:** 26.85 to the right.
   - **Mute switch:** to X −8 on the back face. It goes to a free XIAO pin.
   - **Light sensor:** 4 mm further out in its corner and 2.6 mm further back.
   - **Base screws:** moved round the speaker.
   - **Ballast:** none, as before.

![Front face](flex/img/flex_front.png)

1. mic holes, 4 × Ø2.0, 33 apart, at Z 29 (the Lite's were at 20.2), clear of the screen's shadow
2. light-sensor louvres

![Cut-away from behind](flex/img/flex_fit_cut.png)

1. mic strip, logo side against the front wall
2. core board, flat over the speaker, parts up, on 4 bosses from the top
3. XIAO ESP32-S3, its USB-C against the solid left wall (no port)
4. the top's solid underside clamps the speaker's back (as in the Lite design)
5. the board's FPC connector, on its front edge
6. 12 V terminal block (unused; the tallest part)
7. jack and XMOS USB-C, in blind pockets in the back wall
8. mute switch, moved to X −8
9. rear USB-C socket

![X-ray from the front](flex/img/flex_fit_xray.png)

1. mics (the strip's port side faces the bed)
2. FPC, down from the strip's connector
3. FPC channel under the slot, between the tongue screws
4. core board
5. speaker, firing down
6. light sensor

![Section through the FPC route](flex/img/flex_section_fpc.png)

1. mic strip and its TPU gasket on the front wall
2. FPC down the strip's band
3. channel under the slot (14 wide, 3.5 tall)
4. riser in front of the board
5. core board
6. tongue in its slot
7. jack in its back-wall pocket

![Section through the board and speaker](flex/img/flex_section_stack.png)

1. core board
2. speaker, cone down
3. boss with an M3 heat-set insert (5 OD × 6), M3 button head up through the board
4. grille in the base
5. 2.6 from the speaker's back to the PCB (0.9 to the screw heads)
6. ceiling, 1.2 over the terminal block, 1.6 top

![Plan](flex/img/flex_plan.png)

1. mic strip, 110 long, across the front
2. core board, left
3. XIAO and its port
4. FPC
5. speaker, right
6. mute switch
7. outline of the Lite plinth (108): the strip doesn't fit inside it

**Checks** (`tests/test_flex.py`, all pass):
- No part touches the body, the base or the slab. The only contacts are the pins in the strip's holes, the bosses on
  the board and the speaker's clamp.
- The 4 mic holes are open.
- The PCB is 2.6 over the speaker, and the parts are 1.2 under the ceiling.
- The FPC route is about 9 cm.
- `plinth.py` is back to the plain plinth afterwards.

The plain and Lite plinth tests still pass.

**To build it, the plinth needs these changes** (beyond the study):
1. Width 116 and height 40.0, as above. The slot, the tongue screws and the slab all ride up with the height, as
   `set_height` already does.
2. **The strip's mount.** In the study the strip is held by two printed pins through its M3 holes, with a 0.6 TPU
   gasket (4 holes) against the front wall. A build needs something behind it as well: two snap hooks, or a printed
   clamp bar on two M3 button heads into 5 mm inserts.
3. **Assembly order.** The strip goes in from below (body upside down) along a band open to the rebate, before the
   light sensor. That band crosses the sensor's corner, which is why the sensor sits 2.6 further back.
4. **The FPC route.** A 14 × 3.5 channel runs under the slot. The cable rises in front of the board, and the spare
   cable folds beside the speaker.
5. **The board's mount.** Four Ø7 bosses hang from the top, each with an M3 heat-set insert (5 mm), and M3 × 8 button
   heads go up through the board. Fit the board before the speaker: the right-hand screws sit over it.
6. **The back wall and the left wall.**
   - Blind pockets for the jack and the XMOS USB-C, not through the wall. The board tips in back edge first.
   - No port for the XIAO's USB-C, and the XMOS USB-C pocket isn't opened through the wall either (Ryan,
     2026-12-20, [parts-family.md](parts-family.md#enclosure-design-rules)): the left and back walls stay solid. USB
     flashing or DFU recovery is done with the base off and the board out.
7. **The speaker's lead.** Use the speaker solder pads Seeed leaves on the board, not the top-entry JST. A JST plug
   and its wires would stand about 9.5 above the PCB, into the top.
8. Speaker 26.85 to the right, mute switch at X −8, base screws moved.
9. **Not modelled:** the XIAO's antenna lead, and the 5 V and mute wiring runs.

## Other options (if the bigger plinth is a problem)

- **Wait for the Lite with XIAO.** This keeps today's design (108 × 93 × 39.2, CAD done). No restock date was found.
  You have one USB Lite already, and with your incoming XIAO it builds one plinth now.
- **reSpeaker Flex Circular-4.** Same core board, with the mics on a ring. It fits only lying flat under the top,
  where the screen leans over it and shadows the mics, the problem the v2 design moved away from.
- **Two I2S MEMS mics (e.g. INMP441) on the XIAO, with Espressif's AFE (ESP-SR) doing AEC and noise suppression on
  the ESP32-S3.** Tiny and cheap, and fits anywhere. But it needs a separate I2S amp, and the S3 then runs AEC as
  well as the wake word. Weaker than an XMOS chip.
- **Round reSpeaker XVF3800 (4-mic, with XIAO).** Already ruled out: it doesn't fit the plinth.

## Sources

- Seeed Flex wiki: https://wiki.seeedstudio.com/respeaker_flex_introduction/ ,
  https://wiki.seeedstudio.com/respeaker_flex_xiao_introduction/ , https://wiki.seeedstudio.com/respeaker_flex_faq/
- Seeed Flex+XIAO examples: https://wiki.seeedstudio.com/respeaker_flex_xiao_i2s/ ,
  https://wiki.seeedstudio.com/respeaker_flex_xiao_record_playback/ ,
  https://wiki.seeedstudio.com/respeaker_flex_xiao_volume_control/ ,
  https://wiki.seeedstudio.com/respeaker_flex_xiao_gpio_control/
- CAD: https://files.seeedstudio.com/wiki/reSpeaker_flex/reSpeaker_xvf3800_flex_linear.step , `..._linear_2d.dxf`,
  `..._Separate.step`, `..._Separate_2d.dxf`. Photos: `header_pinout.jpg`, `main.jpg`, `array_mic_inlet.jpg`.
- Datasheets with prices: https://files.seeedstudio.com/Bazaar/product_pdf/100099135.pdf ,
  https://files.seeedstudio.com/Bazaar/product_pdf/100026178.pdf
- Shop pages: https://www.seeedstudio.com/reSpeaker-Flex-XVF3800-Linear-4-p-6738.html ,
  https://www.seeedstudio.com/reSpeaker-Flex-XVF3800-Linear-4-with-XIAO-ESP32S3-p-6736.html ,
  https://www.seeedstudio.com/ReSpeaker-Lite-p-5928.html ,
  https://openelab.com/products/seeed-studio-respeaker-flex-xvf3800-linear-4-with-xiao-esp32s3 ,
  https://thepihut.com/products/respeaker-flex-xvf3800-linear-with-xiao-esp32s3 ,
  https://thepihut.com/products/respeaker-lite-with-xiao-esp32s3 ,
  https://openelab.com/products/seeed-studio-respeaker-lite-2
- Firmware: https://github.com/respeaker/reSpeaker_Flex (xmos_firmwares/README.md, v1.0.4, 2026-12-14)
- ESPHome reference: https://github.com/formatBCE/Respeaker-ESPHome-integration (packages and components for the
  round XVF3800)
- XMOS: https://www.xmos.com/documentation/XM-014888-PC/pdf/xvf3800_user_guide_v3.2.1.pdf ,
  https://xmos.com/documentation/XM-014888-PC/pdf/xvf3800_programming_guide_v3.2.1.pdf ,
  https://xmos.com/documentation/XM-014888-PC/html/modules/fwk_xvf/doc/datasheet/03_audio_pipeline.html
- Amp: https://www.ti.com/product/TPA3139D2
- Forum: https://community.home-assistant.io/t/respeaker-xmos-xvf3800-esphome-integration/927241
