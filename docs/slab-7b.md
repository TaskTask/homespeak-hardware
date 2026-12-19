# 7-inch slab (Waveshare ESP32-S3-Touch-LCD-7B)

Status: designed, not yet printed (2026-12-13). The board hasn't arrived; its sizes come from Waveshare's STEP model
and outline drawing (see "Measure when the board arrives"). CAD is in `enclosure/slab7.py` (board sizes in
`enclosure/board7b.py`); the checks are in `enclosure/tests/test_slab7.py` and run with `python enclosure.py --check`.

A new screen enclosure (the "slab") for the Waveshare ESP32-S3-Touch-LCD-7B, touch version, on the **unchanged plinth**.
The 4.3-inch slab (`slab.py`) is untouched and still builds; the plinth fits either slab.

![The 7-inch slab on the plinth](slab-7b/img/hero.png)

![From behind: six screws, the USB service opening, the plinth's rear USB-C](slab-7b/img/back_view.png)

**2** printed parts · **8** M3 heat-set inserts · **6** M3 × 16 + **2** M3 × 12 button heads · **4** foam pads

| | 4.3-inch slab | 7-inch slab |
|---|---|---|
| Outside | 150.7 × 90.4 × 14.9 | 211.1 × 128.9 × 27.2 (131.9 tall with the foot) |
| Picture opening | 96.5 × 55.7 | 154.5 × 86.3 |
| Frame round the picture (side / top / bottom) | 27.1 / 9.6 / 25.1 | 28.3 / 20.3 / 22.3 |
| Mass with the board (estimate) | 72 g | about 340 g |

## How it joins the plinth

![Section at the centre line: the foot in the plinth's cut, the tongue in its slot](slab-7b/img/joint.png)

*Section at the centre line, seen from the right: 1 foot, 2 step, 3 tongue in the plinth's slot, 4 glass, 5 PCB.*

The plinth isn't changed. Its slot, the cable passage, the tongue screws and the cut in its top are all derived from
`slab.py`'s numbers, and `slab7.py` is built in that same frame, so the 7-inch slab meets the plinth exactly where the
4.3-inch one did:

1. **Foot.** The plinth's top is cut for the 4.3-inch slab's bottom edge (14.9 thick). The 7-inch slab keeps that
   strip at its bottom edge as a foot along its whole flat bottom edge (183.1, corner to corner; it was the 108
   plinth's width plus 2 mm each side until 2026-12-17), so it drops into the cut and fills it on every plinth of the
   [parts family](parts-family.md), up to 122 wide. Its lower front edge is a 45° chamfer so the bezel prints without support.
2. **Step.** The 7B needs a deeper slab (27.2). The back face stays where the 4.3-inch slab's was, so the extra 12.3
   goes forward. Forward of the old front face, the bottom steps up 3.0 mm and clears the plinth top by 0.6.
3. **Tongue.** The same tongue as the 4.3-inch back cover: same size and place, same two M3 inserts, same cable
   channel. A check compares the two solids below the slab and finds them identical. It goes into the plinth's slot
   and takes the two M3 × 12 screws from below, as before.
4. **Cables.** They come down the same channel and the plinth's passage as before (see "Cables").

The plinth is 108 wide against the slab's 211, so the slab overhangs it by 51.5 a side (it was 21.3).

## Stability

The checks use the same method as `tests/test_assembly.py`: PETG and PLA at about 40 % effective density, steel shot
at 50 % packing in both ballast pockets, and the 7B at an estimated 230 g with its centre 9 mm behind the glass.
The pivot is the rear feet's back edge, and the push is backward on the slab's front face.

| | 4.3-inch slab | 7-inch slab |
|---|---|---|
| Total mass, ballasted | 453 g | 724 g |
| Centre of mass, Y (rear pivot at 52) | 15.6 | 11.3 |
| Restoring moment about the rear feet | 162 N·mm | 289 N·mm |
| Largest tap at the picture's centre (75 / 96 mm up) | 2.14 N | **3.00 N** |
| Largest tap at the top edge (113 / 156 mm up) | 1.43 N | **1.86 N** |
| Without any ballast, at the centre | 0.92 N | 2.04 N |

The 7-inch slab is steadier than the 4.3-inch one even though it stands 43 mm taller. Leaning back 20°, its weight
still sits well in front of the rear feet, so the extra 270 g adds restoring moment faster than the taller tap adds
tipping moment. If the board weighs 180 g it still takes 2.75 N at the centre (the check is for 2 N), and even
unballasted it takes 2.04 N. Fill the ballast pockets anyway.

- **Sideways:** a push on a top corner needs about 2 N to tip it over the side feet.
- **Joint:** a 2 N tap at the centre puts about 190 N·mm on the tongue. That is under 0.1 MPa of bending in its
  79 × 12 section, and the foot in the plinth's cut carries most of it. The two M3 tongue screws only hold the tongue
  down.
- **Plinth change needed:** none.

## Printed parts

The STL files aren't checked in. Build them with the CadQuery model:

```sh
cd enclosure
pip install -r requirements.txt
python enclosure.py --check   # geometry checks (all slabs and plinths)
python enclosure.py out       # every STL into enclosure/out/, the 7-inch slab's included
python enclosure.py --7b      # only the 7-inch slab (plus the render stand-ins in out/7b/)
```

| File | Bed face | Notes |
|---|---|---|
| `nightstand_7b_bezel.stl` | Front | 211.1 × 131.9 × 19.2. Rounded R14 corners and a soft 3 mm front edge. The 0.8 mm lip in front of the glass is its first 4 layers; the opening has a 0.6 mm 45° bevel. The foot's chamfer is the only overhang (45°). |
| `nightstand_7b_back.stl` | Back | 211.1 × 141.9 × 24.8, tongue included. The four clamp fingers grow up from the bed side. |
| `nightstand_plinth.stl`, `nightstand_plinth_base.stl` | | Unchanged: the 4.3-inch slab's plinth, same files. |

Print notes:

- **PETG**, 0.2 mm layers, no supports. Both slab parts fit a 220 × 220 bed with about 4.5 mm to spare on the long
  axis. Use a brim or a clean, glued bed on the bezel: it is a long thin frame and PETG lifts at corners.
- 3 walls and about 20 % infill. The bezel's frame is solid 8.8 × 19 mm all round, and that weight helps the stability.
- The bezel and back cover are bed-face-down, so the visible front and back faces get the bed finish. Print them in
  the same filament.

## Hardware

| Qty | Part | Goes |
|---|---|---|
| 6 | M3 heat-set insert, 5 mm OD × 6 mm | Bezel frame: one each side top and bottom, one top centre, one bottom centre |
| 2 | M3 heat-set insert, 5 mm OD × 6 mm | Tongue's bottom face (as on the 4.3-inch back cover) |
| 6 | M3 × 16 button head (ISO 7380) | Back cover → bezel inserts, heads in counterbores in the back face |
| 2 | M3 × 12 button head | Plinth → tongue, from inside the plinth (the plinth's existing screws) |
| 4 | Foam pad, 1 mm closed-cell (EVA) tape, 12 × 10 mm | On the glass's back face, under each clamp finger |

The screw lengths: the M3 × 16 head sits 2.0 into the back face, the screw passes 8 mm of back cover and the whole
insert, and its tip stops 1.0 short of the end of the tip relief. Don't go longer. The insert holes follow
`hardware.py` (4.6 × 6.5 for a 5 × 6 insert).

## Electronics and cables

| Part | Notes |
|---|---|
| Waveshare ESP32-S3-Touch-LCD-7B (touch) | Seen from the back: the PH2.0 header row on the left edge, the USB-C pair on the right, the ESP32 module and its antenna top right. |
| Power lead: rear USB-C socket → **J9 POWER** | 2 × about 26 AWG silicone, PH2.0 2-pin plug. VBUS → J9 5V, GND → J9 GND (silkscreen GND / 5V). The rear socket and its wiring in the plinth are as before. |
| Light sensor lead: VEML7700 → **H1 I2C** | Re-terminate the existing pigtail with a PH2.0 4-pin plug: the Sunton's JST-SH won't fit. H1's silkscreen order is 3V3, GND, SDA, SCL; the wire-by-wire table is in [boards.md](boards.md#light-sensor-veml7700-wiring). |

Both headers are vertical, so the plugs go in from the back and the wires leave backward. That, not the board,
sets the slab's depth (see "Depth"). Bend the wires over toward the left edge of the PCB right at the plug.

Power and logs over USB: the back cover has an opening behind the **UART1** USB-C (the lower of the two, on the right
edge seen from the back). A right-angle USB-C cable goes in through it, down beside the PCB and sideways into the
port. USB-C is reversible, so either hand of angled plug turns its cable toward the back. Use UART1, not the "USB"
port, while J9 is powered (see [boards.md](boards.md#power-5-v-from-the-plinth)). The ordinary way to update is over
Wi-Fi. Open question (2026-12-18): on the first board the UART1 port did not reach the ESP32 (probably the board's
UART selection switch), and flashing and logs went through the "USB" port instead
([boards.md](boards.md#usb-ports-flashing-and-logs)); check the switch before printing the back cover.

## Parts diagram

![Exploded: every part in the slab](slab-7b/img/parts.png)

1. Bezel.
2. Six M3 heat-set inserts in the bezel frame.
3. The 7B, glass down.
4. Four foam pads, on the glass's back face where it overhangs the LCD.
5. Power lead in J9 POWER (red).
6. Light sensor lead in H1 I2C (yellow).
7. Back cover with the tongue.
8. Two M3 heat-set inserts in the tongue's bottom face.
9. Six M3 × 16 button heads.

## Steps

### 1. Inserts into the bezel

![Bezel from behind, with its inserts](slab-7b/img/step1.png)

*Bezel, face down, seen from behind.*

1. Six M3 inserts into the holes in the frame's back face, flush. Press slowly and square, about 230–245 °C for PETG,
   and stop when the insert is flush.
2. Glass pocket: the glass sits face down against the 0.8 mm lip, 0.25 clear all round.
3. Cable notch in the bottom wall, open toward the back. The leads lay into it.
4. Bottom wall; the foot is behind it, along the bottom edge.

Press the two tongue inserts (step 3) while the iron is hot.

### 2. The 7B into the bezel; foam; leads

![The 7B in the bezel, foam on the glass, leads to the notch](slab-7b/img/step2.png)

*Bezel face down, the 7B in it, seen from behind.*

1. The 7B, glass face down, into the pocket. Its antenna corner (7) goes top right seen from behind, which is top
   left from the front.
2. Four foam pads on the glass's back face, where the glass overhangs the LCD's metal bracket, near the top and bottom
   of each side. They sit under the back cover's clamp fingers.
3. Power lead into J9 POWER, the top header of the row.
4. Sensor lead into H1 I2C, the fifth header.
5. Run both leads over the PCB's left edge, down beside it, and along the bare bracket below the PCB.
6. Down past the bracket's bottom edge into the cable notch. Keep them clear of the black flex cables in the middle.
7. ESP32 antenna. Nothing metal goes near it, and the back cover is thinned over it.

Make sure the glass lies flat against the lip all round before closing.

### 3. Back cover

![Back cover, outside, with its screws and the tongue inserts](slab-7b/img/step3.png)

*Back cover, outside face up.*

1. Six M3 × 16 button heads into the bezel's inserts. Tighten them in a cross pattern until the back cover seats on
   the bezel all round, then snug. The fingers squeeze the foam about 0.4.
2. Two M3 inserts in the tongue's bottom face, flush.
3. Tongue: it goes into the plinth's slot.
4. USB service opening behind UART1.

![Back cover, inside: the clamp fingers](slab-7b/img/inside.png)

*Back cover, inside.*

1. Four clamp fingers. They reach past the LCD's sides and press the foam pads on the glass.
2. Cable channel: lay both leads in it before the back cover goes on. It runs on down the tongue's front face.
3. Lap joint: the bezel's 1.2 mm lip laps over this step.
4. Back plate thinned to 1.2 over the antenna.

### 4. Onto the plinth

As for the 4.3-inch slab ([assembly guide](assembly/README.md), step 4): feed both leads down the plinth's passage,
seat the tongue in the slot, and drive the two M3 × 12 screws from inside the plinth (base off). The power lead goes
to the rear USB-C socket (step 5 there), the sensor lead to the VEML7700 (step 6). Ballast and the base as before.

## How the glass is held

![Section through a finger: lip, glass, foam, finger](slab-7b/img/finger.png)

*Section through the right-hand top finger, seen from below.*

1. Bezel lip, in front of the glass's black border.
2. Cover glass, 1.0 thick.
3. Foam pad, 1.0, squeezed to 0.6.
4. Clamp finger on the back cover.
5. Bezel frame, with an insert for the back-cover screw.

The touch glass is bonded to the LCD and is the board's only edge. It overhangs the LCD's bracket by 15.4 on one side
and 12.1 on the other. The bezel's lip holds it from the front. From behind, four fingers on the back cover press it
into the lip through foam, which takes up the glass's thickness tolerance. No screw goes into the board, and the 7B
comes out when the back cover comes off.

The panel's four M3 mounting points aren't used. Screwing the board to the back cover through them would set the
glass's position from the LCD's depth, a number the drawing doesn't give. A gap at the lip would then show, or the
glass would be pressed too hard. The fingers bear on the glass itself.

## Depth

From Waveshare's STEP model, measured back from the glass face:

| | mm |
|---|---|
| Glass face → LCD bracket back (= PCB front) | 8.5 |
| PCB back | 10.1 |
| Tallest parts on the PCB except the headers (USB-C, buttons, ESP32 module) | 13.7 |
| PH2.0 header tops | 18.4 |
| Plug past the header (estimate) + wires bent over (estimate) | + 2.0 + 3.5 = **23.9** (`board7b.DEPTH`) |

Add 0.5 of clearance, a 2 mm back plate and the 0.8 lip, and the slab is 27.2 thick. Without the vertical headers'
plugs it would be about 17.

If 27 looks too thick once printed, the next step is a thinner slab with a small raised cover on the back over the
header row only. It isn't modelled.

## Measure when the board arrives

The printable one-page sheet, with a sketch and the tolerances, is [slab-7b-measure.md](slab-7b-measure.md)
([PDF](slab-7b/slab-7b-measure.pdf)).

Each one is a single constant in `enclosure/board7b.py` (or `slab7.py`). Change it, run `python enclosure.py --check`,
and rebuild.

1. **Depth with the leads plugged in** (`PLUG_PROUD`, `WIRE_BEND` → `DEPTH`). Lay the board glass down, plug in the
   J9 and H1 leads, bend the wires over, and measure from the bench to the highest wire. It is 23.9 in the model, and
   the back plate is 0.5 above that. This is the important one: the bezel's front moves with it.
2. **Glass thickness at the overhang** (`GLASS_T`, 1.0) and **the overhang each side** (`PANEL_X`, `PANEL_Y`: 15.4
   right and 12.1 left seen from the back, 7.9 top, 5.2 bottom). The fingers need 1.0 ± 0.3 for the foam to work.
3. **Glass outline** (`GLASS_W`, `GLASS_H`, 192.96 × 110.76) and its corner radius. The pocket is 0.25 a side.
4. **Black border** (`VIS_W`, `VIS_H`, `VIS_DY`): 154.88 × 86.72, 11.00 top and 13.04 bottom. The opening is 0.2
   inside the visible area each side.
5. **Mass** of the board (`MASS_G`, 230 g estimate), for the stability check.
6. **Header positions** (`HDR_Y`) and the **UART1 USB-C** position (`USB_Y`), for the service opening.
7. **Foam:** the tape's real thickness (`FOAM_T`, 1.0).
8. **Inserts:** 5.0 OD × 6.0 long, as before (`hardware.py`).

## Assumptions and decisions

- The plinth is unchanged; the joint, cable path and stability checks above show it carries the 7-inch slab.
- Landscape, with the drawing's top at the top: the antenna and BOOT / RESET at the top, the LCD's flex at the
  bottom. The firmware worker's notes in [boards.md](boards.md#notes-for-the-7b-enclosure) agree.
- The extra depth goes forward and the back face stays put, so the joint, and the plinth's cut for the slab's bottom
  edge, stay exactly as they were. Pushing the depth backward would have meant cutting a new slot, and it would move
  the weight toward the rear feet.
- Back-cover screws go into inserts in the frame rather than self-tapping as on the 4.3-inch slab. The frame (8.8)
  is set by a button head's counterbore with 1.3 of wall each side.
- The antenna keeps 25 mm from every screw and insert, and the back plate over it is 1.2.

## Regenerating the images

The images in `slab-7b/img/` come from [`enclosure/render_7b.py`](../enclosure/render_7b.py). It renders the print
STLs, moved back into place, with pyvista. The real board comes from Waveshare's STEP model, split into glass, LCD,
bracket and PCB.

```sh
cd enclosure
python enclosure.py out && python enclosure.py --7b
pip install pyvista pillow
curl -LO https://raw.githubusercontent.com/waveshareteam/ESP32-S3-Touch-LCD-7B/master/hardware/dimensions/ESP32-S3-Touch-LCD-7B.stp
python render_7b.py --import-step ESP32-S3-Touch-LCD-7B.stp   # once; without it, boxes stand in for the board
python render_7b.py
```

If a step's callouts change, update its numbered list here to match `CALLOUTS` in the script.
