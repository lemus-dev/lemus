# The voicing board (SERVICE)

SERVICE on the plugin bar shows the voicing board (7313604000, pcb 2291098102) from its component
side, as it lies in the case with the top panel off: the rear edge, with the jacks, at the top.
Every part the service notes' board drawing shows legibly is drawn where the drawing puts it, as
what it is:
- the resistors banded by the schematic's values;
- the capacitors as ceramic, film or electrolytic by theirs;
- glass diodes and TO-92 transistors;
- the ICs carrying their parts-list markings.

TM-1 (tempo clock) and TM-2, TM-3 (accent) turn on the board and in the drawer. Beside them in the
drawer are the resonator X2's tolerance, the LCD's TEMPO window as a reading, and the service
notes' procedure. TEMPO and ACCENT are set on the front panel, as the procedure says. The board is
single-sided, so its copper, on the other side, shows faintly through. The copper is generated
(below).

## What is where

- `docs/boards.json` holds the facts, in board millimetres, component side, with the rear edge at
  y 0 and the left end (POWER) at x 0:
  - the board's outline, including the notch at its left end;
  - the pads the drawing shows (`pads`);
  - the parts (`parts`): each part's designator, value (as the schematic prints it), kind and
    pads, pin 1 first where the drawing marks it. `by` says how the part was placed (below), and
    `unsure` marks a placement or a reading in doubt.

  It is embedded in the plugin (`lemus_tr707_panel`, `boards_json`).
- The copper is generated, not traced, because the real tracks are Roland's artwork.
  `makeCopper` (`plugin/HardwareService.cpp`) puts a land on every pad and joins each pad to its
  nearest neighbours of other parts, at most four within 16 mm. The joins form a spanning forest,
  shortest first, routed at 0/45/90 degrees in three widths, as the TR-909's SERVICE does. The
  nets are not the board's. It looks like a board's underside, nothing more.
- The colours (green mask, tinned copper) are assumed, as on the TR-909: the notes are black and
  white, and no photo of this board's component side was used.

## The drawing

Service notes p.14 (First Edition, Jul 1985), "VOICING BOARD ... view from foil side", at 600 dpi:

- **Orientation.** The board is drawn turned, with its rear edge at the page's left and POWER at
  the page's top. Seen from above with the rear at the top, the board's x is the page's y and its
  y is the page's x: a transpose, which is also the mirror from foil to component side. The rear
  jacks check it. J1 (DC IN) lands at the left end and J11 (R/MONO) at the right, as the rear
  panel has them seen from the front.
- **Scale.** The drawing is reduced to about 55 %. CN1's fourteen drawn pad rings are 32.85 px
  apart (2.54 mm), so the scale is 12.93 px/mm. A 28-pin IC's outline, 465-470 px, agrees.
- **Registration.** The scan is slightly skewed: its four corner marks make a quadrilateral, not a
  rectangle (left edge 4224 px, right 4174 px). Page px map to the board through those four
  corners, bilinearly, onto a board of 324.8 x 195.3 mm, the mean edge lengths at that scale.
- **The notch** at the left end (23.5 to 104.7 mm from the rear, 9.5 mm deep) is drawn on the page
  as the outline's step.

## Parts

The drawing gives few pads for the small parts. A resistor, capacitor or diode is printed as its
designator beside a short bar, a transistor as a half-circle, an electrolytic as a circle or a bar,
and a jack, switch or connector as an outline. The big rings are mostly jumper-wire lands. So each
part was placed by what the drawing does show, and `by` records which:

| `by` | Placed from | Pads |
|---|---|---|
| `outline` | an IC's outline and its printed pin numbers; pin 1 from the notch | the type's count and row spacing (data sheets), 2.54 mm pitch, along the outline |
| `bar` | the printed bar; a diode's cathode where the symbol shows it | the bar's middle, the leads a standard span apart |
| `to92` | the half-circle; its flat side | three leads 2.54 mm apart along the flat |
| `box` | a jack's, connector's, array's or switch's outline | a connector's or array's along its length at 2.54 mm; a jack's at its far end |
| `trim` | the trimmer's centre | three, as a 10 mm trimmer's |
| `pads` | the drawn pad rings (CN1, F2, J1, D1, R49) | as drawn; CN1 two rows of 14 |
| `at` | the designator alone, no mark beside it | at the designator's centre, along its text |

The drawing was read tile by tile in three passes, recorded in the private work folder
(`private/tr707/tools/boards/`: `make_boards.py`, its readings and corrections). The passes were:
1. the designators and the ICs' outlines;
2. each small part's printed mark;
3. a search for the parts still missing, by the schematic's circuit groups.

Where a reading changed, the later one is kept, for example D15/D16 (first read D5/D6) and CN2's
"tall box" (its pins 23-31 printed at its ends). The values come from the circuit diagram
(p.12-13). An electrolytic printed without its µ ("470/16") is read in µF. IC3's type (4584),
which the diagram leaves out, is from the circuit notes.

**314 of the diagram's 380 parts are placed**, 95 of them marked `unsure`, either because the mark
could belong to a neighbour or because a digit is unclear. 10 more are named on the board drawing
but have no value the diagram's print gives legibly: R4, R5, R69, R70, R95, R129, R145, R150, R151
and C41. They are drawn plain, without colour bands, rather than with bands they may not have.
The other 66 aren't drawn:
- **Not on this side.** IC5, the CPU (HD6303XF), and IC30, the gate array (RD63H114FF), are flat
  packs soldered on the foil side, as the parts list's F suffix and the drawing's fanned-in tracks
  show. From the component side nothing of them shows.
- **IC26's label** is printed, but no outline was found under it. The flat-cable land F1 wasn't
  found either.
- **Unreadable on the scan:**
  - the hatched copper around the power supply: C3, C6, C8, C9, C95, C98-C100, D2, R2, R3;
  - the tape interface at the rear edge: IC17, R43, R46, R50-R54, R162, R163, C36, C37;
  - the cymbal filters: R58-R61, R63, R64, C34, C35;
  - the hat VCA: IC42, Q31, R120, R121, R124, R126, R127, C70-C72;
  - the output and supply filters: R113, R114, R119, R131, R133, R135, R149, C65, C73;
  - the DAC: R147, R148, R152-R154;
  - and C23, C29, C30, C32, J7, R87 and the crystal X1, under the ground hatching.

  A scan at higher resolution, or a photo of a real board, would settle them.

The parts placed by `at` sit where their designator is printed. On this drawing that is usually
on or beside the part, so they may be a few millimetres off.
