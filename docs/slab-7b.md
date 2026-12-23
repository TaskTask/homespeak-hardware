# 7-inch slab (Waveshare ESP32-S3-Touch-LCD-7B)

Status: redesigned to the measured board with the **glass flush with the front** (2026-12-18), not yet printed. Ryan
measured the board ([slab-7b-measure.md](slab-7b-measure.md)); the rest of its sizes are Waveshare's outline drawing
and STEP model (see "Measured, and still from the drawing"). CAD is in `enclosure/slab7.py` (board sizes in
`enclosure/board7b.py`); the checks are in `enclosure/tests/test_slab7.py` and run with `python enclosure.py --check`.

A screen enclosure (the "slab") for the Waveshare ESP32-S3-Touch-LCD-7B, touch version, on the **unchanged plinth**.
The 4.3-inch slab (`slab.py`) is untouched and still builds; the plinth fits either slab.

![The 7-inch slab on the plinth](slab-7b/img/hero.png)

![From behind: six screws, four backup holes, a solid back cover, the plinth's rear USB-C](slab-7b/img/back_view.png)

**2** printed parts (+ a fit-check frame, a fit ring and a joint test) · **8** M3 heat-set inserts · **6** M3 × 16 + **2** M3 × 12 button heads ·
**4** VHB pads · 4 more M3 × 16 only as a backup

| | 4.3-inch slab | 7-inch slab |
|---|---|---|
| Outside | 150.7 × 90.4 × 14.9 | 211.1 × 128.8 × 25.0 (131.8 tall with the foot) |
| Glass | behind a 0.8 lip | flush with the front, 0.65 gap at the sides, 0.45 at top and bottom |
| Frame round the glass | | 8.4 of bezel + the 0.65 gap at the sides, 8.6 + 0.45 at top and bottom |
| Mass with the board (estimate) | 72 g | about 365 g |

## Flush glass: how it's held

![Section through the right-hand top VHB pad and backup standoff](slab-7b/img/ledge.png)

*Section through the right-hand top pad and backup standoff, seen from below (front at the bottom).*

1. Bezel frame, 8.4 wide at the sides, 8.6 at top and bottom.
2. Cover glass, 1.12 thick, its front level with the bezel's front face. 0.65 of gap at its left and right edges, 0.45
   at top and bottom.
3. VHB pad, 0.5 thick, between the glass's overhang and the ledge.
4. Ledge. The pocket in front of it is 1.62 deep (glass + tape); the ledge runs solid back to the joint.
5. The LCD's bracket, with one of its four M3 points.
6. Backup standoff on the back cover, with its M3 × 16 (only if the tape ever lets go).
7. Back cover.

The touch glass is bonded to the LCD and is the board's only outside edge. It overhangs the LCD's bracket by 11.7
(L, the header side seen from the back), 15.3 (R), 8.3 (T, the antenna side) and 4.9 (B, the flex side). The bezel has a
pocket the glass's outline plus 0.65 a side on the long axis and 0.45 on the short (194.26 × 111.58 for the
192.96 × 110.68 glass), with R8.33 corners round the glass's R7.88, and behind it a ledge under that
overhang: 10.7 / 14.3 / 6.9 / 3.6 wide (2.1 at the flex cables, which wrap round the bracket's bottom edge and get a
notch; 3.0 at the antenna). The 7B goes in **from the front**, glass up: the bracket and the PCB pass through the
ledge's opening (1.0 round the bracket) and the glass lands on four VHB pads on the side ledges, which hold it.

### Clearance round the board (2026-12-21)

Ryan's first bezel print (16bf3ef) was very tight round the bracket, on BOOT / RESET and at the ESP32 module's antenna
end. Against Waveshare's STEP, the bezel's wall round the opening was:

| Where | First print | Now |
|---|---|---|
| Bracket's top edge (the STEP's bracket is 0.4 taller than the T measurement) | 0.10 | 1.0 |
| BOOT / RESET (edge-actuated: the plungers point up out of the PCB's top edge) | **0.35 into the wall** | 1.0 |
| UART switch lever | **0.20 into the wall** | 1.15 |
| ESP32 module, antenna end | 0.24 | 5.0 up, 4.0 each side, the bezel's full depth |

The opening is now the outermost of the measured bracket, the STEP's bracket and the STEP's LCD (which stands 0.6
below the bracket's bottom edge) plus 1.0 a side; a relief over the switch and the two buttons stands 1.0 clear of
their tops; and over the module there is no plastic within 5 mm of the antenna's end or 4 mm of its sides, front to
back (`board7b.BACK_X` / `BACK_Y` / `TOP_PARTS`, `slab7.top_reliefs`). The buttons get room only: there are still no
holes for them. Sections, first print above and now below:

![Sections through the bezel's wall at the bracket, the buttons and the antenna, before and after](slab-7b/img/fit_areas.png)

The backup: the back cover has four standoffs on the bracket's four M3 points that stop 0.3 short of them, so they do
nothing while the tape holds. If it ever lets go, four M3 × 16 button heads through the back go into those points
and pull the glass back onto the ledge. Snug, no more: the tab is thin sheet metal. Screws alone, with no tape, leave
the glass 0.5 below the face unless 0.5 mm non-stick pads go on the ledge instead. The nearest of them is about 11 mm
from the ESP32's antenna; they're the board's own mounting points, and they're empty unless needed.

The standoffs are braced (2026-12-22). On Ryan's first back they popped off: the button head's counterbore goes right
through the 2 mm plate, so each 7 mm standoff hung on a ring only 0.4 wide (about 7 mm² of joint). Each one is now
10.5 across (3.55 of wall round the M3 hole), flares to 20 across where it meets the plate (45°, 4.75 deep), and has
four 2 mm ribs reaching 12 out on the plate and 9 up the standoff: about 250 to 310 mm² of joint each. The flares and
ribs stop 1 mm short of the board, its leads, the flex and the antenna window, which trims them on the board's side.
The screw is unchanged (its head bears on the standoff's end, and tightening it only presses the standoff onto the
bracket), and so are the outside, the lap joint, the cable channel and the antenna window: the change only adds
plastic inside the cover. `nightstand_7b_back.3mf` carries the print settings (PETG, back face down, 5 mm brim).

Only the bezel's wall, level with it, guards the glass's edge. Knocks on the corner land on the bezel first (it
stands 0 to 0.1 proud of the glass with print tolerance), but the glass's edge is exposed to anything sliding across
the face.

## How the bezel and back cover join

The 4.3-inch slab's lap joint (2026-12-22): the bezel's outer 1.2 of wall carries on 2.0 past the split as a lip, and
the back cover's wall steps in 1.5 (the lip plus 0.3, slab.py's 0.2 plus 0.1 for PETG) for 2.1 under it. Edgewise
the two can't slide apart; the six screws pull the inner faces together at the split, and the lip's end stops 0.1 short
of the back cover's shoulder so it never takes the screws' load. The seam is a 0.5 V groove, as on the 4.3-inch slab.
Neither part has an overhang: the bezel prints face down with the lip on top, the back cover back face down with its
step on top. The cable channel runs out through the lip at the bottom; there are no other openings. The six cover
screws and the four backup screws are unchanged and reached from the back as before.

![Section through the lap joint at a side screw](slab-7b/img/seam.png)

1. The bezel's lip, 1.2 thick.
2. The back cover's stepped wall, 0.3 inside the lip.
3. The V groove at the seam.
4. The split: the faces the screws pull together.
5. M3 heat-set insert in the bezel.
6. M3 × 16 button head from the back.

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
2. **Step.** The 7B needs a deeper slab (25.0). The back face stays where the 4.3-inch slab's was, so the extra 10.1
   goes forward. Forward of the old front face, the bottom steps up 3.0 mm and clears the plinth top by 0.6.
3. **Tongue.** The same tongue as the 4.3-inch back cover: same size and place, same two M3 inserts, same cable
   channel. A check compares the two solids below the slab and finds them identical. It goes into the plinth's slot
   and takes the two M3 × 12 screws from below, as before.
4. **Cables.** They come down the same channel and the plinth's passage as before (see "Cables").

The plinth is 108 wide against the slab's 211, so the slab overhangs it by 51.5 a side (it was 21.3).

## Stability

The checks use the same method as `tests/test_assembly.py`: PETG and PLA at about 40 % effective density, steel shot
at 50 % packing in both ballast pockets, and the 7B at an estimated 230 g (not weighed) with its centre 8 mm behind the
glass. The pivot is the rear feet's back edge, and the push is backward on the slab's front face.

| | 4.3-inch slab | 7-inch slab |
|---|---|---|
| Total mass, ballasted | 453 g | 744 g |
| Centre of mass, Y (rear pivot at 52) | 15.6 | 11.3 |
| Restoring moment about the rear feet | 162 N·mm | 297 N·mm |
| Largest tap at the picture's centre (75 / 96 mm up) | 2.14 N | **3.11 N** |
| Largest tap at the top edge (113 / 155 mm up) | 1.43 N | **1.91 N** |
| Without any ballast, at the centre | 0.92 N | 2.14 N |

The flush-glass bezel is heavier than the lipped one (its ledge runs solid to the joint), which helps. If the board
weighs 180 g it still takes 2.86 N at the centre (the check is for 2 N). Fill the ballast pockets anyway.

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

| File | Bed face | Size | Filament, time (A1 0.4 + AMS Lite, ELEGOO PETG Rapid; 2026-12-22) |
|---|---|---|---|
| `nightstand_7b_jointtest.stl` | Bezel corner front side down, back-cover corner back face down | 88.0 × 40.0 × 16.2, two pieces | 11.6 g, 39 min |
| `nightstand_7b_fitring.stl` | Back side down (ledge side up) | 172.8 × 110.3 × 13.4 | 19.3 g, 36 min |
| `nightstand_7b_fitcheck.stl` | **Front down**, smooth PEI, PLA interface under the ledge | 199.5 × 122.2 × 2.6 | 15.0 g PETG + 3.1 g PLA (purge and prime tower included), 46 min |
| `nightstand_7b_bezel.stl` | **Front down**, smooth PEI, PLA interface under the ledge | 211.1 × 131.8 × 17.0 | 73.4 g PETG + 3.0 g PLA (purge and prime tower included), 3 h 20 min |
| `nightstand_7b_back.stl` / `.3mf` | Back face down, High Temp (smooth PEI) plate, 5 mm brim, no supports | 211.1 × 141.8 × 16.2, tongue and standoffs included | 91.1 g, 3 h 19 min |
| `nightstand_plinth.stl`, `nightstand_plinth_base.stl` | | Unchanged: the 4.3-inch slab's plinth, same files | |

Print settings (all parts): PETG, 0.2 mm layers, 3 walls, 20 % gyroid infill, 5 top / 4 bottom layers, **no
ironing**. The back cover, the fit ring and the joint test need no supports; the back cover gets a 5 mm brim.

### The bezel: face down on the smooth plate, PLA under the ledge (2026-12-22)

Ironing the face-up bezel's front didn't come out well, so the bezel now prints **front face down on the smooth PEI
plate**: the front is the plate's finish. Face down, the one overhang is the glass ledge: it sits 1.62 above the bed
over the glass pocket and is held only at its outer edge, so neither a chamfer (it would fill the pocket the glass goes
in) nor a bridge (its inner edge is open) can carry it. It prints on a support whose top layers are **PLA** (AMS slot 2):
PETG doesn't bond to PLA, so with no gap the ledge's face comes out flat and the support peels off clean. The ledge's
face is where the VHB tape goes. The fit-check frame prints the same way, so it is a 50-minute test of the whole method.

![The top PLA interface layer under the ledge: red, PLA; grey, the bezel](slab-7b/img/bezel_interface_layer.png)

| Setting (OrcaSlicer / Bambu Studio) | Value |
|---|---|
| Plate | Smooth PEI (Bambu: "Smooth PEI Plate / High Temp Plate"), **thin even glue** (see below) |
| Filaments | Slot 1 PETG (the bezel), slot 2 PLA (any colour; the same colour as the PETG saves flush) |
| Supports | On, Normal (auto), **on build plate only**, threshold 30° |
| Support / raft base | Filament 1 (PETG): the base is in the pocket and touches only the plate |
| Support / raft interface | Filament 2 (PLA), 2 top interface layers, 0 bottom, interface spacing 0, rectilinear |
| Top Z distance | **0** (the PLA touches the ledge) |
| Support/object XY distance | 0.3 |
| Detect overhang walls | **Off** (see the first print, below) |
| Infill/wall overlap, top/bottom infill/wall overlap | 30 % |
| Seam | Back, scarf seams on all loops, wipe on loops, staggered inner seams |
| PETG overhang fan | 30 % (filament setting) |
| PETG minimal purge on the prime tower | 40 mm³ (filament setting) |
| "Avoid interface filament for base" | On |
| Prime tower | On, 35 wide (the swaps stop at 1.8 mm, so it stays about 2 mm tall) |
| Elephant foot compensation | 0.15 (the pocket's front edge is on the bed: without it the gap round the glass closes up there) |
| Brim | None |

- Filament swaps: the PLA is on two layers (1.4 and 1.6 mm), so three swaps on the AMS Lite, each flushing about
  160 mm³ (0.2 g) with the 200 mm³ flush volume set in the project (Bambu Studio resets it from the AMS colours). The
  prime tower is 35 wide and stops at the last swap, about 2 mm tall. All of it is in the grams above; the swaps add
  about 5 minutes.
- **Mixed temperatures:** PETG prints at 255 and PLA at 220, and both slicers refuse the pair until you allow it
  (Bambu Studio: Preferences, "Remove mixed temperature restriction"; OrcaSlicer CLI `--allow-mix-temp`).
- The support peels out of the pocket by hand; the ledge's face needs no sanding. Wipe it with isopropyl before the
  tape, as before.
- `nightstand_7b_bezel.3mf` and `nightstand_7b_fitcheck.3mf` (in home-docs and the family share) carry all of this,
  PETG in slot 1 (black) and PLA in slot 2 (white). `enclosure/project_3mf_7b.py` writes them from the settings in
  `enclosure/slicer/`: OrcaSlicer 2.4.2's CLI leaves most per-filament arrays (`filament_colour` among them) one entry
  long, so a slicer opening its 3MF shows one material and drops the PLA (2026-12-22, Ryan's first try). The script
  pads every per-filament array to two and reads the file back to check. The times and grams above are the CLI's slice
  of those 3MFs.

#### The first face-down print (2026-12-22)

Ryan's first face-down bezel (from d0995b7) had three faults. Each is fixed in the model or the 3MF:

1. **The glass was a little tight both ways**, by under a millimetre on the long axis. The pocket is now 0.8 longer
   (0.65 a side, was 0.25) and 0.4 taller (0.45 a side), 194.26 × 111.58 with R8.33 corners. Only the pocket moved:
   the frame is 0.4 thinner at the sides and 0.2 at top and bottom.
2. **The PETG above the PLA didn't fuse at the ledge's inner edge.** In the old slice the first PETG layer over the PLA
   (1.8 mm) printed that edge as an "overhang wall", at 90 % fan and before the infill, so its loop lay loose on the
   PLA, curled and didn't weld to the ledge's infill (the twisted seam with a gap along each side in Ryan's photo).
   Overhang-wall detection is now off, so that loop prints as a normal wall at the normal 30 % fan, PETG's overhang
   fan is 30 % anyway, and the infill now overlaps the walls by 30 % (was 15 %) so it welds to them. The PLA still
   runs to the ledge's inner edge, as it must to hold it up; the XY gap between the support and the walls is 0.3
   (was 0.5).
3. **Underextrusion and blobs at the top-left corner.** Both of the slice's seams sat in corners, and after each swap
   back from PLA the PETG restarted at a corner of the pocket with little purge. The seams now go to the back edge
   with scarf joins and a wipe, and PETG purges at least 40 mm³ on the prime tower after a swap (was 15). The model
   doesn't change there: the frame there is 8.4 wide and the corner is a smooth R8.33.

Cosmetic risks of the smooth plate, and what to do:

- **PETG grips smooth PEI hard** and can pull flakes out of it, which marks both. Use a thin, even coat of glue (Bambu
  liquid glue, or a glue stick spread level with a damp cloth); a blotchy coat shows as matte patches on the face. Let
  the plate cool to room temperature before flexing the part off. Wash the front in warm soapy water to take the glue
  off.
- **The face shows the plate.** Scratches, dents and fingerprints on the plate print as glossy or matte marks. Wash the
  plate with dish soap first, look at it in raking light, and move the part (or turn the plate round) to put the 211 ×
  132 face on an unmarked area.
- **The first layer is the face.** Calibrate the Z offset first; set the first layer slow (about 30 mm/s) and its
  bottom surface pattern to monotonic line, so the lines run one way.
- **Elephant's foot.** The front's outer edge is already a 3 mm round that turns into a 45° chamfer where it meets the
  bed (`slab._soft_edge`), so any squish there hides in the chamfer. The glass pocket's front edge is square, so set
  elephant foot compensation 0.15 rather than chamfer it: a chamfer there would widen the dark gap round the glass.
  If the fit check's pocket is still tight at the front edge, go to 0.2.
- If the smooth face still isn't good enough, the textured PEI plate takes the same settings with no glue and gives an
  even texture.

### Fit check first

The glass's width (192.96) and corner radius (R7.88) are the drawing's, not measured, so print
`nightstand_7b_fitcheck.stl` before the bezel: the bezel's front cut down to the pocket and 1 mm of ledge, with a tab on
the top (antenna) edge.

![The fit-check frame, shown front up (it prints front down, like the bezel), the tab on the top edge](slab-7b/img/fitcheck.png)

1. Pocket, the glass's outline + 0.65 a side on the long axis, + 0.45 on the short, R8.33 corners.
2. Ledge, 1.62 below the front (glass 1.12 + tape 0.5).
3. Tab: the glass's top (antenna) edge goes this side.
4. Flex notch at the bottom.

Set the frame on something that lets the PCB hang below it (two books, or a box's open top), then lower the 7B in glass
up. Check:

- It drops in with no force, and the gap is even all round, the corners included. Tight on one side: tell us which.
  A gap that looks too wide anywhere (it is meant to be 0.65 at the sides, 0.45 at top and bottom): tell us where.
- Put the four VHB pads on the ledge with their liners still on (or 0.5 of anything): a straightedge across the glass
  and the frame should rock on neither.

### Fit ring (2026-12-21)

`nightstand_7b_fitring.stl` checks the clearance round the board's back before the whole bezel: the bezel's wall round
the ledge's opening, its full depth (13.4), 2.4 wide, with the button relief, the antenna keep-out and the flex notch.
It prints back side down, with the face that sits on the glass on top.

![The fit ring as printed](slab-7b/img/fitring.png)

1. The wall round the bracket, 1.0 clear of it.
2. Relief over the UART switch, BOOT and RESET.
3. Antenna keep-out over the ESP32 module.
4. Flex notch.

Lay the 7B glass down on a towel and lower the ring over its back, the relief (2) and the keep-out (3) over the
PCB's top edge, until it sits on the glass. Check:

- It goes down with no force and touches neither the bracket, nor the switch, BOOT or RESET, nor the module.
- It doesn't rock on the glass.
- Look along the gap: it should be about 1 mm all round the bracket. Tight anywhere: tell us where.

### Joint test (2026-12-22)

The bezel and back cover now lock together with the 4.3-inch slab's lap joint (see "How the bezel and back cover
join" below). `nightstand_7b_jointtest.stl` is one corner of each, 40 along both edges, with the side screw's insert:
the bezel's corner (front side down, 11.5 tall, its lip on top) and the back cover's (back face down, 10.0 tall). Press
an insert into the bezel piece, then push the two together: the lip should slide over the back cover's step by hand
with no rocking. Put in an M3 × 16 and tighten it: the faces should close with an even V groove round the corner.
Tight: tell us, and we open LIP_CLR from 0.3. Loose enough to rock: 0.2.

## Hardware

| Qty | Part | Goes |
|---|---|---|
| 6 | M3 heat-set insert, 5 mm OD × 6 mm | Bezel frame: one each side top and bottom, one top centre, one bottom centre |
| 2 | M3 heat-set insert, 5 mm OD × 6 mm | Tongue's bottom face (as on the 4.3-inch back cover) |
| 6 | M3 × 16 button head (ISO 7380) | Back cover → bezel inserts, heads in counterbores in the back face |
| 2 | M3 × 12 button head | Plinth → tongue, from inside the plinth (the plinth's existing screws) |
| 4 | VHB tape pad, 0.5 mm clear acrylic (3M 4905 or equivalent), 20 × 6 mm | On the side ledges, two each side |
| (4) | M3 × 16 button head | Backup only: through the back cover's standoffs into the bracket's M3 points |

The screw lengths: the M3 × 16 head sits 2.0 into the back face, the screw passes 8 mm of back cover and the whole
insert, and its tip stops 1.0 short of the end of the tip relief. Don't go longer. A backup M3 × 16 sits on its
standoff and goes 1.5 into the bracket's M3 point, 1.0 short of the plate behind it. The insert holes follow
`hardware.py` (4.6 × 6.5 for a 5 × 6 insert).

## Electronics and cables

| Part | Notes |
|---|---|
| Waveshare ESP32-S3-Touch-LCD-7B (touch) | Seen from the back: the PH2.0 header row on the left edge, the USB-C pair on the right, the ESP32 module and its antenna top right. |
| Power lead: rear USB-C socket → **J9 POWER** | 2 × about 26 AWG silicone, PH2.0 2-pin plug. VBUS → J9 5V, GND → J9 GND (silkscreen GND / 5V). The rear socket and its wiring in the plinth are as before. |
| Light sensor lead: VEML7700 → **H1 I2C** | Re-terminate the existing pigtail with a PH2.0 4-pin plug: the Sunton's JST-SH won't fit. H1's silkscreen order is 3V3, GND, SDA, SCL; the wire-by-wire table is in [boards.md](boards.md#light-sensor-veml7700-wiring). |

Both headers are vertical, so the plugs go in from the back and the wires leave backward. That, not the board,
sets the slab's depth (see "Depth"). Bend the wires over toward the left edge of the PCB right at the plug.

No USB opening (Ryan, 2026-12-20): the back cover is solid behind the board's USB-C pair. All power comes from the
plinth's rear USB-C, up the cable channel to J9 POWER, and updates go over Wi-Fi. If the board ever needs USB
(flashing a board that won't boot, or logs), take the back cover off and plug into **UART1** (the lower USB-C on the
right edge, seen from the back), not the "USB" port, while J9 is powered (see
[boards.md](boards.md#power-5-v-from-the-plinth)). The board's UART selection switch matters only then: UART1 reaches
the ESP32 only with it on UART1 ([boards.md](boards.md#usb-ports-flashing-and-logs)). The rule for every enclosure is
in [parts-family.md](parts-family.md#enclosure-design-rules).

## Parts diagram

![Exploded: every part in the slab](slab-7b/img/parts.png)

1. Bezel.
2. Six M3 heat-set inserts in the bezel frame.
3. Four VHB pads on the ledge.
4. The 7B (glass, LCD, bracket and PCB).
5. Power lead in J9 POWER (red).
6. Light sensor lead in H1 I2C (yellow).
7. Back cover with the tongue and the backup standoffs.
8. Two M3 heat-set inserts in the tongue's bottom face.
9. Six M3 × 16 button heads.
10. Four M3 × 16 backup screws (only if needed).

## Steps

### 1. Inserts into the bezel

![Bezel from behind, with its inserts](slab-7b/img/step1.png)

*Bezel, face down, seen from behind.*

1. Six M3 inserts into the holes in the frame's back face, flush. Press slowly and square, about 230–245 °C for PETG,
   and stop when the insert is flush.
2. The ledge, seen from behind: it runs solid back to this face. The glass sits on its front side.
3. Flex notch: the board's flex cables pass here.
4. Cable notch in the bottom wall, open toward the back. The leads lay into it.
5. Foot, along the bottom edge.

Press the two tongue inserts (step 4) while the iron is hot.

### 2. Tape, then the 7B in from the front

![From the front: the VHB pads on the ledge, the 7B going in glass up](slab-7b/img/step2.png)

*Bezel face up, seen from the front.*

Plug the power lead into **J9 POWER** (the top header of the row) and the sensor lead into **H1 I2C** (the fifth)
first: there is no reaching them once the board is in and the back cover goes on, only from behind.

1. Four VHB pads on the side ledges, two each side, near the top and bottom. Wipe the ledge and the back of the glass's
   overhang with isopropyl first.
2. Ledge.
3. Pocket: the glass sits in it, flush with the front.
4. Flex notch: the board's bottom (flex) edge goes this side.
5. The 7B, glass up, its antenna corner top left seen from the front. Dry-fit it first with the pads' liners on: it
   should drop in and sit level. Then lift it out, peel the liners, hold it by the glass's edges and lower it straight
   in with the leads hanging through. Press round the glass's edge, over the pads, for 30 s.

VHB reaches full strength in about a day; leave it face up until then.

### 3. Leads, from behind

![The 7B in the bezel, leads to the notch](slab-7b/img/step3.png)

*Bezel face down on a towel, the 7B in it, seen from behind.*

1. The glass's back.
2. Power lead in J9 POWER.
3. Sensor lead in H1 I2C.
4. Run both leads over the PCB's left edge, down beside it, and along the bare bracket below the PCB.
5. Down into the cable notch. Keep them clear of the black flex cables in the middle.
6. ESP32 antenna. Nothing metal goes near it, and the back cover is thinned over it.
7. The bracket's M3 points, for the backup screws.

### 4. Back cover

![Back cover, outside, with its screws and the tongue inserts](slab-7b/img/step4.png)

*Back cover, outside face up.*

1. Six M3 × 16 button heads into the bezel's inserts. Start the back cover square: the bezel's lip goes over its
   stepped edge all round. Tighten them in a cross pattern until the back cover seats on the bezel all round, then
   snug.
2. Two M3 inserts in the tongue's bottom face, flush.
3. Tongue: it goes into the plinth's slot.
4. Backup screw holes (empty unless the tape lets go).

![Back cover, inside: the backup standoffs](slab-7b/img/inside.png)

*Back cover, inside.*

1. Four backup standoffs, 0.3 short of the bracket's M3 points, each with a flared base and four ribs.
2. Cable channel: lay both leads in it before the back cover goes on. It runs on down the tongue's front face.
3. Back plate thinned to 1.2 over the antenna.

### 5. Onto the plinth

As for the 4.3-inch slab ([assembly guide](assembly/README.md), step 4): feed both leads down the plinth's passage,
seat the tongue in the slot, and drive the two M3 × 12 screws from inside the plinth (base off). The power lead goes
to the rear USB-C socket (step 5 there), the sensor lead to the VEML7700 (step 6). Ballast and the base as before.

### Taking the 7B out again

Back cover off. VHB doesn't let go easily: warm the front with a hair dryer (not hot to the touch, about 60 °C), then
push evenly on the bracket from behind with both thumbs, near the pads. Clean the old tape off the ledge and the glass
and use new pads.

## Depth

From Waveshare's STEP model, and Ryan's measurement for the wires, back from the glass face:

| | mm |
|---|---|
| Glass face → LCD bracket back (= PCB front) | 8.5 |
| PCB back | 10.1 |
| Tallest parts on the PCB except the headers (USB-C, buttons, ESP32 module) | 13.7 |
| PH2.0 header tops | 18.4 |
| Top of the wires, leads plugged in and bent tight (**measured**; `board7b.DEPTH`) | **22.5** |

Add 0.5 of clearance and a 2 mm back plate, and the slab is 25.0 thick (27.2 with the lip and the 23.9 estimate).
Without the vertical headers' plugs it would be about 15.

## Measured, and still from the drawing

Ryan measured on 2026-12-18 ([slab-7b-measure.md](slab-7b-measure.md)):

| | Measured | The drawing / STEP | In `board7b.py` |
|---|---|---|---|
| A: depth with the leads plugged in | 22.5 | 23.9 (estimate) | `DEPTH` |
| B: glass thickness | 1.12 | 1.0 | `GLASS_T` |
| C: overhang L / R / T / B | 11.69 / 15.31 / 8.3 / 4.87 | 12.13 / 15.43 / 7.94 / 5.22 | `OVH_*` → `PANEL_X`, `PANEL_Y` |
| D: glass height | 110.68 | 110.76 | `GLASS_H` |

Still the drawing's: the glass width (192.96) and corner radius (R7.88), hence the fit check; the bracket's depth
(8.5); the M3 points (126.20 × 65.65 apart) and the PCB's M2.5 screws; the PCB, header, USB-C and module positions;
the board's mass (230 g, estimate). The black border no longer matters: nothing covers the glass.

## Assumptions and decisions

- **Flush glass, no lip** (Ryan, 2026-12-18). The glass is held by VHB pads on a ledge behind its overhang, with the
  bracket's M3 points as a screwed backup.
- **Bezel face down** (2026-12-22). Ironing the face-up bezel's front didn't come out well. Face down, the front is the
  smooth plate's finish, and the ledge prints on a PLA support interface (above).
- **Lap joint** (Ryan, 2026-12-22): the bezel and back cover lock together as the 4.3-inch slab's do. The butt joint
  it replaces was there only so the bezel's back face could lie flat on the bed face up.
- Gap round the glass: 0.65 a side on the long axis, 0.45 on the short (Ryan's first face-down bezel, 2026-12-22,
  was a little tight both ways at 0.25). The pocket's corners are the glass's radius plus 0.45. The frame's outline,
  screws, lap joint and back cover still follow the 0.25 figure, so they are unchanged.
- The plinth is unchanged; the joint, cable path and stability checks above show it carries the 7-inch slab.
- Landscape, with the drawing's top at the top: the antenna and BOOT / RESET at the top, the LCD's flex at the
  bottom. The firmware worker's notes in [boards.md](boards.md#notes-for-the-7b-enclosure) agree.
- The extra depth goes forward and the back face stays put, so the joint, and the plinth's cut for the slab's bottom
  edge, stay exactly as they were.
- Back-cover screws go into inserts in the frame rather than self-tapping as on the 4.3-inch slab. The frame (8.8)
  is set by a button head's counterbore with 1.3 of wall each side.
- No USB, power or service opening in the back cover (Ryan, 2026-12-20; it had one behind UART1 for a right-angle
  USB-C cable until then). Power comes up the cable channel to J9, updates over Wi-Fi, USB with the cover off.
- The antenna keeps 25 mm from every screw and insert, and the back plate over it is 1.2. The backup standoffs are the
  exception (about 11 mm, the board's own mounting points, empty unless needed).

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
