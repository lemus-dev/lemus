# SP-12 top panel: how `panel.json` was measured

`panel.json` describes the E-mu SP-12 top panel for a hardware view drawn in code: every key, LED,
slider, knob, the LCD, the printed boxes, rules and legends, plus the rear panel. Units are mm.
This file says where the numbers come from and how far to trust them.

## Frame

- **Origin**: x = the left-most point of the case top (its front-left corner), y = the back edge of
  the case top. x runs left to right; y runs from the back (top of the drawing) down the sloping top
  to the front. Distances are along the sloping surface, not a plan view.
- **Size**: 501.5 x 393.5 mm (case top bounding box). The case top measures as a trapezoid:
  489.1 mm wide at the back, 501.5 mm at the front, so its back-left corner sits at x = 5.66.
  `case.outline` gives the four corners.
- **Faceplate** (the cream printed overlay): 465.1 x 360.1 mm at (18.01, 20.91).

## Photos

All from used-unit listings, 800 px on the long side (`private/sp12/docs/photos/reverb/`).

| Photo | Used for |
|---|---|
| 94782811-1 | Main photo, near straight-on from above: every position and size on the top panel |
| 98569722-0 | Second unit, from above: case trapezoid check, colours |
| 91379858-0 | Third unit, from above: key-size and colour cross-checks |
| 94782811-0, 93839025-0, 93839025-11 | Looked at, not measured (more oblique) |
| 94782811-2, 95180969-0 | Front views: case and faceplate side edges (trapezoid direction) |
| 94782811-8 | Close-up of Set-up: list wording (11-17 readable), rule layout |
| 94782811-10 | Close-up of the transport area: the L-shaped Performance box, colours |
| 98569722-6, 98569722-7 | Close-ups of Master Control and the left half: legend wording, knob alignment |
| 91379858-5 | Close-up of Master Control header and LCD: rule structure, title ink, LCD cell pitch |
| 97955547-4 | Rear, near straight-on: rear positions |
| 94782811-5/-6/-7, 95180969-3, 96216915-7/-8 | Rear close-ups: rear order and labels |

The CC BY-SA illustration (`sp12-commons.svg`) and the owner's manual gave legend wording only.

## Method

1. **Edges.** In the main photo, sub-pixel edge points were found along the case outline, the
   faceplate outline and the printed white box outlines (gradient peaks on profiles across each
   edge), and straight lines fitted (rms 0.3 px).
2. **Lens and homography together.** The faceplate edges bow by up to 1.8 px, so one radial
   distortion term (k1 = 0.0097 about the image centre) was fitted together with the plane
   homography. The fit makes 24 printed straight edges (all the section outlines) straight and
   axis-aligned (rms 0.13 mm), with the faceplate's four corners (the crisper edge) pinned to a
   465.0 x 360.0 rectangle. The photo was then resampled to 8 px/mm in that frame and every
   measurement below was taken there.
3. **Scale.** The case width, 19.5 in = 495.3 mm (service manual), applied at the mid-depth of the
   case top (the mean of its back and front widths). Scale factor 1.00025.
4. **Aspect.** A straight-on photo leaves the height/width ratio tied to the focal length. For a
   phone-like focal length (500-1000 px) the faceplate ratio comes out 1.290-1.297; 1.2917
   (465 x 360) was used. Check: square parts come out square, key bodies h/w 1.003, pads 0.996.
5. **Parts.**
   - Key bodies and pads: the panel-to-black edge on four sides of each switch (maximum
     gradient), giving the centre. Sizes are the medians of each kind.
   - Caps: half-maximum of the blue (or red) colour signal.
   - LEDs: centroid and half-maximum area of the red signal.
   - Slots, ticks, rules and outlines: peak positions on cross profiles.
   - Legends: ink extent at half contrast on row and column profiles.
6. **3-D parts.** Knobs and slider caps stand off the panel and lean away from the camera's nadir
   (at 221, 177 mm). Knob centres come from the silhouette edges nearest the nadir, which are the
   base. The cap leans, the base does not.

### Checks

- The slider pitch (31.785 mm, 8 slots, residuals under 0.1 mm), the pad pitch (31.86) and the
  Programming key pitch (31.81) all fit a 1.25 in grid (31.75) to within 0.1-0.3 %. Taking the
  front width as 19.5 in instead would make the pitch 31.39 mm, so the mid-depth anchor is the
  consistent choice.
- The second unit's photo (98569722-0, a strongly perspective view, focal length self-calibrated
  at about 560 px) gives the same case trapezoid relative to the faceplate within 1.2 mm.
- Knob centres agree with the centred legends under them within 0.5 mm, and MIX and METRONOME
  with keypad columns 1 and 3.
- The LCD glass (60.7 x 16.2 mm) and the cell pitch measured in a close-up (16 cells over
  56.1 mm, line pitch 6.0 mm) match an HD44780 16x2 module of the LM016 type. Its cell numbers
  (pitch 3.55, cell 2.96 x 5.56, line pitch 5.94) are used. The origin of the cells is measured.
- An overlay of everything in `panel.json` on the rectified photo lines up everywhere at the
  0.5 mm level.

## Accuracy

| Area | Estimate |
|---|---|
| Spacings within one area (key pitch, rows, lists) | +-0.5 mm |
| Absolute x | +-1.0 mm (scale +-0.2 %) |
| Absolute y | +-1.5 mm (aspect +-0.5 %) |
| Legend ink boxes | +-0.4 mm; cap heights +-0.3 mm (blur-limited) |
| Knobs, slider caps, pad tops (3-D) | +-2 mm |
| Rule ends next to titles, list-rule ends | +-1 mm |
| Rear panel | +-3 mm along x, +-4 mm in y (one 800 px photo); order and labels are certain |

## Key matrix and LEDs

Matrix positions are from `docs/circuit/cpu.md` 5.2 (row = port 0x88 D2..D0, col 0 = D7 ... 4 =
D3, index = row*5 + col as in `core/board.h`). The firmware (v2.6, run headless with
`tools/sp12run`) was used to confirm the assignments: pressing each matrix key showed the screen
named in `keys[].matrix.checked`.

| Programming key (above / below) | Matrix name | Row, bit | Firmware screen (segment mode) |
|---|---|---|---|
| TRIGGER / METRONOME | METRO | 3, D6 | Metronome: 1/4 |
| REPEAT / SWING | REP START | 3, D5 | Swing: 50% |
| SUBSONG / COPY | REP END | 3, D4 | Copy From Seg |
| END / TIME SIGNATURE | END | 3, D3 | Time Signature 04/4 |
| INSERT / SEGMENT LENGTH | INSERT | 2, D7 | Segment Length: 02 Bars |
| DELETE / ERASE | DELETE | 2, D6 | ... sound or segment |
| TEMPO CHANGE / AUTO CORRECT | TEMPO | 2, D5 | Autocorrect: 1/8 |
| MIX CHANGE / STEP PROGRAM | MIX | 2, D4 | step program (Ms01 Bt01) |

- The panel order left to right follows the bits.
- This settles cpu.md U6: row 2 D5 is the Programming TEMPO CHANGE key, row 5 D4 the Master
  Control TEMPO key.
- Row 5: `<` (D5) is the left arrow and `>` (D6) the right arrow (firmware: decrement and
  increment).
- SND SEL is the bank SELECT key, TUNE/LEVEL the slider-function key, SONG/SEG the SONG/SEGMENT
  key.
- The play pads use the Rev 2.A board with the B2 ROM. Rev 1.B boards are mirrored.

LEDs (write 0 to light):

- 0x8C D7..D4: SET-UP, CASS/DISK, SYNC, SAMPLE (firmware).
- 0x8C D2: SONG. 0x8C D1: SEGMENT (firmware).
- 0x8C D0: TUNE/DECAY, schematic "TUNING" (firmware: first press of the slider-function key).
- 0x90 D7: MIX, schematic "LEVEL" (firmware: second press).
- 0x90 D6: MULTI MODE, schematic "DECAY". By elimination, and it fits the service manual's LED-test
  order (0x90 D0..D7, then 0x8C D0..D6).
- 0x90 D2..D5: SELECT 1..4, schematic SND SEL D..A (firmware: the SELECT key steps 1, 2, 3, 4).
- 0x90 D1: RUN/STOP. 0x90 D0: RECORD (schematic names).
- 0x8C D3 is not an LED (S/PSELECT).

## Colours

Each photo was white-balanced with per-channel gains that make the printed white box outline
neutral. Where three units show a part, the value is the mean of the three. Thin prints (legends,
rules, LCD ink) come from the sharpest close-up only, because at 800 px they blur into the
background. The section blue and the case grey differ a lot between photos (exposure, processing),
so treat them as approximate. `colours_method` in the JSON gives the per-photo values.

## Uncertain or not measured

1. **Case trapezoid.** The case top measures narrower at the back (489.1) than at the front
   (501.5) in two units' photos. It is drawn as measured, but it was not confirmed by a document.
2. **Aspect ratio.** Depends on an assumed focal length (+-0.5 %). The square-part check supports
   it.
3. **Knobs.** Base diameter 19.0 mm from silhouettes. The top face (13.5 mm) is rough and the
   pointer angle is not recorded.
4. **Slider travel.** Assumed to be the full slot (the stem runs end to end). The 10 scale lines
   (pitch 7.18 mm) span 198.8-263.5 in the print frame, 3 mm inside the slot ends. The cap
   footprint (17.0 x 7.3) is approximate.
5. **Legend wording.** Most legends are too small to read at 800 px. They were read from the
   close-ups where those are sharp; elsewhere they were taken from the illustration and the owner's
   manual, checked only for line count, length and position. The illustration's typos were not
   copied: MULTI PATCH should be MULTI PITCH, DYNAMIC FBUTTON should be DYNAMIC BUTTONS, SAMPTE
   should be SMPTE, and keypad 6 is printed as 5.
6. **Fonts.** Titles are a Garamond-like serif (cap height about 7.4 mm, letters sit on the red
   rule). Legends are Helvetica-like caps. The exact faces are not identified.
7. **Red rule gaps.** The gaps next to the titles (about 1.0 mm) come from the close-up, because
   blur hides them in the main photo. Several rule ends use the median offset from the box edge
   (left 1.1, right 1.6 mm) where the photo did not show them.
8. **Inner corner.** The radius of the Performance box's inner (concave) corner under Master
   Control was not measured. The convex corners measure about 4.1 mm (spread 3.4-5.7).
9. **Pad legends by bank.** USER = bank 4 ... BASS/SNARE = bank 1 is inferred from the SELECT LED
   order, not from a document.
10. **LCD.** The cell geometry is that of an LM016-type module, matched to the measurements but not
    identified on the part. Whether the EL backlight was on in the photos is unknown, so the
    backlight colour is approximate.
11. **Rear panel.** Positions come from one 800 px photo scaled to the 19.5 in width. The fuse
    holder differs between units (round screw cap, or a red square cap). Stickers are
    unit-specific.
12. **Not measured.**
    - The case's front and side faces: the view is the top only.
    - The exact stroke widths of thin rules: they are at the blur limit and given as 0.35-0.5 mm.
    - The white pointer lines on the knobs.
    - The LED bezels.
