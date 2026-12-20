# Voice plinth (the medium plinth)

Status: second design (2026-12-10), with the mics on the front face, a mute switch on the back and the soft parts
printed in TPU. Not yet printed. Since 2026-12-17 it is the **medium plinth** of the
[parts family](parts-family.md): its print files are `nightstand_plinth_medium.stl` and
`nightstand_plinth_medium_base.stl` (they were `nightstand_voice_plinth*.stl`), the base has the joint's two Ø7
access holes so the tongue screws are driven from below with the base on, and the slot mouth has a 0.6 × 45° lead-in.
Its parts diagram is [parts-family/img/parts_medium.png](parts-family/img/parts_medium.png). CAD is in
`enclosure/plinth_voice.py`, and the board and speaker data with their sources is in `enclosure/respeaker.py`. The
checks are in `enclosure/tests/test_voice.py` and run with `python enclosure.py --check`. Build the STLs with
`python enclosure.py --voice` (writes to `out/voice/`). Build the pictures on this page with
`python render_voice.py`.

This variant of the [two-piece plinth](plinth-two-piece.md) holds a Seeed ReSpeaker Lite (XIAO ESP32-S3
pre-soldered) and a Seeed enclosed speaker, so the screen can be a Home Assistant voice satellite. The slab (bezel
and back cover) does not change. The plain plinth still builds and checks exactly as before: its STLs are
byte-identical.

**What changed from the first design (5f2a1b5).** The first design had the mics in the top, just behind the slab.
The screen leans back over that spot, so it shadowed speech from the bed. Now the ReSpeaker stands upright just
behind the front face, with its mics facing the bed through two holes below the screen. Print both parts again: the
first design's STLs don't fit this layout.

**Added since (same day):** a mute toggle on the back face, wired to the XIAO so the ESP32 owns mute (the front mute
hole is closed), and TPU 95A parts (feet, mic and LED seal rings, speaker gasket) in place of foam and stick-on
feet. The height is still 39.2.

Kept from the plain plinth:
- the tongue slot;
- the VEML7700 pocket behind the louvred front slots (moved to the front-left corner);
- the rear panel-mount USB-C socket, with its tunnel, slack bay and cable passage;
- the body + base split on M3 button heads into 5 mm heat-set inserts;
- PETG, and the same print orientation.

There is no ballast. The plain plinth stands fine without it, and the voice one is steadier (see Checks).

![Outside, front](voice/img/voice_outside_front.png)

![Front face](voice/img/voice_front.png)

1. mic holes (Ø2, 71 apart)
2. light-sensor louvres

The right wall is solid: no port for the XIAO's USB-C (Ryan, 2026-12-20; see "Flashing").

The front has no mute hole any more: mute is the switch on the back.

![Outside, back](voice/img/voice_outside_back.png)

![Back face](voice/img/voice_back.png)

1. mute switch (MTS-102 toggle): lever **down = muted**, up = listening
2. "MUTE" engraved under it
3. rear USB-C power socket
4. TPU feet (5 mm: the speaker fires into this gap)

## Size: 108 × 93 × 39.2 mm (9.2 mm taller than the plain plinth)

The width and depth are unchanged. The height is set by the board standing on edge: the ReSpeaker's PCB is 34.0 mm
tall that way. Lying flat, as in the first design, its mics can only face up.

| Layer | mm |
|---|---|
| base under the board (the floor of its groove) | 3.2 |
| PCB, standing on its long edge | 34.0 |
| clearance over the PCB's top edge, in the top groove | 0.4 |
| top over the groove | 1.6 |
| **total** | **39.2** |

The task allowed about 40 mm. 39.2 is the least that holds the board in a groove at top and bottom and leaves a
1.6 mm top. The speaker still lies flat, cone down (2.6 under it plus 22 deep reaches 24.6), so it no longer sets the
height.

## Where everything sits

Positions are seen from the front: X to the right of centre, Y back from the slab's front face (the front face is at
Y −35, the back at +58), Z up from the desk.

| Part | Where | Notes |
|---|---|---|
| ReSpeaker Lite | Upright, long axis across, mic side forward. Centre X 9.5, Z 20.2; mic face at Y −30.8 | XIAO end on the right, XMOS end (USB-C, jack, speaker connector) on the left |
| Front wall | 2.0 thick (Y −35 to −33) | The mics sit 2.2 behind it |
| Mic holes (2 × Ø2) | X 45.0 and −26.0, Z 20.2, in the front face; 71 apart | A printed collar (9.5 OD × 6 ID × 0.6, face chamfered 0.4) and a TPU seal ring on the PCB seal each mic to its own hole |
| RGB + red LED | Behind the front wall at X 9.5, Z 19.0, **no window** | A collar and black TPU seal ring round both LEDs keep their light out of the board room and away from the sensor |
| Mute and Usr buttons | X 47.0, Z 8.9 and X 39.3, Z 9.0 | Covered: recesses in the wall's inside only. Both still work with the plinth open. |
| Mute switch | Back face, X 37.0 (right of centre seen from the front, so left seen from behind), Z 14.3 | MTS-102 toggle through a Ø6.4 hole, nut outside, ribs inside stop it turning. 74 mm from the rear USB-C socket. |
| Mute pads | XIAO_D3 at X 42.2, Z 5.0 and GND at X 36.0, Z 5.0, on the board's bottom-edge breakout row | Through-hole: solder from the board's back (XMOS side) |
| XIAO USB-C | Against the solid right wall, its mouth (0.16 past the wall's inside face) in a blind 0.6 relief, centre Y −23.9, Z 20.2 | Not reachable from outside: flash over Wi-Fi (ESPHome OTA), or with the base off and the board out |
| Light sensor | Front-left corner. Window X −41.4, Z 12.3; louvres X −44.2 to −38.7, Z 9.8 to 14.8 | 11.7 mm from the left mic hole. Same pocket, guides and lead path as the plain plinth, moved 42.9 left |
| Speaker | X −19.2 to 25.5, Y −2.8 to 46.8, cone face 2.6 up | Cone down in a recess in the base, firing at the desk through a Ø34 grille. The body's underside clamps its back. |
| Board mount | Grooves at top (0.6 deep) and bottom (0.8 deep), end blocks at each end | No screws in the board |
| 5 V wires | From the XIAO's 5V/GND pads, through a channel at X 31.5 to 39.5, Z 7 to 11, to the rear socket | The left of the channel |
| Mute wires | From the D3 and GND pads, along the right of the same channel, then straight back to the switch | About 95 mm |
| Speaker lead | Through a channel at X −22.5 to −16.5, Z 12 to 20, to the board's speaker connector | |
| Rear USB-C socket | 37 left of centre in the back face, as before | One socket powers both boards |

![Fit check, cut away](voice/img/voice_fit_cut.png)

1. ReSpeaker Lite, upright behind the front face
2. XIAO ESP32-S3
3. speaker, cone down
4. 5 V / GND wires from the XIAO to the rear socket
5. light sensor in the front-left corner
6. rear USB-C socket
7. mute switch on the back wall, between its ribs
8. mute pair from the D3 / GND pads to the switch

![Fit check, x-ray from the front](voice/img/voice_fit_xray.png)

1. mics, each behind its hole with a TPU seal ring
2. LED, sealed by a collar and TPU seal ring (no window)
3. light sensor
4. speaker
5. mute switch

![Section at the LED](voice/img/voice_fit_section.png)

1. LED collar and TPU seal ring
2. top and bottom grooves holding the PCB
3. speaker
4. grille in the base, with the TPU gasket on it
5. tongue in its slot

![Section at the right mic](voice/img/voice_fit_section_mic.png)

1. mic hole in the front face
2. TPU seal ring between the PCB and the printed collar
3. PCB
4. XIAO ESP32-S3
5. Usr button recess

## Parts

| Part | Size (mm) | Source |
|---|---|---|
| Seeed ReSpeaker Lite with XIAO ESP32-S3 pre-soldered | PCB 82.0 × 34.0 × 1.5 | Seeed's KiCad STEP (ReSpeakerLitev1.1) and pinout |
| Seeed Mono Enclosed Speaker 4R 5W (SKU 114993346) | 44.6 × 49.6 × 22 ±0.5; ears 65.5 tip to tip, 3.8 thick; 150 mm lead with a 2.0 mm JST PH plug | Seeed datasheet drawing (114993346.pdf) |
| Mute switch: MTS-102 mini toggle (SPDT on-on, used as SPST), with its M6 nut and lock washer | Body about 7.8 × 12.8 × 9.6 deep; lugs 4.5 more on 4.7 pitch; M6 × 0.75 bushing about 6 long; lever about 10. Panel hole 6.4. | Typical MTS-102 datasheet (many makers): measure yours |
| VEML7700, rear USB-C socket, inserts, screws | as the plain plinth | [plinth-two-piece.md](plinth-two-piece.md) |

![TPU parts, as printed](voice/img/voice_tpu_parts.png)

1. feet (4): Ø11.5 × 5 puck with a Ø10.2 × 0.9 peg that presses into the base's foot recess
2. mic and LED seal rings (3): a 0.6 flat ring (6 ID, 9 OD) with a 0.6-wall conical lip, 2.0 tall free
3. speaker gasket: 44.6 × 49.6 × 0.6 plate with a Ø37 hole
4. its lip round the grille (0.7 wall, 0.8 tall free)

**The soft parts are TPU 95A, black.** Solid TPU hardly squeezes, so the parts that seal get a thin lip that bends:
- *Seal rings:* glued flat on the PCB round each mic and round the LED pair, so they travel with the board as it drops
  in (a ring on the collar would have to let the 1.28 mm mic pass through it). The lip tip passes 0.2 clear of the
  front wall, rides up the collar's 0.4 chamfer at the end, and is squeezed 0.4 against the collar's face. Black, so
  the LED ring stays light-tight.
- *Speaker gasket:* goes lip down on the grille floor, the speaker's face on the flat side. The body's clamp squeezes
  the lip 0.4, which also takes up some of the speaker's ±0.5 height tolerance.
- *Feet:* pressed in (0.2 interference) or glued. They keep the 5 mm gap the down-firing speaker needs.

**Printing TPU:** files `voice_tpu_feet.stl`, `voice_tpu_seal_rings.stl`, `voice_tpu_speaker_gasket.stl`. Print
each flat as laid out, no supports. 20–25 mm/s, retraction off (or 0.5 mm at most on a direct drive), 0.2 mm layers,
100 % infill for the rings and the gasket, nozzle about 225 °C, bed 50 °C, dry filament. The heat-set inserts stay
brass: TPU can't hold a thread.

## Wiring and power

```
rear USB-C socket ── VBUS ──┬── P1 5V (screen board, as before)
   (5 V / 3 A supply)       └── red wire ── XIAO 5V pad ── ReSpeaker 5 V rail (through the header)
                     ── GND ──┬── P1 GND
                              └── black wire ── XIAO GND pad
speaker lead (JST PH 2-pin) ── ReSpeaker speaker connector
mute switch: common lug ── XIAO_D3 pad (GPIO4, internal pull-up)
             end lug    ── GND pad   (the end lug that is CLOSED with the lever UP)
```

- **Power wires:** 24–26 AWG silicone, about 90 mm, soldered to the XIAO's 5V and GND pads (on the side facing into
  the plinth). Splice them into the existing VBUS/GND pair at the rear socket.
- **Mute wires:** 26 AWG silicone (or ribbon), about 95 mm. Solder them to the XIAO_D3 and GND pads on the board's
  bottom-edge breakout row before the board goes in. The pads are through-hole: solder from the board's back and trim
  the tails on the mic side flush, as they pass 2.2 mm from the front wall. Leave the MUTE to D3 bridge open.
- **Why D3 (GPIO4):** every one of the XIAO's 14 header pins is already taken on the ReSpeaker Lite. That is D0
  (GPIO1) for the RGB LED, D1 (GPIO2) for the XU316 reset, D4/D5 (GPIO5/6) for I2C, and D6–D10 (GPIO43/44/7/8/9) for
  I2S, plus 5V, GND and 3V3. That leaves the two button-bridge pins, D2 (GPIO3, Usr) and D3 (GPIO4, Mute). Those
  sources are Seeed's pinout and the community ReSpeaker Lite ESPHome config (formatBCE). With the front mute hole
  closed, the board's Mute button no longer needs its D3 bridge, so D3 is free for the switch. The XIAO's other GPIOs
  (the JTAG pads, GPIO39–42) sit under the XIAO, inside its 2.5 mm header gap, and can't be soldered to with the
  board as shipped. GPIO4 is not a strapping pin.
- **Which lug:** a toggle closes the lug on the *opposite* side from the lever. Wire the common (middle) lug and the
  end lug that is closed with the lever **up** (check with a meter). Then lever up pulls the pin to GND (listening),
  and lever down leaves it open, so the pull-up reads high (muted). A broken wire then reads as muted, not as
  listening.
- **Why not the USB-C pigtail from the first design:** with the board upright, its USB-C points left, and the plug
  needs 15 mm past the board's end. That space is now the light sensor's pocket, and the plug can't be put in once
  the board sits in its grooves.
- **Flashing:** the XIAO's USB-C isn't reachable with the plinth closed (no opening for it, Ryan, 2026-12-20). Do the
  first flash before assembly, then use ESPHome OTA. If it ever needs USB again, take the base off and lift the board
  out. Do not back-feed: the XIAO's USB-C and the rear socket share one 5 V rail, so unplug the rear supply before
  plugging a computer into the XIAO.
- **Current at 5 V:**

| Load | A |
|---|---|
| screen board (ESP32-S3, 4.3 in backlight full) | 0.50 |
| ReSpeaker XU316 + codec | 0.20 |
| XIAO ESP32-S3, Wi-Fi peaks | 0.35 |
| amplifier, full volume, 4 Ω | 0.80 |
| **total** | **1.85** |

  That is well inside a 5 V / 3 A supply. A 5 V class-D amplifier into 4 Ω gives about 3 W, not the speaker's 5 W
  rating. That is plenty on a nightstand.

## Assembly

Hardware:

| Item | Qty | Where |
|---|---|---|
| M3 heat-set insert, 5 OD × 6 | 7 | Base-screw bosses in the body |
| M3 × 10 button head (ISO 7380) | 7 | Up through the base into those inserts |
| M3 heat-set insert + M3 × 12 button head | 2 + 2 | Tongue, as before |
| M2 × 8 self-tapping | 2 | Rear USB-C socket, as before |
| MTS-102 mini toggle, with its M6 nut and lock washer (new) | 1 | Back face |
| Silicone wire, 24–26 AWG, red and black, about 90 mm each (new) | 2 | XIAO 5V/GND to the rear socket |
| Silicone wire, 26 AWG, two colours, about 95 mm each (new) | 2 | XIAO_D3 and GND pads to the switch |
| TPU seal ring (printed) | 3 | Glued on the PCB round the two mics and the LEDs |
| TPU speaker gasket (printed) | 1 | Lip down on the grille, under the speaker's face |
| TPU foot, 5 mm (printed) | 4 | Pressed into the base's foot recesses |

The board needs no screws. The first design's M2 board screws and USB-C pigtail are gone, and so are the foam rings,
foam gasket and stick-on feet.

**The speaker fires down, so stand the plinth on a hard, flat surface and keep the 5 mm feet on.** A cloth or a soft
mat under it muffles the sound.

**A. Inserts and the empty body.** Set the body upside down. Press the 7 base-screw inserts and the 2 tongue
inserts in. Fit the light sensor and the rear socket as for the plain plinth. Solder the mute pair to the switch's
lugs. Push the switch in from inside, between the two ribs on the back wall, bushing out through its hole with the
lever's travel vertical. Put the lock washer and nut on from outside (leave the switch's second nut off: the wall is
2.5 thick and the bushing about 6).

![Step A](voice/img/voice_step_a.png)

1. M3 inserts
2. board room, behind the front wall
3. speaker room
4. wire channels
5. light-sensor pocket
6. rear USB-C socket
7. mute switch between its ribs

**B. Board.**
1. Solder the red and black wires to the XIAO's 5V and GND pads. Solder the mute pair's other ends to the XIAO_D3 and
   GND pads on the bottom-edge breakout row, and trim the tails on the mic side flush.
2. Glue a TPU seal ring, lip out, on the PCB round each mic and round the LED pair. Use small dots of CA gel on the
   flat ring, away from the mic's port.
3. With the body still upside down, lower the board in mic side forward, XIAO end at the right-wall port. Let its
   edge drop into the top's groove between the end blocks. The ring lips pass the front wall and ride up on to the
   collars at the end; the buttons pass in their recesses.
4. Run the power pair along the left of the channel to the rear socket and splice it to VBUS/GND. The mute pair runs
   along the right of the same channel to the switch.

The picture shows the body the right way up, seen from behind, with the board lifted out above its room.

![Step B](voice/img/voice_step_b.png)

1. collar (one per mic, one round the LED), its face chamfered
2. TPU seal rings (shown off the board: they are glued on its mic side)
3. top groove
4. end blocks
5. Usr button recess
6. relief for the XIAO's USB-C mouth (blind: the wall is solid outside it)
7. ReSpeaker Lite
8. XIAO ESP32-S3
9. 5V / GND pads
10. light sensor

**C. Speaker.**
1. Plug the speaker lead into the board's speaker connector, through its channel.
2. Set the speaker cone up (in this upside-down view) under the clamp, ears free in their pocket.
3. Lay the TPU gasket on its face, lip up in this upside-down view (lip down on the grille in use).

![Step C](voice/img/voice_step_c.png)

1. speaker
2. ear in its pocket (not screwed)
3. TPU gasket
4. speaker lead
5. 5 V / GND pair
6. mute pair

**D. Base.**
1. Put the base on. Its recess drops over the speaker, its groove takes the board's other edge, and its tabs fill the
   rim notches in front of the board and at the XIAO's USB-C mouth.
2. Fit the 7 M3 × 10 screws.
3. Press the TPU feet into the base's foot recesses (a drop of glue if they're loose).

![Base](voice/img/voice_parts_base.png)

1. M3 × 10 base screws (7)
2. speaker recess
3. TPU gasket
4. grille
5. groove for the board's bottom edge
6. tabs that fill the rim notches
7. TPU feet, 5 mm tall

## Checks

`tests/test_voice.py`, plus every plain-plinth check re-run on the voice assembly:
- The plain plinth is unchanged (its STLs are byte-identical to the printed ones).
- Size is as above.
- No part collides with another part or the body.
- Board: upright behind the front face, held by both grooves and the end blocks. It drops into place with the body
  upside down: every board part, swept along its path, clears the body, with at least 0.3 between mics and collars.
  The free TPU seal rings pass the front wall 0.15+ clear and touch only their own collar, squeezed 0.4.
- Mics: each sealed to its own hole in the front face.
- LED: sealed, no window, and the sensor pocket's wall beside it is solid.
- Buttons: both covered, each in a recess deep enough for it.
- Mute switch: its hole is open through the back wall with solid wall round it for the nut, and the bushing takes the
  wall, washer and nut. The ribs hold it, and it goes in from inside past everything. It sits below the speaker
  room's ceiling, 40+ mm clear of the rear socket and clear of the base screws. "MUTE" is engraved under it. The mute
  pair runs from the pads to the switch in the channel (about 95 mm). The height is still 39.2.
- TPU parts: flat on the bed, no overhang past 45°. The feet are 10–12 across and 5 tall, pressed 0.2 into the
  recesses and clear of the screw heads. The rings are clear of the mic body, with the lip on the collar's flat face.
  The gasket's lip is outside the grille holes and squeezed 0.3+.
- Light sensor: in the front-left corner, its louvres clear of the mic holes, light-tight, lead path clear.
- Front face: no openings other than the mics and louvres.
- Speaker: clamped over the grille.
- XIAO: its USB-C sits in a blind relief on the right wall's inside; nothing of it reaches outside.
- Wire channels are clear.
- The tongue screws' driver clears the board.
- Base screws clear the speaker, the feet and every lip.
- The underside is closed, and the right wall has no openings.
- Print orientation is unchanged.
- **Tip-over:** with no ballast, a push at the screen centre needs 1.49 N to tip the voice plinth back, against
  0.96 N for the plain plinth. It is taller, but the solid top over the speaker, the board and the speaker add weight
  behind the front feet.

## Open questions (with recommendations)

1. **Which XIAO pads are 5V and GND?** On the XIAO they sit next to each other at the end of one pin row, on the side
   facing into the plinth. *Recommend:* check with a meter on the board you get before soldering.
2. **Are the mics top-port?** Seeed's STEP shows no PCB hole under either mic, so the model assumes they hear
   through their tops, which now face the front holes. *Recommend:* check with a light behind the board before
   printing. If they are bottom-port, the board must turn round (mics facing back), which needs a new layout.
3. **Mic port length.** Each mic hears through 2.0 mm of wall plus a 0.6 collar and the seal ring. *Recommend:* keep
   it. If wake-word pickup is poor, the wall can go to 1.5.
4. **TPU seal rings.** 95A TPU lips 0.6 thick are only just soft enough to seal with 0.4 of squeeze. *Recommend:*
   print one ring first and press a board on it. If it doesn't seal or pushes the board back out of its grooves, print
   the rings in a softer TPU (85A) from the same STL.
5. **XIAO header height.** The header stand-off and the XIAO's USB-C height are estimates. *Recommend:* measure the
   board you get. The receptacle's mouth reaches 0.16 into the right wall, into a blind relief with 0.4 round it, so
   an error over about 0.4 in the header height needs the relief moved (`xiao_usb_mouth()` in `plinth_voice.py`)
   before printing.
6. **LED window.** *Recommend none (built).* The LED now faces the bed, so any window would glow at you at night.
   Show the assistant state on the screen instead. `LED_WINDOW = "skin"` or `"slot"` in `plinth_voice.py` opens one.
7. **XIAO port: removed** (Ryan, 2026-12-20). The plinth has one USB-C, the rear power socket, and no other opening
   for a board's USB ([parts-family.md](parts-family.md#enclosure-design-rules)).
8. **Back-feed when flashing.** *Recommend:* unplug the rear supply before connecting a computer. A Schottky diode
   in the red wire would make it safe, but it drops about 0.3 V. Leave it out unless back-feeding becomes a problem.
9. **Mute GPIO.** D3 (GPIO4) is the only free pin you can reach, and only because the front mute hole is closed.
   *Recommend:* use it and leave the MUTE to D3 bridge open. The board's own Mute button then works only on the XMOS
   (with the plinth open). If you later want both, the switch could go on D2 instead and give up the Usr button.
10. **Which way is muted.** *Recommend:* lever down = muted, and wire it so open = muted, as above. A broken wire then
    leaves the mics muted, not listening. Check the lugs with a meter, since toggles switch the opposite lug from the
    lever.
11. **Switch sizes.** The MTS-102 sizes are typical, not one maker's. *Recommend:* measure yours. The ribs leave
    0.2 each side of a 7.8 body. If the bushing is shorter than 5.5, put the nut on without the lock washer.
12. **Lever behind the plinth.** The bushing and lever stand about 16 mm off the back face. *Recommend:* leave 2 cm
    behind the plinth, or buy a short-lever version.
13. **XIAO LEDs and the light sensor.** The XIAO's charge and user LEDs are in the board room, and some light might
   reach the sensor through the cable passage. *Recommend:* if the light reading drifts at night, cover them with a
   dab of black paint or tape.

## Notes for the ESPHome config (not done here)

- **Mute switch:** a `gpio` `binary_sensor` on GPIO4 (D3), `mode: INPUT_PULLUP`. It reads high (`ON`) when muted,
  given the wiring above, so it is not inverted. Give it a short debounce (`delayed_on_off: 50ms`).
  - When it turns on (muted): stop the wake word and any running voice assistant (`micro_wake_word.stop`,
    `voice_assistant.stop`), and set the ReSpeaker's mic mute the way Seeed's ReSpeaker Lite config does (its
    `respeaker_lite` mute state over I2C).
  - When it turns off: clear the mic mute and start the wake word again.
  - Apply its state at boot too, so a plinth that powers up muted stays muted.
  - It is not `internal`, so Home Assistant gets a "Mute" entity. The screen can show a muted icon from that entity.
  - The community config (formatBCE) already uses GPIO4 as a momentary mute button. Replace that `binary_sensor`;
    don't add a second one.
- The Usr button reaches the XIAO only if bridged to D2 as Seeed's wiki describes. Otherwise it acts only on the
  XMOS. Leave the MUTE to D3 bridge open: D3 is the switch now.
- The ReSpeaker's LED is hidden. Show the assistant state (listening, thinking, speaking) on the screen itself.
- The ReSpeaker is fed 5 V through the XIAO's 5V pad.
- Don't back-feed: unplug the rear supply before connecting a computer to the XIAO.
- The XIAO's FPC antenna, if fitted, can lie on the speaker's back. Keep it away from the screen board's ESP32
  antenna.
