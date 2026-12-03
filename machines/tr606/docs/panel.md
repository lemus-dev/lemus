# TR-606 top panel: how `panel.json` was measured

`panel.json` is a to-scale description of the TR-606 Drumatix top panel for drawing it in the plug-in,
in the same style as `machines/tr808/docs/panel.json`: 271 elements (case and surfaces, print, knobs,
selectors, keys, LEDs, logo slots), a colour table, font notes and the rear-panel jack layout.
Coordinates are mm from the rear-left corner of the top view, x to the right, y towards the player.

Brand marks (Roland logo, "Drumatix", "TR-606", "Computer Controlled") are slots only (`type: logo`,
bbox and the artwork place: `maker`, `name`, `model`, `tagline`). Nothing in this file traces them.
The rule between "TR-606" and "Computer Controlled" is a separate `line` with `with_logo: true`.

## Sources

Photos are under `private/tr606/docs/photos/` (licences, URLs and SHA1 in `photos/sources.md`);
documents under `private/tr606/docs/` (`docs/sources.md`).

| Tag | Role | File |
|---|---|---|
| A | Geometry master | `photos/commons_tr606_scientific_americans.jpg` (CC BY-SA 4.0, Dadadata; 3264 x 1643, close overhead) |
| C | Cross-check, lit LEDs | `photos/reverb_91073232_00.jpg` (reference only; 3024 x 3024, angled from the front) |
| D | Cross-check, colours | `photos/reverb_94518421_05.jpg` (reference only; 1200 x 800, near straight-on) |
| B | Outline (rear lip) | `photos/commons_tr606_wouters.jpg` (CC BY-SA 3.0, Midas Wouters; 1123 x 556) |
| E | Outline (ledges, depth) | `photos/sn-p1-top-view-600dpi.jpg` (service notes p1 product photo, 600 dpi crop) |
| | Rear panel | `photos/reverb_79731191_08.jpg`; `photos/sn-p1-rear-view-600dpi.jpg` (part numbers); close-ups `reverb_91073232_15/17.jpg` |
| | Case profile | `photos/reverb_79731191_11.jpg` (right side) |
| | Knob and legend detail | `photos/commons_tr606_1.jpg`, `photos/commons_tr606_detail_shot.jpg` (CC BY-SA 4.0, Dadadata) |
| | Scale check | service notes p6 (component side) and p7 (foil side): embedded 600 dpi page images of `tr606-service-notes.pdf` |
| | Part names | service notes p1 (exploded view, parts list p8) |

B, C, D and E were mapped onto A with SIFT matches and a homography (MAGSAC, then refitted on the
matches within 6 px: 331 / 889 / 503 / 198 matches, rms 2.3 / 3.0 / 3.1 / 3.5 px of A, about 0.2-0.35
mm). All photos were then resampled at 10 px/mm into one mm frame, and every feature was measured in
A, C and D and combined with weights 0.5 / 0.25 / 0.25, dropping a photo that differs by more than
0.6 mm from the median. B is mis-registered by up to 2 mm on its left third (lens) and E is a coarse
halftone, so they were used for the outline only. The scripts lived in a scratch folder; the method
is below in enough detail to redo it.

## Frame and scale

- **Rectification.** A is a close shot (camera about 25-30 cm away) with keystone. The cream keyline
  rectangle round the sub-panel (the outer edges of its five boxes; corners found by fitting the four
  keyline sides, rms 0.15-1.1 px) was mapped to a rectangle, which removes the perspective of the
  sub-panel plane. The other surfaces are parallel to it, so they map by a similarity.
- **Aspect.** The printed level and TEMPO tick rings came out 0.7 % taller than wide; y was scaled by
  0.993. After that the ring-fit ellipses have axis ratios 0.995-1.004 in A and D.
- **Outline.** The case is a raised top on an outer wall. The close master sees only the raised top's
  edges; C, D and E (side) and B, E (rear) show the ledge of the outer wall beyond them: 1.4 mm on the
  left, 1.8 mm on the right, 2.7 mm at the rear. The front has a 4.5 mm chamfer and a 1.4 mm lip.
- **Scale.** The frame puts the outer width at the service-notes 300 mm. The depth then comes out at
  **144.4 mm** (rear lip to front lip in B and E), not the spec's 146. Width/depth is 1.2 % larger than
  the spec's while the tick rings are round to 0.3 %, so the spec does not fit both ways. The width was
  kept: it is the larger figure and the one the brief leads with. The raised top is 296.8 mm wide here.
- **The real unit is about 2 % smaller (`frame.true_mm_factor = 0.978`).** Two checks against the
  service notes give it:
  - **Page scale.** The 42-pin uPD650C-128 footprint on p7 (foil side) has 12 drill holes on one row
    over 18 pitches at 60.18 px a pitch (600 dpi, rms 0.64 px). Taken as 2.54 mm, the page is at 1.003.
  - **Main board.** The shafts of VR2-VR7 (level pots) and VR1/VR8 (TEMPO, VOLUME) on p6, scaled that
    way, fit the printed tick-ring centres of this file with a similarity of scale 1.0205 (rms 0.48
    mm): 0.980.
    - An affine fit gives rms 0.28 mm with y 1.2 % smaller than x relative to the page. The 808 found
      the same 1.2-1.4 % on its scanned pages, so this is taken to be the scan.
  - **Switch board.** The 16 step switches (template-matched on p6 and p7) are 12.93-12.95 mm apart.
    The key LEDs in this file are 13.26 mm apart: 0.976.
  - So the real case is about 293 x 141 mm, smaller than the 300 x 146 mm spec, as with the 808.
    Proportions are unaffected. The main board artwork is about 285 mm wide, which fits inside 293 mm.

## The rear panel

`rear_panel` gives each socket's x in top-panel coordinates. Each x is the mean of three estimates
that agree to 0.4-1.2 mm:
- the printed triangle above it on the rear strip;
- the connector body on the p6 artwork, mapped through the pot fit;
- the straight-on rear photo, mapped to the triangles by a 1-D projective fit (rms 0.23 mm).

y and sizes come from the rear photo at 7.47 px per frame mm, down from the top edge of the rear face.
Order from the front-left: RUN/STOP (DP-2), the SYNC INPUT/OUTPUT slide switch, the SYNC DIN, then far
right TRIGGER OUT LT and HT (3.5 mm), HEADPHONE (stereo), OUTPUT and DC 9V.

There are no rear legends: they are printed on the rear strip of the top face. The jacks sit on the
seam between the top and bottom cases. The RUN/STOP jack sits 3.3 mm lower than the others. The sync
switch sits in a notch cut up into the top case's wall.

## Corrections and what was not corrected

- **Parallax.** No centre was taken from a raised part.
  - In A the knob tops lean outwards by up to 3 mm, the key tops by up to 1.5 mm and the SCALE slider
    by 1.9 mm.
  - Centres come from print:
    - level knobs, TEMPO and VOLUME: the printed tick rings;
    - TRACK/INSTRUMENT and MODE: the printed dots;
    - step keys: the key LED and the cut-out;
    - SCALE: the black slot.
  - The large keys, CLEAR, PATTERN GROUP and FUNCTION have a one-sided shadow in their dark gap of up
    to 0.7 mm. Their centre is the mean of the cut-out, the cap top and their legend/box axis.
- **Planes.** The rear strip slopes slightly down to the rear (side photo), the sub-panel is recessed
  and the middle panel sits between them. Per-region homographies between photos agree to 0.2 mm on
  average, so a single plane map was kept. The residual is in the accuracy figures.
- **Lean in the lower sub-panel, not corrected.** In A and D the key plates, the number bar and the
  bottom keyline drop by 0.3-0.5 mm from left to right; in C by 0.1-0.25 mm. The top keyline is level
  in all three. The measured positions are kept: each key and plate has its own y. It is not settled
  whether the print or the photos lean.
- **Sticker.** A yellow label covers the Roland logo in A. The logo slot was measured on C and D.

## Method by element group

- **Case and surfaces.**
  - Outer edges: the outermost background-to-case gradient in C, D and E (sides) and in B and E (rear,
    front).
  - The fold of the rear strip, the middle panel's front edge, its groove, the sub-panel opening and
    the front step: thin dark or light lines, centred by half-height centroids every 0.5 mm and fitted
    as lines in A, C and D.
  - The fold leans 0.6 mm over the width (29.25 left, 28.65 right in the master frame).
- **Print.** Each legend is the union bbox of the ink components in a search box, dropping components
  that touch the box border.
  - Background = the box border's median; threshold half-way to the 1st/99th percentile.
  - Reversed boxes (TRACK, WRITE, PLAY, the track numbers, the number-bar boxes): the dark fill by
    morphological close/open, which removes the bracket lines; the light text inside by threshold.
  - The orange step numbers and LAST STEP: measured in an R-B channel.
- **Level knobs.** 11 tick blobs per ring, one per 30-degree slot. The centre is a circle fit to their
  centroids.
  - Rms 0.2-0.6 px. A, C and D agree to 0.3 mm. The rings are tilted 0.15 degrees, AC to OC, in A and D.
  - Ticks run r 8.7 to 10.4 mm and are 0.44 mm wide.
  - The 0-degree mark is a filled rectangle 1.3 mm wide.
- **TEMPO / VOLUME.** 21 ticks every 15 degrees, long and short alternating.
  - The centre comes from the 9 long ticks (rms 0.4-0.8 px).
  - VOLUME uses B, C and D: the knob spoils the master's fit.
  - The ±150-degree marks are the slashes beside SLOW/FAST and OFF/MAX.
  - A dot near TEMPO's -20 degree tick appears in A only: dirt, not print.
- **TRACK/INSTRUMENT, MODE.** Dot blobs fitted to a circle with the angles fixed at 30-degree steps
  (least squares on centre, radius and offset).
  - INSTRUMENT: 8 positions at -105 ... +105 degrees, rms 0.12-0.16 mm.
  - MODE: 4 positions at 35, 65, 95 and 125 degrees, all on the right, rms 0.03 mm. Its centre agrees
    with the panel-hole collar to 0.2 mm.
  - Both are rotary switches (SRM-1018 and SRM-1034) with bar knobs (N-198).
- **Keys.**
  - Cut-out: the largest dark component round each cap.
  - Cap top: the largest light component inside, its size from all three photos (4.8 x 10.8 mm for the
    step keys).
  - CLEAR and PATTERN GROUP are the same cap turned sideways. RUN/STOP and TAP are the large N-191
    caps: top 17.3 x 11 mm, cut-out 19.2 x 13.3 mm.
- **LEDs.** Red-chroma blob centroids, 3 mm parts (GL-3AR-2).
- **Key plates and number bar.** Edges by gradient per plate. The dark gaps between plates are 0.2 mm,
  and 0.6 mm after keys 4, 8 and 12.
- **Scale rows.**
  - Cream rules and group dividers: half-height line fits.
  - Note glyphs: light components, bbox measured; the head is placed from a template.
  - Slurs: the brightest row every 0.4 mm, fitted with a quadratic and written as 9 points.
  - The four short lines linking SCALE 4-1 to rows 1-4 were traced.
- **SCALE.** The slot is the black window by threshold (A, C and D agree to 0.4 mm). The slider
  positions are the legend centres, 4.15 mm apart. In A the slider sits at 3 and matches its legend
  to 0.05 mm.
- **Colours.** Medians over flat areas; thin print uses the 5th or 90th-95th percentile.
  - D has the most neutral light and leads; the notes give every photo's value.
  - Thin orange print blends into the black in all photos. Its value uses B's hue and saturation (18
    degrees, 0.82) at C's brightness.
  - Lit LED: C only, which is processed "vivid".

## Accuracy

| What | Estimate | Evidence |
|---|---|---|
| Printed features, relative | ±0.3 mm | A, C and D agree to 0.1-0.4 mm; the lower-row lean (above) is within this |
| Knob and switch centres | ±0.2-0.3 mm | ring and dot fits rms 0.03-0.6 px; p6 pot grid 0.28 mm rms (affine) |
| Absolute, in the 300-mm frame | ±0.5 mm | homography residuals 0.2-0.35 mm, plane effects |
| Outline and ledges | ±0.5 mm | spread between C, D and E |
| Physical mm | about 2 % | `true_mm_factor` 0.978 (pots 0.980, keys 0.976) |
| 3-D sizes (knob bodies and tops, key tops, slider, bar knobs, heights) | ±1 mm (heights ±2 mm) | parallax-trimmed estimates |
| Rear panel | ±1 mm in x, ±1.5 mm in y and size | three x estimates; one rear photo |

## Uncertain or open

1. **Depth.** The frame keeps the 300-mm width and measures the depth at 144.4. The spec's 146 does
   not fit. Is "W 300" the outer wall or something else (the raised top is 296.8 here)?
2. **Real size.** The artwork gives 0.978 (about 293 x 141 mm). The keys say 0.976, the pots 0.980. A
   tape measure on a real unit would settle it, but none is available.
3. **Lower sub-panel lean** (0.3-0.5 mm in A and D, less in C): print or photos.
4. **Knob shapes.** These come from the Commons close-ups and are not traced: N-195 (level), N-194
   (TEMPO, VOLUME) and N-198 (bar knob).
   - Which end of the N-198 bar carries the index is not confirmed.
   - Knob diameters and heights are ±1-2 mm.
5. **TRIGGER OUT jacks.** J3 is taken as LT and J4 as HT (J3 is the left one on the component side,
   and LT is printed left of HT). The rear sync switch's slider position could not be read.
6. **Colours.** No photo has neutral studio light. The silver and the black are from D. The LED-lit
   colour comes from one processed photo.
7. **Rear strip slope.** The angle is not measured. The rings on it are round to 0.5 %, so it is small.

## Conventions and new element types

- These are as in the TB-303 and TR-808 files: `text` bbox = ink box, `outline_box` bbox = outer
  keyline edge, `line` points = stroke centre, plus `nx` and `ny` normalised to 300 / 144.4.
- New or extended fields:
  - `knob`: `collar_d` (dark ring of the panel hole), `top_mark` (the filled rectangle at 0 degrees,
    with `scale.skip_top`), `scale.short` (the short ticks between the long ones, TEMPO and VOLUME),
    `knob_style` n195 / n194 / n198 (see `pointers`);
  - `rotary_switch`: `bar` (the raised bar of the N-198 knob);
  - `key`: `shape: rect` (plain rectangular cap), with `led` on the step keys;
  - `label_box`: `arrow` (a box continuing into an arrow head: BAR, and the LAST STEP outline tag);
  - `text`: `spans` for the level labels' full and small capitals, `on_box` for text inside a keyline
    box.
- Interactive elements carry a `param` hint:
  - knobs: `ac_level`, `bd_level`, `sd_level`, `tom_level`, `cy_level`, `hh_level`, `tempo`,
    `volume` (with the power switch at its OFF end);
  - selectors: `instrument`, `mode`, `scale`;
  - keys: `step1`...`step16`, `function`, `clear`, `pattern_group`, `run_stop`, `tap`.
- The TR-808 `HardwareView` draws `case`, `region`, `fill`, `line`, `outline_box`, `label_box`, `text`,
  `symbol`, `logo`, `knob`, `rotary_switch`, `slide_switch`, `key` and `led`. A TR-606 adaptation
  needs: the alternate short ticks and the top mark; the N-194/N-195/N-198 knob bodies; `shape: rect`
  keys; the arrow tags; `spans` on plain text; and a rear view without ruled boxes.
