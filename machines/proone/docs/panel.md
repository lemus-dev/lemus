# Sequential Circuits Pro-One: top-panel layout spec

This spec is for drawing the Pro-One's top panel in the plug-in's hardware view. The machine-readable
version is `docs/panel.json` (243 top-view elements in mm, plus the front face and the rear panel). This
document says how it was measured and adds what the JSON cannot say well: materials, 3-D shapes, fonts
and what is still uncertain.

Target: Rev 1.2 (TM100A, 12/81: SD121 rev B, SD112 rev D), 1981-84 production. Every unit
photographed has the same panel print; the revisions differ inside and on the back (fuseholder).

## 1. Sources and method

Photos are reference only and live in `private/proone/docs/photos/` (list, licences and SHA1 in its
`sources.md`).

- **Master photo:** `commons/Sequential_Circuits_Pro-One.jpg` (Rob Kam, CC BY 4.0, 5145 x 3260). A
  near-straight top view of the whole unit, about 7.6 px/mm on the panel.
- **Scale reference: the PCB artwork.** The pots, the two octave switches and the slide switches solder
  to the main board, so their centres are the knob and switch centres.
  - Source: the Rev 1.2 board artwork in TM100A pp. 38-39 (`manuals/tm100a/pages/p38-38.png`,
    `p39-39.png`).
  - Scale: the 0.1 in IC pin pitch (5.76-5.81 px/mm) and the pot pitch, which is exactly 1.5 in across
    the filter and mixer rows (5.777 px/mm in x). Pot rows are 2.25 in apart (5.785 px/mm in y).
  - The two half-pages register to each other with 0.1 px rms (nine shared pots).
  - Sub-pixel pot centres come from circle fits to the drawn pot outlines.
- **Photo to panel:**
  1. The 11 tick marks round each dial were found in the photo and intersected to give 26 dial
     centres.
  2. A homography maps those centres onto the PCB pot centres, with 0.35 mm rms and a 0.37 mm
     leave-one-out mean.
  3. Full-length ticks come out round in the mapped frame (y/x = 1.001), which checks the PCB's
     y-scale.
  4. The frame was turned 0.095 deg so that the pot rows are level, then moved to the panel origin.
- **Measuring:** the photo was resampled to 10 px/mm in that frame and measured with Python,
  OpenCV and SciPy:
  - print mask and connected components for legends, glyphs and rules;
  - line fits for box edges;
  - intensity profiles for edges and stroke widths (FWHM);
  - tick statistics over all 26 dials.
- **Overlay check:** `photos/tools/panel_overlay_check.jpg` draws panel.json back on the rectified
  photo. Boxes, legends, ticks, numerals, slots, holes, LED, badge and wheel slots sit on the photo to
  about 0.3 mm. Keys are the exception (§9).
- **Cross-checks:**
  - `commons/Pro-one.jpg` (Speculos, CC BY 3.0): the overall width against the knob pitch gives 656 mm.
  - The owner's manual CM100 panel blank (PDF p. 52) has the same layout and wording.
  - Dealer photos on Reverb: rear, sides, knob set, badge set.
- **Regenerating:** `photos/tools/` holds the scripts and their outputs. `build_panel.py` writes this
  JSON and `overlay.py` draws the check.

## 2. Dimensions and frame

| | Value |
|---|---|
| **Outline** | **653 x 417 mm** (owner-measured 653 x 417 x 130 mm, ~7 kg; SCI's manuals give no dimensions) |
| Origin | Rear-left corner of the top view, at the rear end of the left cheek. **x** runs right, **y** runs towards the player. mm. |
| Normalised | `nx = x/653`, `ny = y/417` |
| Slope | The whole top slopes up towards the rear by roughly 8-10 deg (side photos). y is measured **along the surface**, as a photo square to the panel sees it. A strict plan view would be about 1 % shorter in y. |
| Height | 130 mm with the knobs. The rear face is about 112 mm. |

**Why 653 mm.** The master photo, scaled by the PCB, puts the cheek tops 665-670 mm apart. The cheek
tops stand above the panel plane, and the camera was close (about 0.9 m, from the knob-top
parallax), so they are pushed outward by about 6 mm on each side. The Speculos photo, taken from
further away, gives 656 mm. The rear photo gives cheek and rear-panel proportions that fit 653 mm
with ½-inch cheeks. The cheek and cover edges in the JSON therefore come from 653 mm, not from the
master photo.

**Design grid** (from the PCB, all within 0.2 mm):

| | Value |
|---|---|
| Knob rows | y = 53.1, 110.25, 167.35 (2.25 in apart) |
| Filter columns | x = 447.3, 485.4, 523.5, 561.6 (1.5 in) |
| Mixer columns | x = 325.2, 363.2, 401.3 (1.5 in) |
| Modulation column | x = 52.1 |
| OSC freq / LFO column | x = 147.4 |
| Octave column | x = 185.4 |
| MASTER TUNE / VOLUME | x = 607.8 |

Every slide switch except the five destination switches sits on a knob row.

## 3. Physical structure (rear to front)

| Part | Where (mm) | Notes |
|---|---|---|
| Wooden end cheeks | x 0-12.7 and 640.3-653, y 0-417 | Solid wood, red-brown mahogany, ½ in thick (rear photo). Wedge-shaped in side view: the top edge follows the slope and stands a little proud of the cover. The rear ends stick out 6 mm behind the rear panel. Two screws on each outer face. |
| Cover rear flange | y 6.3-12 | Black wrinkle-paint steel top cover. Its rear edge is the top of the rear panel. |
| Panel well | x 14.5-638.5, y 12-207.5, r ≈ 9 | The cover steps down 2-3 mm into a rounded-rectangle well. In the photo the step is a dark band (rear y 12-18.5, front 203.5-207.5, sides ~2.5 mm) with a thin highlight on its lower edge. |
| Printed panel | x 17-636, y 18.5-203.5, r ≈ 7 | Smooth satin black with white screen print. It reads smoother and more even than the wrinkle finish round it. |
| Deck | y 207.5-403 | Same wrinkle-finish cover. Holds the Pro-One badge (right of centre) and, on the left (x 12.7-106), the two wheels with four screws. |
| Key well | x 106-640.3, from y 254 | The fascia lip at y 254 catches a highlight, with a shadow under it where the keys go in. Rounded top-left corner, r ≈ 4. |
| Front rail | y 403-417 | Top of the bottom pan in front of the key fronts. Its vertical face carries the Sequential Circuits badge. |

## 4. Colour palette

Render values are white-balanced suggestions; the photo values are medians from the master photo
(warm room light, slightly green camera balance).

| Key | Render hex | Photo | Use |
|---|---|---|---|
| `panel_black` | `#222324` | `#2D2F30`-`#3B3935` | Printed panel ground, satin |
| `cover_black` | `#24221F` | `#39362F`-`#5A5248` lit | Wrinkle-paint cover (flange, deck): a fine pebble texture |
| `well_black` | `#121212` | | Key well, shadowed steps |
| `case_black` | `#171716` | | Bottom pan, front rail, silhouette |
| `print_white` | `#ECEDE8` | core `#D3DDD6`, highlights `#EAF1ED` | All panel print |
| `wood` / `wood_shade` | `#6E3F2E` / `#3A2219` | `#73422F`, lit tops `#AA6E5A` | Cheeks; dark grain |
| `knob_black` | `#1B1B1D` | lit top `#31393C`-`#404246` | Knobs |
| `pointer_white` | `#E6E6E2` | | Knob pointer line |
| `cap_black` / `switch_body` / `slot_black` | `#1E1E1E` / `#3A3631` / `#0E0E0E` | | Slide switches: actuator, the body seen in the slot, the slot |
| `hole_black` | `#080808` | | Trimmer holes |
| `led_off` / `led_on` | `#8E2024` / `#FF2A20` | `#A42229` with a white specular | GATE LED; lit with a soft glow about 2x the dome |
| `key_white` / `key_black` | `#EAE9E3` / `#151515` | `#E9E8E3` / lit bevel `#353433` | Keys |
| `wheel_black` | `#141414` | | Wheels (dark translucent black) |
| `screw_silver` | `#8C8579` | `#7D725C` | Wheel-plate screws |
| `badge_silver` | `#B9B9B6` | `#AFAFAF`, lettering `#3E3636` | Nameplates. Only used for a blank plate when no artwork is supplied. |

## 5. Typography

**Typeface.** Every panel legend is a heavy, square-round grotesque of the **Eurostile** family
(Eurostile Heavy/Black, normal width), white caps:
- O, C, S and G are rounded rectangles;
- R has a straight diagonal leg;
- Q's tail drops below the baseline (FREQ, FREQUENCY, SEQ).

| Font key | Used for | Cap height | Stroke |
|---|---|---|---|
| `panel_title` | The 11 section titles (they break the box top lines), FROM / TO, and the source names FIL ENV, OSC B, LFO | 3.1 mm (FWHM) | ~0.9 mm |
| `panel_legend` | Everything else, including the dial numerals | 2.55 mm | ~0.72 mm |

All legends are centred on their control, except two groups that are left-aligned at x ≈ 93.3:
- WH / OFF / DIR beside the destination switches;
- OFF beside the SEQ and ARP 3-way switches.

**Substitute.**
- Neither font in `third_party/fonts` is close.
- Best open-licence stand-in: **Saira** (SIL OFL) ExtraBold/Black at normal width. It would need to
  be added to the repo.
- Already in the repo: **Michroma** (`machines/virusc/fonts`, OFL), a Microgramma-style face with the
  right letter shapes but far too wide and light. Use it only with a narrow horizontal scale and a
  stroke outline.
- Either way, fit each legend to its measured bbox width.

## 6. Knobs and dials

**Knobs.** All 28 knobs are the same part (dealers sell a set of 28; it is also the Prophet-600 knob):
- black plastic cylinder, slightly tapered, about 40 vertical flutes;
- flat satin top with a white pointer line from r ≈ 1.8 to the rim;
- sizes (estimates from photos): base Ø ≈ 16.5 mm, top Ø ≈ 13.5 mm, height ≈ 17 mm.

The knobs are tall. A top-down render should push the cap a little away from the view centre and
show the fluted side, as the photo does.

**Dial scale** (every pot):
- 11 ticks at -150 … +150 deg, every 30 deg (0 = 12 o'clock, clockwise positive);
- ticks run from r = 8.6 to 12.8 mm and are 0.55 mm wide;
- numerals 0 to 10 in `panel_legend`, centred at r = 15.1-16.2 mm. The radius depends on the angle:
  numerals are spaced so that their nearest edge clears the tick. Per-angle radii are in the JSON.
- MASTER TUNE reads **5 4 3 2 1 0 1 2 3 4 5**, with 0 at 12 o'clock.

**OCTAVE (A and B).**
- A 4-position rotary switch under the same knob.
- Printed ticks at about -53, -17, +22 and +56.5 deg; numerals 0, 1, 2, 3 at -52, -15.5, +21.5 and
  +54 deg. Ticks run r 8.6-12.8, like the pots.
- Detents are taken as 36 deg apart (-54, -18, +18, +54). The left half of the scale is hidden by the
  knob in the photo, so the printed angles are ±3 deg.

| Control | Centre x, y |
|---|---|
| MOD FIL ENV / OSC B / LFO AMOUNT | 52.09, 52.90 / 52.16, 110.14 / 52.15, 167.32 |
| OSC A FREQUENCY, OCTAVE, PULSE WIDTH | 147.46, 53.18 / 185.43, 52.98 / 261.49, 53.16 |
| OSC B FREQUENCY, OCTAVE, PULSE WIDTH | 147.40, 110.21 / 185.44, 110.01 / 280.43, 110.27 |
| MIXER OSC A, OSC B, NOISE/EXT | 325.16, 53.27 / 363.22, 53.16 / 401.34, 53.22 |
| FILTER CUTOFF, RESONANCE, ENV AMT, KB AMT | 447.26 / 485.35 / 523.54 / 561.55, y 52.98-53.09 |
| FILTER A D S R | 447.41 / 485.31 / 523.49 / 561.76, y 110.17-110.37 |
| GLIDE RATE | 372.63, 110.23 |
| LFO/CLOCK FREQUENCY | 147.46, 167.38 |
| AMPLIFIER A D S R | 447.39 / 485.43 / 523.61 / 561.82, y 167.32-167.44 |
| MASTER TUNE / VOLUME | 607.80, 110.15 / 607.80, 167.22 |

## 7. Slide switches (26), LED, trimmer holes

**Switch type.** All 26 are vertical slide switches with a black ribbed actuator (about 9 ribs,
visible top about 5.6 x 6.8 mm, standing about 5 mm proud) in a rectangular slot:
- 2-way slot: **7.6 x 12.5 mm**;
- 3-way slot: **7.6 x 19.0 mm**;
- actuator travel is estimated at ±2.8 mm (2-way) and ±5.7 mm (3-way).

The top position is always the upper legend, so "on" is up for the waveform switches. The owner's
manual says, for example, "when switched up, the NORMAL-REPEAT/EXT switch repeatedly gates …".

**Where the centres come from:**
- 16 from the PCB switch footprints;
- the rest from their legends, glyphs or slot, on the knob row: LFO ROUTE, OSC B saw and triangle,
  LO FREQ, KYBD, AUTO, LFO triangle, SEQ, RECORD, ARP and REPEAT/EXT.

| Switches | x | y | Positions (top to bottom) |
|---|---|---|---|
| MOD ROUTE (FIL ENV, OSC B, LFO) | 80.8 | 53.15 / 110.30 / 167.40 | WHEEL / DIRECT |
| MOD TO (OSC A FREQ, OSC A PW, OSC B FREQ, OSC B PW, FILTER) | 106.2 | 43.61, 76.95, 110.32, 143.68, 176.81 | WH / OFF / DIR |
| OSC A saw, pulse, SYNC | 214.40, 233.04, 290.14 | 53.2 | on / off; SYNC / OFF |
| OSC B saw, triangle, pulse | 214.70, 233.20, 252.10 | 110.3 | on / off |
| OSC B LO FREQ, KYBD | 309.50, 328.00 | 110.3 | LO FREQ / NORMAL; KYBD / OFF |
| GLIDE | 401.40 | 110.3 | AUTO / NORMAL |
| LFO saw, triangle, pulse | 176.12, 195.20, 214.25 | 167.4 | on / off |
| SEQUENCER bank, RECORD/PLAY | 249.50, 274.80 | 167.35 | SEQ 1 / OFF / SEQ 2; RECORD / PLAY |
| ARPEGGIATE | 312.80 | 167.35 | UP / OFF / UP/DOWN |
| MODE RETRIG, REPEAT/EXT, DRONE | 350.59, 376.15, 401.53 | 167.35 | RETRIG / NORMAL; REPEAT/EXT / NORMAL; DRONE / OFF |

**GATE LED.**
- A 5 mm (T-1¾) red diffused dome at (413.6, 167.4), under the GATE legend and right of DRONE.
- It lights while the gate is on.

**Trimmer holes.** Seven unlabelled holes, Ø 2.7 mm, give a screwdriver access to the tuning
trimmers below the panel.

| Trimmer | Position |
|---|---|
| OSC A OFFSET | 118.3, 69.7 |
| OSC A SCALE | 124.4, 94.6 |
| OSC A HI TRIM | 160.4, 76.9 |
| OSC B OFFSET | 118.9, 127.2 |
| OSC B SCALE | 124.4, 152.3 |
| OSC B HI TRIM | 160.8, 134.2 |
| -1V TRIM | 309.7, 39.1 |

How they were assigned:
- OSC A OFFSET, OSC A HI TRIM and OSC B OFFSET line up with R120, R135 and R140 on the PCB artwork.
- -1V TRIM, OSC A SCALE and OSC B SCALE match the arrows in the owner's manual fig. 4-0.
- OSC B HI TRIM is the remaining hole, by the pattern.

## 8. Printed graphics

**Boxes.** 11 rounded rectangles:
- keyline 0.75 mm, corner radius 6.7 mm at the stroke centre;
- the top line is broken by the title (`gap_top`), with about 0.6 mm clear each side of the title.

| Box | Stroke-centre rectangle [x0, y0, x1, y1] | Title gap x |
|---|---|---|
| MODULATION | [30.33, 21.88, 122.02, 198.77] | 59.7-92.7 |
| OSCILLATOR A | [126.71, 29.20, 299.01, 79.38] | 195.0-231.0 |
| MIXER | [304.56, 29.36, 421.30, 79.40] | 354.0-371.8 |
| FILTER (with both envelope rows) | [426.91, 29.72, 582.63, 136.81] | 495.9-513.3 |
| OSCILLATOR B | [126.87, 86.57, 337.18, 136.29] | 214.4-250.2 |
| GLIDE | [351.32, 86.67, 413.02, 136.36] | 375.0-389.5 |
| LFO/CLOCK | [127.17, 143.37, 221.76, 193.68] | 161.0-188.4 |
| SEQUENCER | [240.34, 143.40, 285.63, 193.71] | 247.8-277.5 |
| ARPEGGIATE | [291.14, 143.53, 331.50, 193.80] | 298.3-324.5 |
| MODE | [337.20, 143.52, 421.31, 193.99] | 371.7-386.9 |
| AMPLIFIER | [427.10, 143.90, 582.91, 194.67] | 491.3-518.6 |

MASTER TUNE and VOLUME sit outside any box. Box edges are straight and level to about 0.3 mm. A few
edges lean by up to 0.1 deg; this is in the hand-made 1981 artwork and shows on two units.

**Rules:**
- **FROM / TO rule** across MODULATION at y 29.3, x 32.9-119.05, broken by the words FROM and TO.
- **Vertical divider** at x 90.9, from that rule down to y 196.4.
- **SHAPE rules:**
  - OSC A has short dashes, so it reads "-SHAPE-";
  - OSC B and LFO/CLOCK have long rules either side of SHAPE, under the three shape switches.

**Waveform glyphs.** Above each shape switch, stroke 0.6 mm, about 5-8 x 6 mm. The polylines are in
the JSON.
- Sawtooth: a rising ramp with the vertical drop on the right ("/|").
- Triangle: "/\".
- Pulse: up, across, down, then a foot to the right ("|‾|_").

**Legends.** All 101 are in the JSON with ink bbox, cap height and alignment, word for word. A few
notes:
- "OSC A FREQ", "OSC A PW", "OSC B FREQ", "OSC B PW" and "FILTER" sit under each destination switch.
- "ENVELOPE / AMOUNT" and "KEYBOARD / AMOUNT" are two lines.
- The OCTAVE legends sit about 3.8 mm higher than the other legends on their row.
- "GATE" sits above the LED.
- In the photo, two "OFF"s beside destination switches (OSC A PW, FILTER) have their last letter half
  hidden by the switch actuator. The print is "OFF".

## 9. Wheels and keyboard

**Wheels.** PITCH (left) and MOD (right) have no printed legends; the owner's manual fig. 1-0 names
them.
- Each is a black moulded SCI wheel (the Prophet-5 rev 3 / Prophet-600 part) with a moulded grip bump,
  in an 8.6 x 62.1 mm slot in the deck.
- PITCH slot: x 47.0-55.6. MOD slot: x 82.0-90.6. Both: y 274.4-336.5.
- PITCH has a centre detent; MOD stays where it is left (down, towards the player, is no modulation).
- Wheel size is an estimate: Ø ≈ 63 mm, 6.4 mm wide.
- Four zinc 6-32 pan-head screws (Ø ≈ 6) hold the wheel bracket: (33.5, 279.5), (68.8, 279.3),
  (33.7, 331.3), (69.3, 331.1).

**Keyboard.** 37 keys, C0-C3 (owner's manual naming); key 0 = C0.

The photo cannot size the keys. In the panel-plane frame the key pitch changes from 22.8 mm at the
back to 23.9 mm at the front, because the key tops are lower than the panel and tilted against it. So
the JSON uses a standard full-size keyboard placed by the photo:

| | Value |
|---|---|
| White-key pitch | 165/7 = 23.57 mm (6.5-inch octave) |
| Keyboard extent | x 114.2-632.8, centred at x 373.5 (the photo's keyboard centre, ±1 mm) |
| White keys | visible from y 261.5 (under the fascia lip) to the front edge at y 402.5; 1 mm gaps |
| Black keys | 12.5 mm wide at the base (top face ≈ 8.5), from under the lip to y 350.5 |
| Black-key centres | at 0.9, 2.1, 3.857, 5.0 and 6.143 white-key pitches into each octave (the photo agrees to 0.05-0.1 pitch) |

Key y values are good to ±3 mm.

## 10. Artwork places (brand marks are not drawn)

| Place | Element | Box (mm) | What |
|---|---|---|---|
| `name` | `logo_name` | [470.1, 218.0, 586.6, 244.1], r ≈ 3 | The "Pro~One" nameplate on the deck: a self-adhesive brushed-aluminium plate with black lettering. The box is the whole plate. |
| (none) | `front_face.logo_maker` | x 117.9-269.9 on the front rail's vertical face, 152 x 18.8 | The "SEQUENTIAL CIRCUITS" nameplate. Not visible in a plan view, so not an artwork place (the view is from above). |

Notes on the `maker` badge:
- It sits under the first keys (C0 to about F#0) on two units photographed.
- A dealer listing says "under the pitch/mod wheels"; the photos show it a little right of that.
- Size comes from the reproduction badge set photographed beside the Pro-One badge, ±3 %.

The rear panel repeats both marks as white print (§11), and the serial sticker carries the company
name.

## 11. Rear panel

Measured on a straight dealer photo (`reverb/94503914_4.jpg`), scaled to the 653 mm width, ±1.5 mm.
`rear_panel.items` gives each item's x both as seen from behind (`x_seen_from_rear`) and in the
top-view frame (`x`). As seen from the front, the power end is at the right.

- **Rear face:** black wrinkle paint, about 112.5 mm high, set 6.3 mm in from the cheek ends.
- **Jack box:** a white keyline box (z 18.75-43, r ≈ 4) holds seven ¼-inch jacks on one line
  (z 27.5). Each has its legend 9.5 mm below it, cap height about 2.4 mm. Seen from behind, left to
  right:
  - AUDIO OUT (stereo jack: mono or stereo plug, or headphones);
  - AUDIO IN;
  - FILTER CV IN;
  - GATE OUT, joined to CV OUT by a printed rule;
  - CV OUT;
  - GATE/CLK IN, joined to CV IN by a printed rule;
  - CV IN.
- **Power end** (left seen from behind), from the edge in:
  - serial sticker: "MODEL 100 SYNTHESIZER / Serial # 100-[number] / SEQUENTIAL CIRCUITS INC /
    San Jose, CA";
  - black POWER rocker in a bezel, vertical;
  - mains cord in a strain relief, below the rocker;
  - square red push-to-open fuseholder marked "FUSE" and "PRESS" (the Rev 1.2 back-panel fuse);
  - small slide switch for 115/230 V between two screws.
- **Logos:** white printed "SEQUENTIAL CIRCUITS INC" (z 73.8-88) and a large "Pro~One" (z 58.8-88.8)
  are artwork places (`rear_logo_maker`, `rear_logo_name`).

## 12. Accuracy

| What | Accuracy |
|---|---|
| Knob, octave-switch and PCB-placed switch centres | ±0.2 mm |
| Other switch centres | ±0.4-0.5 mm |
| Printed legends, boxes, rules, glyphs, ticks, numerals | ±0.3 mm relative, ±0.5 mm absolute |
| Panel well, badge, wheel slots, screws, LED, trimmer holes | ±0.5-1.5 mm |
| Keyboard x | ±1.5 mm |
| Key lengths and fronts | ±3 mm |
| Outline | taken from 653 x 417 mm; cheek width ±1 mm |
| Rear panel | ±1.5 mm |
| 3-D sizes (knob height and diameters, switch caps and travel, wheel size, slope angle) | estimates, ±1-2 mm (±2 deg for the slope) |
| Colours | lighting-dependent starting points |

## 13. Open points

1. **Overall width.** 653 mm is one owner's figure. The master photo alone suggests up to 665 mm
   (parallax at the cheeks). A tape measure on a real unit would settle it, and only the cheeks and
   cover edges depend on it: the panel itself is scaled by the PCB.
2. **Keys.** Pitch and lengths are assumed full-size (6.5-inch octave). The photo cannot measure them.
3. **Octave detent angles.** These are not certain: the printed ticks look slightly asymmetric
   (-53/-17/+22/+56.5 deg).
4. **Trimmer holes.** This unit has seven. The owner's manual (2/81) names only four user trims, so
   early panels may have fewer holes. Rev 1.2 production is taken to have seven.
5. **Switch travel and cap size** are estimates. The actuator is raised and in the photo it covers part
   of the slot.
6. **Badge position.** The Sequential Circuits badge's x is ±5 mm, and the front-rail face height
   (25 mm) is a guess.
7. **Typeface.** The family is clear (Eurostile Heavy/Black); the exact cut and the letter-spacing are
   not.
