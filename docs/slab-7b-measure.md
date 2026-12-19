# 7B slab: measure the board (one page)

For the 7-inch slab ([slab-7b.md](slab-7b.md)). Printable copy: [slab-7b/slab-7b-measure.pdf](slab-7b/slab-7b-measure.pdf).
Write the numbers in the **Measured** column and leave **Fits?** blank: we fill that in, and change
`enclosure/board7b.py` only after your numbers are in. Millimetres; calipers for anything under 20, a ruler for the rest.
Lay the board glass-down on a towel to measure the back. L / R / T / B are the glass edges **seen from the back**:
L = header edge, R = USB-C edge, T = antenna edge, B = flex edge.

![Back view and side sketch with the measurement tags](slab-7b/measure-sketch.svg)

| # | Tag | What, and from where | Model | Fits if | Measured | Fits? |
|---|---|---|---|---|---|---|
| 1 | A | **Depth with leads**: bench → top of the highest wire, J9 + H1 leads plugged in, wires bent flat toward L | 23.9 | ≤ 24.4 (under 22: slab can get thinner) | | |
| 2 | A2 | Bench → top of the J9 header, no plug | 18.4 | 17.9–18.9 | | |
| 3 | M | Bench → back of the metal bracket, at its edge | 8.5 | 8.0–9.5 | | |
| 4 | B | Glass thickness, on the side overhang (glass only) | 1.0 | 0.7–1.3 | | |
| 5 | | Foam tape thickness (your roll) | 1.0 | 0.8–1.3, and B + foam 1.7–2.3 | | |
| 6 | D | Glass width × height | 192.96 × 110.76 | 192.2–193.4 × 110.0–111.2 | | |
| 7 | | Glass corner radius (rough is fine) | R7.9 | any | | |
| 8 | C | Overhang, glass edge → bracket edge: L / R | 12.1 / 15.4 | L ≥ 11.2, R ≥ 14.5 | | |
| 9 | C | Overhang: T / B | 7.9 / 5.2 | each ± 1.5 | | |
| 10 | E | From the **front**, glass edge → picture area: L / R / T / B | 19.04 / 19.04 / 11.00 / 13.04 | each ± 0.2 | | |
| 11 | F | Board mass, no leads (kitchen scale) | 230 g | ≥ 180 g | | |
| 12 | G1 | UART1 USB-C (the lower one), port centre ← B | 51.8 | 50.3–53.3 | | |
| 13 | G2 | PCB right edge ← R | 41.4 | ≥ 40.9 | | |
| 14 | P | J9 POWER header centre ← T | 34.4 | ± 3 | | |
| 15 | S | H1 I2C header centre ← T | 63.0 | ± 3 | | |
| 16 | I1 / I2 | ESP32 module: right edge ← R / antenna top ← T | 43.8 / 8.1 | each ± 3 | | |
| 17 | K1 / K2 | Panel's 4 M3 holes, centre to centre: across / up | 126.20 / 65.65 | record only | | |
| 18 | K3 | Top-left M3 hole centre ← L / ← T | 31.9 / 21.6 | record only | | |
| 19 | | M3 boss height above the bracket back | not modelled | ≤ 12 | | |
| 20 | L1 / L2 | PCB's 4 M2.5 holes, centre to centre: across / up | 58.00 / 49.00 | record only | | |
| 21 | | Heat-set insert OD × length (your bag) | 5.0 × 6.0 | OD 4.9–5.2, length ≤ 6.5 | | |

Row 1 is the one that matters: the bezel's front moves with it. Rows 8 and 4–5 decide whether the clamp fingers work.
Row 10 is cosmetic (outside ± 0.2 a thin black edge shows); it is easiest with the screen lit. Centre to centre = one
hole's near edge to the other's far edge. The M3 and M2.5 holes aren't used (the glass is clamped, nothing screws into
the board); they are for the record.

## Cables to make

- **Power lead, rear USB-C socket → J9 POWER:** 2 × 26 AWG silicone, about 30 cm (spare coils in the plinth's slack
  bay), PH2.0 2-pin plug. VBUS → 5V, GND → GND by the silkscreen; check with a meter before plugging in.
- **Light sensor lead, VEML7700 → H1 I2C:** cut the JST-SH plug off the existing pigtail, fit a PH2.0 4-pin plug in
  H1's order 3V3, GND, SDA, SCL ([boards.md](boards.md#light-sensor-veml7700-wiring)). It needs about 30 cm; splice
  if the pigtail is short.
- Pre-crimped PH2.0 2-pin and 4-pin pigtails save crimping: solder and heat-shrink them on instead.

## Parts to gather

8 × M3 heat-set inserts, 5 mm OD × 6 mm · 6 × M3 × 16 button head (ISO 7380) · 2 × M3 × 12 button head (the plinth's,
reused) · 4 × foam pads, 1 mm closed-cell EVA tape, 12 × 10 mm · PH2.0 2-pin and 4-pin plugs (or pigtails) · 26 AWG
silicone wire, red / black · a right-angle USB-C cable (for UART1 logs, either hand) · PETG (about 230 g for both slab
parts) and glue stick or a brim · steel shot for the ballast pockets, as before.

## Test print first?

Yes, but not the whole bezel. In the slicer, cut the bezel STL 4 mm above the bed (its front face) and print just that
slice: the front lip, the opening and the glass pocket. About 30 g of PETG and 1 to 1½ hours. Drop the 7B in glass
down and check that the glass fits the pocket all round, lies flat on the lip, and that no black border shows in the
opening (rows 6, 7, 10). The full bezel is about 100 g and 4 to 6 hours, and its depth depends on row 1, so print it
only once the numbers are in and the model is updated.

## Results (2026-12-18)

A 22.5 (wires bent tight), B 1.12, C L 11.69 / R 15.31 / T 8.3 / B 4.87, D height 110.68. Ryan also decided the glass
sits flush with the front, so E (the black border) no longer matters. The rest stays at the drawing's values; the slab
is redesigned to these numbers in [slab-7b.md](slab-7b.md).

<sub>Regenerate the sketch, the HTML and the PDF (from the repo root): `python3 docs/slab-7b/measure_sketch.py
docs/slab-7b/measure-sketch.svg && python3 docs/slab-7b/measure_html.py .`, then print
`docs/slab-7b/slab-7b-measure.html` to PDF (headless Chrome: `--headless --no-pdf-header-footer --print-to-pdf=...`).</sub>
