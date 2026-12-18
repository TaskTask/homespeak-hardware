# Nightstand screen assembly

The enclosure as built from the current `enclosure/` sources: power through P1, an open cable notch, a rounded
screen enclosure (the "slab"), and a bezel opening sized to the lit picture. Every screw, insert and board is shown
on a render of the real print files, numbered where it goes. The design notes behind the plinth are in
[`docs/plinth-two-piece.md`](../plinth-two-piece.md).
For the voice plinth (ReSpeaker Lite and speaker), see [`docs/voice-plinth.md`](../voice-plinth.md).
For the 7-inch slab (Waveshare ESP32-S3-Touch-LCD-7B) on this same plinth, see [`docs/slab-7b.md`](../slab-7b.md).
This is the small plinth of the [parts family](../parts-family.md) (small, medium and full plinths, the 4.3-inch and
7B enclosures, all on one joint); its parts diagrams show every screw and insert of each part.

![Assembled nightstand screen on its plinth](img/hero.png)

**4** printed parts · **8** M3 heat-set inserts · **14** M3 screws and 2 × M2 · **≈290 g** steel ballast

Front and back below are as the finished screen sits on the nightstand.

## Printed parts

The STL files aren't checked in. Build them with the CadQuery model:

```sh
cd enclosure
pip install -r requirements.txt
python enclosure.py --check   # geometry checks
python enclosure.py out       # writes the STLs to enclosure/out/
```

Each STL is already in print orientation, with no supports. Slice at 0.2 mm layers so the base's counterbore
bridges land on whole layers.

| File | Bed face | Notes |
|---|---|---|
| `nightstand_bezel.stl` | Front | Rounded 12 mm corners, soft front edge, open cable notch. The opening hides the display's black border (it sits 2.25 mm above the glass centre). The 0.8 mm light lip is its first 4 layers. Print with the back cover. |
| `nightstand_back.stl` | Back | Rounded to match the bezel. Includes the tongue. |
| `nightstand_plinth.stl` | Top | Louvred slots over the light sensor. Alternatives: `nightstand_plinth_sensor-skin.stl` (a thin skin, light filament only) or `nightstand_plinth_sensor-open.stl` (an open window). |
| `nightstand_plinth_base.stl` | Underside | A tab at the front fills the sensor notch. |
| `nightstand_plinth_base_access.stl` (optional) | Underside | The same base with two Ø7 holes on the tongue-screw axes, so the two joint screws go in and out with a 2 mm hex key from below with the base on ([parts-family.md](../parts-family.md)). Otherwise identical; print it only if you want that. |

## Hardware

| Qty | Part | Goes |
|---|---|---|
| 8 | M3 heat-set insert, 5 mm OD × 6 mm | 6 in the plinth body, 2 in the tongue |
| 6 | M3 × 10 button head (ISO 7380) | Base → body |
| 4 | M3 × 10 button head | Back cover → bezel (self-tapping into plastic) |
| 2 | M3 × 12 button head | Plinth → tongue, from inside |
| 2 | M2 × 8 pan or button head | USB-C plate → back wall (self-tapping) |
| 4 | 10 mm stick-on bumper | Recesses in the base |
| ≈290 g | Steel shot (or washers, or lead) | Both ballast pockets |

Don't swap the base screws for M3 × 12: they bottom out. Tools: an insert tip for the soldering iron, a 2 mm hex
key, a small Phillips or 1.3 mm hex for the M2s, flush cutters.

## Electronics

| Part | Notes |
|---|---|
| Sunton ESP32-8048S043C board | Seen from the back: USB-C on the right (left empty), BOOT/RST on the left, P4 on the bottom edge near the USB-C end. Power goes in on P1. |
| VEML7700 module, small (16.5 × 16.6 mm) | No socket. Solder the lead to its pads. |
| JST-SH 1.0 mm 4-pin pigtail, 150–200 mm | P4 → light sensor. |
| MX1.25 (1.25 mm) 4-pin cable, single-ended | P1 → rear USB-C socket. Use only 5V and GND; cut and insulate TX and RX. |
| Bare USB-C panel receptacle | Plate 20.1 × 6.7 mm, two 2 mm holes. Rear of the plinth. |

### Sensor lead (P4 → VEML7700)

| Wire | Board P4 | Sensor pad |
|---|---|---|
| black | GND | GND |
| red | 3.3V | VIN |
| blue | IO17 | SCL |
| yellow | IO18 | SDA |

These are the pigtail's colours as wired. If SDA and SCL end up swapped, it's a one-line firmware change.

### Power (rear USB-C socket → P1)

| Rear socket | Board P1 |
|---|---|
| VBUS | 5V |
| GND | GND |
| — | TX, RX: cut and insulate |

P1 is the side-entry header on the USB-C edge, just below the board's USB-C. Top to bottom its pins are GND, RXD,
TXD, 5V (5V is farthest from the USB-C). Go by the labels and the wire's position in the plug, not its colour.
There's no USB data through the rear port: flash over Wi-Fi, or with the back cover off. The socket board has the
5.1 kΩ CC resistors, so any USB-C charger will power it.

## Steps

### 1. Press in the heat-set inserts

![Plinth body, upside down, with the base inserts](img/step1.png)

*Plinth body, upside down.*

1. Six base inserts, pressed into the round holes in the ledge around the underside. Push each one flush with the
   ledge; the base screws into these.

Set the iron to about 200–220 °C for PLA (230–245 °C for PETG) and press slowly and square. Stop when the insert
is flush; plastic shouldn't well up over the top. Put the two tongue inserts (step 3, in the back cover's tongue)
in now too, while the iron is hot.

### 2. Board into the bezel

![Bezel, inside up, with the board above it](img/step2.png)

*Bezel, inside up, with the board above it.*

1. Board, display side down. Its four corner holes drop over the pegs in the bezel.
2. Board USB-C (right side): leave it empty. Power comes in on P1.
3. P1 power header, on the USB-C edge below the USB-C: the MX1.25 power cable plugs in here, parallel to the board.
4. BOOT and RST switches on the left.
5. P4 sensor connector on the bottom edge, near the USB-C end.
6. Four screw bosses near the corners. The back cover screws go into these.
7. Open cable notch: lay the power lead and the sensor lead in here (no threading).

Plug the MX1.25 power cable into P1 and the JST-SH pigtail into P4, and run both leads flat along the bays to the
notch: the power lead runs down the lane beside the board, past the corner boss. Lay the glass against the lip; it
should sit 0.8 mm behind the front face.

### 3. Back cover and tongue

![Back cover, outside face up](img/step3.png)

*Back cover, outside face up.*

1. Four M3 × 10 button heads through the back cover into the bezel bosses. Snug only: they cut their own thread.
2. Two M3 inserts in the tongue's bottom face, flush.
3. Tongue: drops into the slot in the top of the plinth.
4. BOOT and RST flex tabs: press them with a pin through the small holes.
5. Open cable channel down the tongue: lay the power lead and the sensor lead in it before closing.

Lay both cables in the channel, then close the back cover. The cables end up running down the front face of the
tongue.

### 4. Slab onto the plinth

![Plinth body, upside down, with the tongue screws](img/step4.png)

*Plinth body, upside down (the front is the face with the slots).*

1. Cable passage: feed the power lead and the sensor lead down through here.
2. Two M3 × 12 button heads, from inside, through the counterbores in the slot floor into the tongue inserts.

Feed the cable ends down the passage and seat the tongue in the slot. Turn the whole thing over onto a towel and
drive the two tongue screws. (With the optional access-hole base, you can instead do this step last, base on: the
screws and a 2 mm hex key go in through the base's two Ø7 holes.) Snug them; PLA creeps if they're overtightened. Upside down, left and right are
swapped compared with looking at the front.

### 5. Rear USB-C socket

![Plinth body, upside down, with the USB-C receptacle](img/step5.png)

*Plinth body, upside down.*

1. Receptacle: solder the P1 cable's 5V and GND to its VBUS and GND, feed the cable in through the back-wall
   opening from outside, then press the plate flush into its recess.
2. Two M2 × 8 screws through the plate into the pilot holes.
3. Slack bay and tunnel: coil spare wire here and lay the rest flat toward the passage.

The socket sits 37 mm left of centre, seen from the front. Its screw heads stay outside, so it comes off without
opening the plinth.

### 6. Light sensor

![Plinth body, upside down, with the light sensor](img/step6.png)

*Plinth body, upside down.*

1. VEML7700, chip side toward the front wall (the slots), pad edge toward you (down onto the base). Slide it
   straight down into the side guides.
2. Sensor pocket behind the slots. The rim is notched here so the chip clears it.
3. The lead runs along the floor from the passage to the sensor.

Solder the pigtail to the sensor pads first (see the wiring table), with the wires leaving flat so they bend behind
the board. The base holds the board in once it's on.

### 7. Ballast

![Plinth body, upside down, with the ballast pockets](img/step7.png)

*Plinth body, upside down.*

1. Main ballast pocket.
2. Small front pocket. Fill it too: weight at the front helps most.

About 290 g of steel shot between the two. Bag it or lock it with a little epoxy or hot glue so it can't rattle,
and keep it below the ledge so the base sits flat.

### 8. Close the base

![Base, seen from underneath](img/step8.png)

*Base, seen from underneath.*

1. Six M3 × 10 button heads, up through the counterbores into the body inserts.
2. Lugs round the four side screws: they drop into notches in the rim.
3. Sensor tab at the front: fills the rim notch under the sensor.
4. Four feet recesses: stick the bumpers in.

Check the lead isn't pinched between the base and the sensor pocket, then drive the six screws. Stick on the feet
last.

## After it's together

Power it from the rear socket. Check the lux reading through the slots against a phone light meter in the same
spot; the cover reads lower than an open hole, so scale the auto-brightness thresholds if needed.

Give the top of the screen a firm tap toward the back. It shouldn't rock onto its rear feet; if it does, pack the
ballast tighter or switch to lead.

To take the screen off later: base off first (6 screws), then the 2 tongue screws. With the access-hole base, just
the 2 tongue screws, through the holes.

## Still worth measuring

These came from listing photos. If any is off, the plinth body needs a reprint:

- The USB-C receptacle's plate thickness (1.5), hole spacing (≈15.3), and the module behind it (≈10.5 × 4.5 × 13).
- The insert size (5.0 OD × 6.0 assumed).

## Regenerating the images

The images in `img/` come from [`enclosure/render_assembly.py`](../../enclosure/render_assembly.py), which renders
the STLs in `enclosure/out/` with pyvista and draws the numbered callouts. Rebuild the STLs first, then:

```sh
cd enclosure
pip install pyvista pillow
python render_assembly.py
```

If a step's callouts change, update its numbered list here to match `STEPS` in the script.
