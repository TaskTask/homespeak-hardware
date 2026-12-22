# Nightstand parts family: three plinths, a display enclosure per screen, one joint

Status: **built in CAD, 2026-12-17** (phase 2). Ryan OK'd the joint as drawn (the Ø7 base access holes and the 7B's
full-width foot), named the Sunton 4.3 as "the 5-inch screen", confirmed the printed slab is the current one (the
12-08 rounder slab and the 12-09 bezel opening), and said no CrowPanel 7.0 enclosure. Nothing new is printed or
ordered; the printed parts' files are byte-identical to what was printed.

Every display enclosure fits every plinth through one shared joint (J1), so a screen and a base can be swapped or
upgraded on their own.

![Every display on every plinth, one joint](parts-family/img/combos.png)

## What to print

**Print now (optional):**

| File | What | Why |
|---|---|---|
| `nightstand_plinth_base_access.stl` | The small plinth's base with the two Ø7 access holes | The joint screws then go in and out from below with the base on. Your printed base works as it is; this only saves taking the base off. About a 4 mm plate. |

**Print later, when the hardware is in hand:**

| Files | When |
|---|---|
| `nightstand_7b_jointtest.stl`, `nightstand_7b_fitring.stl` and `nightstand_7b_fitcheck.stl`, then `nightstand_7b_bezel.stl`, `nightstand_7b_back.stl` | Now: 1 mm round the bracket and the buttons and a 5 mm keep-out at the antenna (2026-12-21); the bezel prints face down on the smooth plate with a PLA support interface under the glass ledge, and the bezel and back cover lock with a lap joint (2026-12-22). Print the joint test, the fit ring and the fit check (face down, PLA interface) first ([slab-7b.md](slab-7b.md), "Printed parts") |
| `nightstand_plinth_medium.stl`, `nightstand_plinth_medium_base.stl`, `voice_tpu_feet.stl`, `voice_tpu_seal_rings.stl`, `voice_tpu_speaker_gasket.stl` | When the XIAO (due Dec 21–28) is on the Lite and its header height is measured ([voice-plinth.md](voice-plinth.md)) |

**Don't print:**
- **The full plinth** (`nightstand_plinth_full*.stl`): not until the Flex arrives, its photo-estimated sizes are measured
  (list below) and the echo bench test passes.
- **The printed parts again:** the 4.3 bezel and back cover and the small plinth body and base haven't changed.

Nothing here needs you in person until you print. Any fit check waits for a time outside 8 am–6 pm Tuesday–Thursday.

Build every print file with:

```sh
cd enclosure
python enclosure.py --check            # all geometry checks (150)
python enclosure.py --family           # every print file into out/family/
NS_PLINTH_INSERT=4.2x4 python enclosure.py --family out/family-4.2   # plinth seats for 4.2 x 4 inserts (see below)
```

## The parts

| Part | What it holds | Size W × D × H (mm) | State | CAD | Print files | Parts diagram |
|---|---|---|---|---|---|---|
| **Small plinth** | Light sensor (VEML7700), rear USB-C power, ballast | 108 × 93 × 30 | **Printed**, in use | `plinth.py` | `nightstand_plinth.stl`, `nightstand_plinth_base.stl`, optional `nightstand_plinth_base_access.stl` | [parts_small](parts-family/img/parts_small.png) |
| **Medium plinth** | Light sensor + ReSpeaker Lite with XIAO ESP32-S3 + Seeed 4 Ω 5 W speaker, firing down | 108 × 93 × 39.2 | Designed, not printed | `plinth_voice.py` | `nightstand_plinth_medium.stl`, `nightstand_plinth_medium_base.stl`, TPU `voice_tpu_*.stl` | [parts_medium](parts-family/img/parts_medium.png) |
| **Full plinth** | Light sensor + reSpeaker Flex XVF3800 Linear-4 with XIAO + the same speaker | 116 × 93 × 40 | Designed, **don't print yet** | `plinth_flex.py` | `nightstand_plinth_full.stl`, `nightstand_plinth_full_base.stl`, TPU `nightstand_plinth_full_strip_gasket_tpu.stl` + the medium's TPU feet and speaker gasket | [parts_full](parts-family/img/parts_full.png) |
| **4.3-inch enclosure** (Sunton ESP32-8048S043C) | Bezel + back cover with the tongue | 150.7 × 90.4 × 14.9 | **Printed** | `slab.py` | `nightstand_bezel.stl`, `nightstand_back.stl` | [parts_43](parts-family/img/parts_43.png) |
| **7-inch enclosure** (Waveshare ESP32-S3-Touch-LCD-7B) | Bezel + back cover with the tongue and a full-width foot; the glass flush with the front | 211.1 × 131.8 × 25.0 | Redesigned to the measured board (flush glass, 2026-12-18); more room round the board after the first bezel print (2026-12-21); lap joint, bezel printed face down (2026-12-22) | `slab7.py` | `nightstand_7b_bezel.stl`, `nightstand_7b_back.stl`, `nightstand_7b_fitcheck.stl`, `nightstand_7b_fitring.stl`, `nightstand_7b_jointtest.stl` | [parts_7b](parts-family/img/parts_7b.png) |

The joint's numbers are in `enclosure/joint.py`; `enclosure/family.py` names the parts, switches between the plinths
and writes every print file. The checks are in `enclosure/tests/test_family.py` (and each part's own tests).

Notes:
- **"The 5-inch screen" is the Sunton 4.3** (Ryan, 2026-12-17).
- **No CrowPanel 7.0 enclosure** (Ryan, 2026-12-17). A new screen would get its own enclosure on the same joint.
- **The 7B's glass sits flush with the enclosure's front** (Ryan, 2026-12-18): nothing overlaps it. It sits on a
  ledge behind its overhang on four VHB pads, with 0.25 of gap round it ([slab-7b.md](slab-7b.md)).

## Enclosure design rules

These hold for the whole enclosure, every part of the family: the display slabs (4.3-inch, 7-inch and any new one)
and the plinths (small, medium, full and any new one) (Ryan, 2026-12-20). Read them before designing or changing any
part.

- **One USB-C, for power, on the plinth.** The plinth's external rear USB-C socket is the only USB opening anywhere.
  All power enters there and goes up the cable channel to the screen board's power input (the 4.3's P1, the 7B's J9
  POWER) and, in a voice plinth, to its board's 5 V pads.
- **No other USB, power or service openings, in the slab or the plinth.** No board's own USB-C (the screen board's,
  the XIAO's, the XMOS's) is reachable from outside; pockets round them stay blind.
- **Firmware updates are over Wi-Fi** (the screen's OTA, ESPHome OTA on the voice boards). Flashing, DFU or logs over
  USB are done with the enclosure taken apart: the slab's back cover off, or the plinth's base off and the board out.
- **Openings are only for what must work or be reached with the enclosure closed:** screws, the light sensor's
  louvres, mic holes, the speaker grille, the mute switch, the antenna edge. Each one needs Ryan's OK before it goes
  into the CAD, and its reason goes in that part's doc.

Removed under these rules on 2026-12-20: the 7B back cover's opening behind its UART1 USB-C (`test_no_service_opening`
in `enclosure/tests/test_slab7.py` checks its only through-holes are its screws), the medium plinth's XIAO USB-C port
in its right wall (`test_xiao_usb_not_reachable_from_outside`, `test_right_wall_closed` in `test_voice.py`) and the
full plinth's XIAO USB-C port in its left wall (`test_no_xiao_port` in `test_flex.py`). Still open: the printed 4.3-inch
back cover's BOOT / RST press tabs and their pinholes, waiting on Ryan.

## Parts diagrams

Every printed part, screw, insert, board and small part, numbered, with the key beside each picture. Exploded; the
screws and inserts are drawn at their real size on their real axes.

![Small plinth: every part](parts-family/img/parts_small.png)

![Medium plinth: every part](parts-family/img/parts_medium.png)

![Full plinth: every part](parts-family/img/parts_full.png)

![4.3-inch enclosure: every part](parts-family/img/parts_43.png)

![7B enclosure: every part](parts-family/img/parts_7b.png)

### Hardware, all parts

| Part | Small | Medium | Full | 4.3 enclosure | 7B enclosure |
|---|---|---|---|---|---|
| M3 heat-set insert, 5 OD × 6 | 6 (base) | 7 (base) | 7 (base) + 4 (board bosses) | 2 (tongue) | 6 (bezel) + 2 (tongue) |
| M3 × 12 button head (joint) | 2 | 2 | 2 | — | — |
| M3 × 10 button head | 6 (base) | 7 (base) | 7 (base) | 4 (back → bezel, self-tapping) | — |
| M3 × 16 button head | — | — | — | — | 6 (back → bezel) |
| M3 × 8 button head | — | — | 4 (core board) | — | — |
| M2 × 8 pan/button head, self-tapping | 2 (USB-C plate) | 2 | 2 | — | — |
| Feet | 4 × 10 mm stick-on bumpers | 4 TPU feet | 4 TPU feet | — | — |
| Other | ≈290 g steel shot | MTS-102 toggle with nut; 3 TPU seal rings; TPU speaker gasket | MTS-102 toggle with nut; TPU strip gasket; TPU speaker gasket; FPC (supplied) | — | 4 foam pads (1 mm EVA, 12 × 10) |

The joint screws (M3 × 12) belong to the plinth; the joint inserts are in the enclosure's tongue.

## The joint (J1)

**The shared joint is the one already printed:** the 4.3-inch back cover's tongue in the plinth's slot. The 7B
enclosure copies that tongue exactly (a test compares the two solids). The medium and full plinths cut the same slot,
moved up with their height. `enclosure/joint.py` writes it down as the interface every part must meet. Phase 2 added
three things: screws you can reach with the base on (access holes in the new bases), a seat band that fits every
plinth width (the 7B's full-width foot), and a lead-in on the new plinths' slots.

![The joint, exploded, from behind: the tongue over the slot](parts-family/img/joint_exploded.png)

1. tongue (part of every display enclosure's back cover)
2. slot in the plinth top
3. cable passage, down from the slot floor
4. seat cut: the enclosure's bottom edge sinks into it

![The tongue's end face: two inserts, the open cable channel](parts-family/img/joint_tongue.png)

1. M3 heat-set insert, 5 mm (two)
2. cable channel, open on the tongue's front face
3. the tongue's end face
4. seat band: the enclosure's bottom edge

### Drawing

![Joint J1, section through a tongue screw, dimensioned](parts-family/img/joint_drawing_section.png)

![Joint J1, the tongue's end face, dimensioned](parts-family/img/joint_drawing_end.png)

All sizes are in mm. The slab leans back 20°. Every height is measured down from the plinth's top face, so the same
numbers hold on a 30, 39.2 or 40 mm plinth.

| Feature | Size | Tolerance / fit (PETG or PLA, 0.4 nozzle, 0.2 layers) |
|---|---|---|
| Tongue | 97.25 wide × 12.0 thick × 10.0 long below the seat face; long edges R1 | — |
| Slot | tongue + 0.2 each side (97.65 × 12.4), 0.2 past the tongue's end | 0.2 a side, as printed now. The floor prints as a 20° bridge. |
| Seat band (the enclosure's bottom edge) | 14.9 deep from the back face, along the enclosure's whole flat bottom edge | sits in a cut 0.2 bigger all round; its front edge 2.2 below the plinth top |
| Seat cut (plinth top) | across the plinth's full width, out through both sides | 0.2 all round |
| Inserts | 2 × M3 heat-set, 5.0 OD × 6.0, at X = ±27 (54 apart), centred in the tongue's thickness (6.0 from the back face), along the slab | hole 4.6 × 6.5 deep, then a 3.2 × 2.5 tip relief; 1.5 mm of plastic round it at least |
| Screws | 2 × M3 × 12 button head (ISO 7380), up the slab axis from below | — |
| Clearance hole | 3.4 | — |
| Counterbore | 6.5, flat floor square to the screw, 5.0 below the tongue's end (4.8 of plastic + 0.2 gap) | Head 5.7 × 1.65. The body prints top face down, so the counterbore opens upward and needs no bridge. |
| Screw engagement | the screw passes the whole 6 mm insert and 1.0 more | its tip stops 1.8 or more short of the relief's end, with the tongue on the slot floor or 0.2 above it |
| Cable channel in the tongue | 13.0 wide, from 5.8 to 12.0 in front of the back face, open on the front face; at X −45.6 to −32.6 (left, seen from the front) | — |
| Cable passage in the plinth | 13.6 × 12.4, straight down from the slot floor to the base | It passes a USB-C plug head, a PH2.0 plug and a JST-SH plug. A USB-A plug (16 wide) does not fit. |
| Access hole in the base (medium, full; small: the optional `_access` base) | Ø7.0 on each screw axis (a 7.0 × 7.45 oval in the base) | The button head (5.7) and a 2 mm hex key pass with 0.65 to spare |
| Driver line | Ø6.4 clear along each screw axis, from the counterbore out through the base | It clears every wall, lip and part in all three plinths (checked below) |
| Lead-in | 0.6 × 45° on the slot mouth's front edge and both ends (medium and full plinths) | The printed tongue fits a chamfered slot and the slot fits a plain tongue, so old and new parts still mix |

### Screws you can reach

**The lesson from the deck box:** a screw needs a straight, open line for the driver along its own axis, clear of
every lip. Today the two joint screws are driven from inside the plinth, so the base has to come off first. In the
voice plinths that also lets the speaker out.

**Built:** a Ø7 hole through the base on each screw axis (medium and full bases; for the small plinth, the optional
`nightstand_plinth_base_access.stl`). The screws then go in and come out with a 2 mm hex key from underneath (plinth
on its back on a towel), and the base stays on. Nothing else in the joint moves.

![Section through the right-hand joint screw, small plinth](parts-family/img/joint_section_small.png)

1. tongue
2. M3 insert, 5 × 6
3. M3 × 12 button head
4. counterbore, flat floor
5. 2 mm hex key along the screw axis
6. access hole in the base
7. seat band in its cut

![The same joint on the 40 mm full plinth](parts-family/img/joint_section_full.png)

Same numbering. The joint rides 10 mm higher, so the key reaches 10 mm further. A standard 2 mm L key's long arm is
about 50 mm, which is plenty.

![Underside of the small plinth: where the key goes in](parts-family/img/joint_underside_small.png)

1, 2. the access holes, one for each joint screw

**Tested on every plinth** (`test_access_holes_and_driver_line`): a Ø6.4 cylinder along each screw axis, from the
counterbore floor out through the underside, meets nothing with the base on: no wall, no base, and none of the
boards, the speaker, the XIAO, the wires or the screws. At Ø7.0 the Lite plinth's 3.5 mm jack just touches the line
(0.0 mm³), so the access holes are Ø7 and the in-plinth line is checked at Ø6.4.

| Plinth | Height | Counterbore floor below the top | Access-hole centres in the base (X, distance back from the front face) |
|---|---|---|---|
| Small | 30 | 19.4 | ±27, 16.2 |
| Medium | 39.2 | 19.4 | ±27, 12.8 |
| Full | 40 | 19.4 | ±27, 12.6 |

On all three plinths the holes keep 2.5 mm or more from the foot recesses and 7 mm or more from the base screws,
and they are well clear of the sensor tab. They are on the underside, out of sight.

### Self-alignment

- **Across:** the tongue in the slot centres the enclosure to ±0.2.
- **Tilt and height:** the seat band in the cut sets them. The two screws pull the tongue down the slab, so the seat
  carries the load and the tongue's end stays 0.2 off the slot floor. A 2 N tap on a 7-inch screen puts about
  190 N·mm on the joint, under 0.1 MPa ([slab-7b.md](slab-7b.md)).
- **The lead-in** (medium and full plinths) lets the tongue find the slot without catching on the mouth.

### Cables through the joint

Every display enclosure brings its leads down its own bays into the tongue's channel. They then go through the
passage into the plinth:
- power to the rear USB-C socket;
- the light-sensor pigtail to the VEML7700.

The channel and passage don't change.

**Sensor pigtail (as wired):**

| Wire | Signal | Sunton P4 | 7B H1 | VEML7700 pad |
|---|---|---|---|---|
| black | GND | GND | GND | GND |
| red | 3.3 V | 3.3V | 3V3 | VIN |
| blue | IO17 | IO17 (SCL) | SCL | SCL |
| yellow | IO18 | IO18 (SDA) | SDA | SDA |

The assembly guide now uses these colours.

### Limits the joint sets

| | Rule | Why |
|---|---|---|
| Plinth width | 103 to 122 | Slot 97.65 + 2.5 walls each side; at most the narrowest enclosure's flat bottom edge (126.6, the 4.3-inch) less 2.3 a side, so the seat band fills the cut on every enclosure |
| Plinth height | 25 or more | The counterbore floor sits 19.4 below the top; it must stay 1 mm above the base's top face (base 4) |
| Plinth front | front face at Y −35 or further forward (as now) | The access holes and the driver lines stay inside the base, behind the front rim |
| Enclosure | the 4.3-inch back cover's tongue and seat band, unchanged, along its whole flat bottom edge; leads down the channel at X −45.6 to −32.6 | The joint |

### Inserts and screws

- **Default: M3 heat-set inserts, 5 mm OD × 6 long,** everywhere. `hardware.py` holds the sizes; correct them after a
  caliper check.
- **The joint always uses the 5 × 6 inserts** (in the tongue), whatever else is built.
- **4.2 mm inserts (optional):** build with `NS_PLINTH_INSERT=4.2x4` and the plinths' base-screw seats (and the full
  plinth's board bosses) are sized for an M3 insert **4.2 OD × 4.0 long** (hole 3.8 × 4.5, then the tip relief); the
  columns round them stay the 5 × 6 size. The design assumes 4.0 long: if yours are longer, set the length in
  `hardware.INSERT_SEATS`. With 4.2 × 4 seats the base screws become **M3 × 8** (M3 × 10 with 5 × 6); the board
  screws stay M3 × 8. The tests pass with either.
- **Screws:** button heads everywhere, in flat counterbores (no countersinks).

| Screw | Where |
|---|---|
| M3 × 12 | the joint |
| M3 × 10 (M3 × 8 with 4.2 × 4 seats) | plinth bases |
| M3 × 8 | the full plinth's core board |
| M3 × 16 | 7B back cover (and the 7B's four backup screws, only if its tape lets go) |
| M3 × 10, self-tapping | 4.3 back cover |
| M2 × 8, self-tapping | the rear USB-C plate |

## How each part uses the joint

**Plinths.** Each cuts the same slot, seat cut, passage and screw lines, at its own height (`plinth.set_height`).
What sits round the driver lines:

- **Small:** solid plastic. The front ballast pocket and the base screws already keep clear of the counterbores.
- **Medium (Lite):**
  - The board room sits in front of the slot, and the driver lines run behind the board, clear of the jack and the
    XIAO.
  - The 5 V and mute channel was already moved clear of the right-hand screw's driver path.
  - **XIAO note:** the board room has 7.4 mm behind the Lite's back face, and the model's XIAO stands 7.0 off it
    (a 2.5 mm header spacer, the XIAO's PCB and its parts). Solder the incoming XIAO on short headers (2.5 mm spacer
    or less), or measure it before the medium plinth is printed.
- **Full (Flex):**
  - The FPC channel runs between the two screws, under the slot.
  - The core board and the speaker sit behind them.

**Display enclosures.** Each back cover carries the identical tongue and the seat band:

- **4.3-inch:** defines the joint. It's the tongue as printed.
- **7B:**
  - Tongue: identical (tested).
  - **Seat band:** the foot now runs the whole flat bottom edge (183.1 mm, corner to corner), as the 4.3-inch slab's
    bottom edge does, so it fills the seat cut on every plinth up to 122 wide. It was the 108 plinth's width + 4
    (112), which would have left 2 mm gaps on the 116 full plinth.

![7B on the full plinth: the foot along the whole bottom edge](parts-family/img/combo_7b_seat.png)

1. the 7B's foot (seat band), the full width of its flat bottom edge
2. the full plinth, 116 wide

Every combination is tested for collisions, the tongue in the slot and the seat band covering the cut
(`test_every_display_on_every_plinth`, `test_seat_band_covers_every_plinth_width`), and for tip-over: the push
backward at the picture's centre that tips it over the rear feet (`test_tip_over`; parts at 40 % effective density,
the boards and speaker inside, steel shot in the small plinth's pockets):

| | Small (30, ballast) | Medium (39.2) | Full (40) |
|---|---|---|---|
| 4.3-inch | 2.1 N (printed, in use) | 1.2 N | 1.1 N |
| 7B | 3.1 N | 2.2 N | 2.2 N |

The medium and full plinths have no ballast: Ryan's small plinth stood fine without its ballast (2026-12-10), and they
carry the speaker and boards instead. The test asks 2 N of the small plinth and 1 N of the others. A firm tap on a
4.3 screen on the medium or full plinth could rock it; a little ballast under the base fixes that if it shows up.

## Parts already printed

Printed: the 4.3-inch bezel and back cover (the 12-08 rounder slab with the 12-09 bezel opening, i.e. the current
files) and the small plinth body and base. A test re-exports them and checks their volumes; their STLs were compared
byte for byte before and after phase 2 and are identical.

| Printed part | Change | Reprint? |
|---|---|---|
| 4.3-inch bezel | none | **No** |
| 4.3-inch back cover (the tongue) | none: it defines the joint | **No** |
| Small plinth body | none (no lead-in: the printed body works without it) | **No** |
| Small plinth base | none; a second file, `nightstand_plinth_base_access.stl`, adds the two Ø7 access holes | **Optional.** Without it nothing changes: take the base off to reach the joint screws, as today. Drilling the printed base isn't advised: the holes run at 20° to the plate. |
| Feet, inserts, screws, socket | none | — |

## Measure when the Flex arrives

These are photo estimates (±1 mm, `respeaker_flex.py` `[PHOTO]`) or disputed. Each is one constant, and the full
plinth isn't printed until they're checked.

1. **12 V terminal block height** (`CORE_PARTS_EST["terminal"]`, 8.5 above the PCB). It sets the plinth's height:
   40.0 = 37.2 + 1.2 air + 1.6 top.
2. **The core board's FPC connector:** position and height (`CORE_PARTS_EST["fpc"]`, 2.5 tall, on the +y edge).
3. **The XIAO on the core board:** its outline position (`XIAO`), its shield height (`XIAO_PARTS_H`, 2.5), and how far
   its USB-C sticks out past the edge (`XIAO_USB_OUT`, 1.5). They set its clearance to the (solid) left wall.
4. **Strip PCB thickness** (`STRIP_T`): the DXF says 1.2 and the STEP says 1.51; 1.5 is used.
5. **The 5V_IN / GND header holes and the free XIAO pads** (`PAD_5V_IN`, `PAD_XIAO_GPIO`), for the wire runs.
6. **The jack and XMOS USB-C overhangs past the board edge** (2.0 and 1.3, from the STEP). They size the back-wall
   pockets.
7. **With a meter:** is the XIAO's 5V pad on the board's 5 V rail? It decides where the rear socket's 5 V goes.
8. **The FFC length actually needed** (9 cm modelled; the 20 cm cable in the box folds under the board).
9. **The strip's M3 hole positions** (`STRIP_HOLES_X`, ±31.25) and its parts' heights on the back (mics 1.39, the IC
   1.30, the FPC connector 2.0): the printed pins, the slide-in relief and the base's keeper fingers are placed from
   them.

Then an **echo bench test**: the speaker in a stand-in box, playing TTS while the XVF3800 listens, before the full plinth
is printed.

## Regenerating the pictures

```sh
cd enclosure
pip install pyvista pillow matplotlib     # on top of requirements.txt
python render_family.py                   # joint pictures and combinations, into docs/parts-family/img
python render_parts.py                    # the five parts diagrams, into docs/parts-family/img
```
