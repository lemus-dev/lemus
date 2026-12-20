# The panel

`panel.json` is the top panel and the rear in mm. Origin: the case's top-left corner seen from above,
which is the left end of the rear face's foot. x runs right and y toward the front. Boxes are
`[x, y, w, h]`. Three scripts write it, in this order: `tools/panel/measure.py` prints the first
reading of the whole file, its pixel measurements hard-coded, each with a note on the photo and method
it came from; `front.py --write` straightens the front's print and sets its colours; `rear.py --write`
puts in the rear. Photos are in `private/r100/docs/photos` (see
the README there):

- **T1**, `r100-top-afz6262465.jpg` (4032 x 2268): the geometry. The whole unit from above, front lip
  included, LCD off.
- **T3**, `r100-top-afz2202378.jpg` (5312 x 2988): the legends, nearly straight on. Its LCD is lit
  ("CALL PTN 10."), which gives the character pitch. Also used for print that T1 loses in glare.
- **RE**, `r100-rear-afz6946003.jpg`: the rear, straight on. Labels were checked on
  `r100-rear-afz2576135.jpg` (sharp, nothing covering them) and `r100-rear-left-afz6946004.jpg` (the
  POWER end).
- **SI**, `r100-side-afz6946008.jpg`: the wedge profile.
- `r100-scan-polynominal.jpg` is a pre-production advert and was not used.

## How it was measured

- **T1's camera** is fitted from one rectangle on the slope. Its sides are the case's left and right
  silhouettes (line fits: 0.58 and 0.51 px RMS). Its top is the orange strip's top edge (1.29 px RMS,
  a smooth bow of about 2 px). Its bottom is the crease where the slope meets the black front bevel
  (0.68 px RMS).
- **The lens is assumed** to be a phone's 26 mm equivalent (f = 2912 px). One rectangle fixes its
  aspect only once f is known; the right angle alone gives f = 2060 px, which is poorly determined.
  Over f = 2060 to 3200 px the depth moves 285.9 to 290.4 mm and the width 0.3 mm. Lens distortion
  is below a pixel: the crease is straight, and the strip's bow is the same in T1 and T3.
- **The scale comes from the LCD.** In T3, 12 dot-column strokes on the glyphs give a character
  pitch of 37.04 px (fit 0.41 px RMS). A standard 16 x 2 module has a 3.55 mm pitch. The window's
  opening is 17.24 pitches wide there.
- **The recess correction.** The glyphs lie 5.9 mm below the opening's edge, measured from the
  opening's rear wall visible in T1 (about 20 px). T3's distance is 368 mm, assuming the same lens
  as T1. Corrected, the opening is 60.3 mm wide and shows the standard module's 56.2 mm block of 16
  characters centred in it.
- **The width.** In T1 the opening is 0.14244 of the case's width, so the case is **422.8 mm wide**
  (429.7 mm without the recess correction).
- **Raised parts** are mapped at the height of their top faces, read from the side-wall bands T1
  shows: pads 4.2 mm, small keys 1.4 mm. Rockers, START/STOP and LEDs were not measured; they are
  taken as 1.4, 4.2 and 1 mm. Pads and keys come out square (25.8 x 25.5 and 9.1 x 9.2 mm), START
  25.5 x 25.1. That checks the camera's aspect where the controls are.
- **Rows and columns are means.** The spread is under 0.5 mm: the keypad, the TEMPO row, the
  rockers, the pads. The pad pitch is 31.66 mm (spread 0.4).
- **Plan depths.** The panel's slope is 8.0 deg (SI). Depths along it are drawn times cos 8.0 deg.
  The rear section is a second plane meeting the slope at the bend (T1's tone step, x 1750-3550).
  SI shows it rising 1.5 deg toward the bend.
- **What T1 can't see** comes from SI, scaled by the depth T1 measures from the case's rear edge to
  the crease. That covers the leaning rear face (8.5 deg from vertical, a 5.8 mm band seen from
  above) and the front bevel with its lip (10.0 mm).
- **Checking the bend.** T1 puts it 47.3 mm in front of the rear edge; SI puts it 44.4 mm.
- **Print** is measured in T1 line by line: the print mask inside each T3 box, mapped across, then
  cut at the emptiest row between stacked lines. The window's four lines (METRONOME VOLUME, STEREO
  VOLUME) are lost in T1's glare. They come from T3 through a homography fitted on 114 print-line
  centres (2.9 px RMS), plus the window plate's own offset (it sits off the panel's plane).
- **Rules** are line fits. Where a rule runs into T1's glare, its right end comes from T3.
- **The knobs' centres** come from the three ticks around each knob: in T3, the radial lines meet
  within 1 px. The ticks sit at -149, 0 and +150 deg (clockwise from straight up).
- **The knobs' caps.** T1 shows the METRONOME cap, 14.6 mm across. Its offset from the knob's axis
  puts it 8.6 mm above the window (the axis misses by 0.8 mm). The recess ring is 20.5-20.8 mm.
- **The pointer** is a white line from the centre to the cap's edge, 0.55 mm wide.
- **Colours are by face.** Each face's median is taken in T1 and in T3, with glare dropped, and
  `panel.json` holds their mean. The two photos are exposed very differently: for example, the
  small keys are (154, 151, 137) in T1 and (72, 74, 61) in T3. The per-photo values are in
  `measure.py` (`COLOURS`).
- **Face colours.** The rear section is darker than the slope in both photos and has its own
  colour. No key carries print, so `key_ink` is null.
- **LEDs.** PLAY BACK's LED has a green lens in both photos; the other 16 are red. No photo shows
  the green one lit, so its lit colour is not measured.
- **The print, straightened** (`front.py`). Read one label at a time, the photo's noise shows as caps
  from 2.2 to 3.4 mm, rules that tilt and columns that wander, where the unit was printed from one
  artwork. So each group has one cap height (2.85 mm beside the keys on the left, 2.45 in the tables,
  2.75 in the window, 2.3 and 2.2 for the digits), each row one baseline, each column one left edge,
  and the rules are level. The widths are as measured.
- **Fonts.** Helvetica caps, white: medium in the tables, bolder beside the keys and in the window,
  stretched to each label's measured width.
- **The pad legends** are letter-spaced (`B D 1`, `S D 2`) and print a flagged 1. Their digits
  appear in `print` exactly as printed.

## The published size does not fit the photos

The owner's manual gives 436 x 251 x 74 mm.

- **Width:** 422.8 mm measured, 3.0 % under 436 (1.5 % under without the recess correction).
- **Depth:** 288.8 mm measured, 15 % over 251.
- **The depth was checked independently,** without T1 or the lens. SI gives depth over height and
  RE gives width over height, both measured from the case's top edge to the tray's bottom.
  Together they give depth over width 0.704. T1 gives 0.683. The manual's 436 x 251 is 0.576.
- **Height:** the case and its tray come to 67.0 mm on this scale (shell 47.2). The knobs' caps
  stand about 9 mm above the window, so the manual's 74 mm fits if it includes the knobs.
- **So the photos agree** with the manual's width (within the LCD correction's uncertainty) and its
  height, but not its depth. `size` is the measured 422.8 x 288.8 mm.

## Where things are

- **Faces, from the rear:**
  - rear face band: 0-5.8
  - rear section: 5.8-53.1 (carries the logos)
  - slope: 53.1-278.8
  - black bevel and lip: 278.8-288.8
- **The window** (smoked plate) holds the LCD and both knobs. The cartridge slot is to its left.
- **LEDs (17):**
  - four beside the GROUP SELECT labels: PATTERN, SONG, CHAIN, FUNCTION
  - four beside the MULTI labels: LEVEL, SENS., TUNE, PAN.
  - three right of INST. SELECT and two right of ERASE/NOTE, with no print of their own; their
    ids are numbered top to bottom
  - PLAY BACK (green), REC. and SAVE/LOAD, left of START
  - TEMPO, left of its label over the TEMPO key
- **Note symbols** are under each pad, in orange. The upper row runs quarter note, quarter rest,
  eighth note, eighth rest, sixteenth note, sixteenth rest, thirty-second note, thirty-second rest.
  The lower row has the same symbols, each under a 3 and an arc. An orange rule runs between the
  rows.
- **Brand marks are boxes only.** The user supplies the art:
  - `maker` is the KAWAI wordmark with "DIGITAL DRUM MACHINE" printed under it, the same width. The
    two parts' boxes are in `parts`.
  - `name` is the R-100 logotype.

## The rear

Straight on, seen from behind (POWER at the left), in its own mm: the origin is the shell's foot at
the POWER end and its top edge.

- **The fit.** Three photos of two units (`r100-rear-afz6946003.jpg`, `r100-rear-afz2576135.jpg`,
  `r100-rear-left-afz6946004.jpg`), each with its own camera, fitted together to one flat plane
  through the 18 jacks. The scale and the jacks' places along a row are the service manual's: its
  SY-100 and PA-100 layouts are printed 1:1, jacks 18.0 mm apart. An earlier reading from one photo,
  with no camera in it, put the labels and the small parts up to 8 mm out.
- **The shell** is 434.5 mm across its foot and 53.6 mm high, 4.4 mm narrower across the top, with a
  set-in face and the black tray under it.
- **Holes:** the 1/4" jacks' are 11.6 mm, the DINs' 16.2.
- **Labels** are the mean of the two photos that show each, every row level, as printed.
- **The mains cord** comes out of the tray at the POWER end; there is no inlet.

## The main board (SERVICE)

`board.json` is the R-100CPU board, 295 x 170 mm: 205 parts, 6 holes, the ground plane, and the pads
of the empty footprints and the vias. `tools/board/board.py` writes it, from the service manual's 1:1
layout (p5, scanned at 300 dpi) with the IC list's types and the schematic's values; laid back over
the layout, every pad lands. What the parts look like comes from `r100-board-dbwbp.jpg`. The tracks
are generated: Kawai's own are their artwork and stay out of Lemus.

## Not measured

- The heights of the rockers, START/STOP and the LEDs (taken, as above).
- The window plate's height above the panel (only its offset in T1 is known).
- The LCD characters' vertical position in the opening: centred.
- The glass cover's thickness over the glyphs (it is not in the depth correction).
- The lit colour of PLAY BACK's green LED.
- The strip digits' ink: the strokes are too thin to sample without the orange, so `strip_ink` is a
  blend.

- **The logos' boxes** are the print's own extent, from the artwork traced on the rectified photos
  (`private/r100/artwork/make.py`); the camera's map of the photo's rectangles onto the rear plane
  shears them 3-7 % larger (kept as `photo_box`). The rear section's depth is 47.3 mm in T1's camera
  but 44.4 mm from the side photo, so the marks may be up to 6 % too tall.
