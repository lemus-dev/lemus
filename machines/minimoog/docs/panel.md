# Minimoog Model D: how `panel.json` was measured

`panel.json` is a to-scale description of the Minimoog Model D as Moog Music Inc. built it with the
bold legends (from about SN 1450 in 1972 to 1981), for the plug-in's hardware view, which draws it in
code at run time. It has 383 elements in two frames:

- **panel** (304 elements): the front panel face seen straight-on. The walnut trim strip and its four
  screws, the aluminium end plates, the black faceplate and the hinge under it; the five section
  dividers, the LOUDNESS CONTOUR line and the five mixer connector lines; 71 legends (6 titles, 65
  labels and ONs); 27 knobs with their tick rings, 146 scale numerals and 18 waveform glyphs; 14 rocker
  switches; the POWER and OVERLOAD lamps; the PHONES jack.
- **deck** (79 elements): the lower deck seen from above. The case, cheeks, walnut name board and
  front rail; the black nameplate with three brand-mark slots; the left-hand controller (plate,
  aluminium sides, two jacks, two rockers, the PITCH and MOD. wheels in their slots, ten screws, six
  legends); the 44 keys, F to C.

It also has the frames and how to place one above the other, a colour table, font notes, the
cross-check's numbers and UI notes. It follows the TR-909's and DX7's files (`machines/tr909/docs/panel.json`,
`machines/dx7/docs/panel.json`); "Conventions" below.

Brand marks (the "moog" logo, MUSIC INC., "minimoog" on the nameplate) are slots only (`type: logo`,
bbox and the artwork pack's id). Nothing in this file traces them. The classic front panel carries no
brand mark.

## Sources

All files are under `private/docs/photos/` (`machines/minimoog/private` = the Lemus private folder's
`minimoog/`); `SOURCES.md` there has the URLs, licences and SHA1s, `PANEL-NOTES.md` the collection notes.

| Role | File | Unit, licence |
|---|---|---|
| Geometry master, front panel | `commons/commons_minimoog_panel_straight.jpg` (3108 x 795, 4.57 px/mm) | Buffalo Museum of Science unit; CC BY 2.0, Clusternote after Alex Harden. Itself perspective-corrected from an oblique photo, cropped just under the trim strip |
| Cross-check 1 | `commons/commons_minimoog_villehyvonen_2017.jpg` (5621 x 3162, 6.1 px/mm on the panel) | CC BY-SA 2.0, Ville Hyvönen |
| Cross-check 2 | `commons/commons_minimoog_smem_playroom.jpg` (4032 x 3024, 3.6 px/mm) | SMEM, CC BY 4.0, 1904.CC |
| Cross-check 3, deck master | `soundgas/sn1453e_...-SN1453E-7.jpg` (2400 x 1491, 3.1 px/mm), the whole instrument from straight above | SN 1453E, reference only (c) Soundgas |
| Cross-checks 4, 5 | `soundgas/d060224_...-5.jpg`, `-6.jpg` (2400 px, 5.3-6.4 px/mm), the panel's two halves straight-on | 1972, textured overlay, reference only (c) Soundgas |
| Layout check and some shapes | `manuals/reissue_manual_p08-09_topview_drawing_600dpi.png`: Moog's vector top-view drawing in the 2016 reissue manual, pp. 8-9 | (c) Moog Music |
| Dimensions | `yusynth/yusynth_cabinet_parts_riesenman.pdf` (cabinet drawings), PANEL-NOTES section 2 (original spec, forum measurements), reissue manual (specifications; MIDI numbering) | |
| Close-ups (by eye) | `soundgas/sn8034_*`, `early72_...-7-1.jpg`, `commons/commons_minimoog_wheels_left_kpr2.jpg`, `commons/commons_minimoog_mixer.jpg` | |

## Method

`tools/panel/build_panel.sh` runs the pipeline with the repo's `.venv` (numpy, scipy, OpenCV, Pillow).
The pictures it makes show the photos, so they stay in `build/minimoog-panel/`.

1. **`rectify.py`** finds the master's own straight lines: the five section dividers (sub-pixel peak per
   row), the faceplate's two side edges against the end plates and its bottom edge (gradient fits), and
   the LOUDNESS CONTOUR line. One homography makes them straight and axis-parallel. The gauge comes from
   the frame (`mm_common.py`): the faceplate's sides at x 9.86 and 679.75, its bottom at y 196.80.
   The master's y scale needs its own correction. The printed tick rings must be circles, and in the
   master they are 3.65 % too tall (114 ticks on 15 knobs: aspect 1.0365 before, 0.9992 after the
   correction). The derivative's maker stretched the panel vertically. After the fix the dividers are
   straight to 0.04-0.12 mm rms (sagitta at most 0.24 mm), and the bottom edge to 0.11 mm (sagitta
   0.31). Result: 8 px/mm over the whole frame.
2. **`measure_panel.py`** measures every element on the rectified master, starting from approximate
   positions read off gridded zooms:
   - **Knobs**: the centre of the printed tick ring. Each visible tick's outer end is put on a circle at
     its scale angle, and the long ticks' axes through the centre. The leaning knob bodies hide part of
     every ring; the fit uses what shows (5-13 ticks; rms 0.07-0.25 mm).
   - **Legends and numerals**: the ink box at the 50 % level between the local ground and the print.
     The numerals are searched round each knob at their angle and radius.
   - **Lines**: sub-pixel peaks; their extents from runs along them.
   - **Rockers**: colour blobs. **Lamps and jack**: blobs and circle fits.
   - It also pools the tick angles per scale (below) and measures the colours.
3. **`crosscheck.py`** maps each of the five other photos onto the master. It uses SIFT key points, a
   ratio test, one match per master point, and a RANSAC homography, then three rounds of dense refinement:
   phase correlation of 8 mm patches on a 3 mm grid over the print (away from the raised parts), and a
   homography refit, in the last round with a two-term radial lens term. Then every element is measured
   on each photo the same way and compared ("Cross-check"). The script also measures what the master
   does not show: the trim strip's ends and edges, the screws in it, the end plates and the hinge.
4. **`measure_deck.py`** rectifies the SN 1453E top view on the key plane ("Frames") and measures the
   deck: keys, wood, nameplate, the left-hand controller.
5. **`lemus_panel.py`** writes `docs/panel.json`: the elements in the Lemus conventions, the adopted
   tick angles, the deck's keys as outlines, the small parts read off zooms (each says so), the accuracy
   and the colours.
6. **`render_preview.py`** draws `panel.json` alone (`build/minimoog-panel/preview.png`, the panel above
   the deck as the editor will) and over the rectified photos (`overlay_panel.jpg`, `overlay_deck.jpg`)
   for a look element by element. `panel_tables.py` prints the appendix tables.

The preview was compared with the master by eye: every legend, tick, numeral, line and control sits on
its print in the overlay, and the preview's layout matches the photo's.

## Frames and scale

### Panel frame

- **Origin**: the top-left corner of the walnut trim strip's front face. x runs to the right, y down the face.
  The face is described straight-on, perpendicular to the faceplate. The real panel tilts on its hinge (flat for travel, or raised on the internal
  support; no angle is given in any document), but the face itself is drawn undistorted.
- **Size**: 688.97 x 198.30 mm. That is the trim strip (27 1/8 x 1 1/4 in, 688.97 x 31.75), the visible
  faceplate (165.05 mm from the trim's bottom edge to its own bottom edge), and a 1.5 mm hinge strip.
- **Scale**: the trim strip's length, the only part of the face with a documented size. It is 27 1/8 in
  on John Riesenman's cabinet drawings ("accurate within 1/32 in"), and a forum owner measured the
  same. The faceplate between the end plates is 0.9723 x the trim. The photos that show both measured
  the trim at 689.4 (Ville Hyvönen) and 689.1 (d060224 -5 and -6, one end each) faceplate-scale mm, against
  the frame's 688.97: +-0.4 mm. The trim's bottom edge lies at y 31.3-32.1 in the three photos (frame 31.75). Its face measures 31.3 tall on the
  straight d060224 shots and 29.8 on Ville Hyvönen's lower view; the drawn 1 1/4 in is the part.
- **Checks**: the reissue drawing's 27 knob centres map onto the file by an affine fit to 0.48 / 0.44 mm
  rms (max 1.3 mm, at the panel's corners). The drawing is 1 % shorter in y than in x, as printed pages
  often are. The knob columns in MODIFIERS and OUTPUT are 43.0-43.9 mm apart: not an inch grid.
- **Print rotation**: the knobs' tick systems sit 0.22 deg clockwise of the dividers on the master.
  The file gives the scales relative to the dividers (12 o'clock = up the face).

### Deck frame

- **Origin**: x = 0 at the left cheek's outer face (over the keys, at the front); y = 0 on the hinge
  line, the rear edge of the walnut name board, where the front panel's bottom edge sits. y runs
  towards the player.
- **The key plane**: one homography from the SN 1453E photo maps the 27 white-key boundaries onto lines
  x = 91.43 + 23.586 k and the white keys' fronts onto one line, conformal at the keyboard's centre.
  It fits 783 gap points to 0.29 mm rms and 78 front points to 0.19 mm. A straight-line pitch model
  would leave 2.9 px (1 mm) of perspective. The pitch is the standard 6.5 in octave, 165.1 / 7 = 23.586 mm per white key.
- **Size**: 718.86 x 230.05 mm. The width over the cheeks at the key-plane scale matches the original
  specification's 28 1/4 in (717.6). Riesenman's cabinet drawings give 28 1/2 in (723.9), the reissue
  727. The cheeks stand above the keys, so their edges carry parallax (+-2 mm). Further checks: the name
  board measures 82.64 deep (Riesenman part 5: 3 1/4 in = 82.55); the wheel box measures 79.8 over its
  aluminium sides (part 8, the platen: 3 1/8 in = 79.4).
- **Placement**: `frames.placement`. The editor draws the panel above the deck with its x 0 at deck x
  14.94 (the trim strip centred over the case; the SN 1453E top view puts it centred to 0.6 mm), and its
  bottom edge on the deck's hinge line.

## Cross-check

Each photo is mapped onto the rectified master as in "Method", step 3:

| Photo | px/mm | SIFT matches / inliers | Patches | Residual rms / median / p90 (mm) |
|---|---|---|---|---|
| Ville Hyvönen | 6.07 | 1053 / 540 | 1214 | 0.32 / 0.23 / 0.49 |
| SMEM | 3.56 | 710 / 403 | 1542 | 0.30 / 0.22 / 0.46 |
| SN 1453E -7 | 3.06 | 1350 / 904 | 1655 | 0.20 / 0.14 / 0.31 |
| d060224 -5 | 5.35 | 114 / 42 | 375 | 0.24 / 0.16 / 0.39 |
| d060224 -6 | 6.36 | 160 / 55 | 444 | 0.25 / 0.17 / 0.40 |

Every element is then measured on each photo as on the master. Only measurements that found the same
thing count (sizes within 0.6 mm; tick-ring fits with at least 4 ticks). "Local" removes each photo's
mean shift, the registration's share.

| Group | Ville rms x / y | SMEM | SN 1453E | d060224 -5 | d060224 -6 | local (range) |
|---|---|---|---|---|---|---|
| Knob tick-ring centres (4-27 per photo) | 0.26 / 0.22 | 0.19 / 0.21 | 0.15 / 0.24 | 0.14 / 0.20 | 0.19 / 0.25 | 0.09-0.19 / 0.13-0.22 |
| Legends, ink boxes (4-62) | 0.28 / 0.28 | 0.25 / 0.25 | 0.13 / 0.30 | 0.26 / 0.23 | 0.21 / 0.23 | 0.12-0.24 / 0.07-0.29 |
| Scale numerals (22-139) | 0.23 / 0.22 | 0.21 / 0.25 | 0.14 / 0.27 | 0.17 / 0.22 | 0.17 / 0.27 | 0.11-0.19 / 0.18-0.25 |
| Dividers, LOUDNESS line (3-6) | 0.16 | 0.30 | 0.19 | 0.15 | 0.22 | |
| Rocker paddles (as seen) | spread 0.1-2.0 mm between photos (they stand about 8 mm proud and lean with each camera) | | | | | |

The units differ, too: these are five instruments built over several years, and some of the spread is
the silk screen's own registration.

## What came from the reissue drawing

The reissue keeps the classic panel's layout (its knobs fit the file to 0.5 mm rms), so Moog's vector
drawing was used where the photos could not settle a detail:

- **The regular scales' tick angles**: 0-10 and the TUNE and CUTOFF scales every 30 deg from -150; the
  RANGE and WAVEFORM detents every 30 deg from -75; the large knobs every 20 deg. The drawing has them to
  0.2 deg, and the master confirms them to 0.5 deg mostly. The left-hand ticks of the 0-10 scale measure
  up to 0.9 deg off on the master, and those were taken as the leaning bodies' doing.
  **Not** from the drawing: the ATTACK/DECAY TIME scale, where the classic print differs from the
  reissue's by 0.9-2.4 deg on four ticks (4 knobs, sd 0.1-0.2 deg). The file has the classic's angles,
  -145, -115, -101.8, -87.6, -60, -30, 0, 30, 48, 65, 84.0, 106.1, 145. The large knobs' end ticks
  are also the master's: +-155 deg (the drawing has +-160).
- **The waveform glyphs' stroke shapes** (triangle, sawtooth-triangle, sawtooth, square, two pulses,
  and oscillator 3's reverse sawtooth). Their boxes are measured on the master.
- **The dash on the TIME scales' 200 tick** ("200-", a long tick to r 17.0).
- **Line and tick widths**: 0.7 mm. The drawing's dividers are 0.72 mm; the photos' FWHM (0.88 in the
  sharpest) includes their blur.

Nothing else comes from the drawing. Its CONTROLLERS section and left-hand panel are the reissue's,
and they differ from the classic.

## Accuracy

| What | Estimate | Evidence |
|---|---|---|
| Knob centres (printed tick rings) | +-0.25 mm | fit rms 0.07-0.25 mm on the master; 0.14-0.26 mm rms against five other photos, 0.09-0.22 locally |
| Legends, numerals, glyphs, relative | +-0.25 mm (sizes +-0.2) | 0.13-0.30 mm rms against the others, 0.07-0.29 locally |
| Lines and dividers | +-0.15 mm in position, straight to 0.12 mm | rectify.py fits; 0.15-0.30 mm rms in the other photos |
| Frame scale and the faceplate in the trim | +-0.4 mm at the panel's ends (0.06 %) | trim lengths 689.1-689.4 against 688.97 |
| Tick angles | +-0.3 deg | pooled over the knobs (sd 0.1-0.5 deg) |
| Rockers (as seen straight-on) | +-0.8 mm | median of up to 6 photos, spread 0.1-2.0 mm (parallax) |
| Lamps, PHONES jack, power rocker, trim screws | +-0.5-0.8 mm (screws +-1.5) | read off zooms or circle fits; raised or dark parts |
| Deck keys | +-0.3 mm in x, +-0.5 in y | key-plane fit 0.29 / 0.19 mm rms; black keys' offsets sd 0.015 pitch (0.35 mm) |
| Deck wood, nameplate, left-hand controller | +-0.5-1 mm | edge profiles (sd 0.1-0.9 mm), the controller's details read off a zoom |
| Cheeks, case width | +-2 mm | parallax: the cheeks stand above the keys |
| 3-D sizes (knob skirts and heights, rocker heights, black key tops) | +-1-2 mm | estimates |

## Physical structure

- **Front panel**: a black aluminium faceplate between two aluminium end plates (the module's sides),
  hinged along its bottom edge. A walnut trim strip covers its top edge. Four black Phillips wood screws
  go through the faceplate's top lip into the strip, at x 39.3, 244.2, 447.8 and 649.0, y 24-26.5.
- **Knobs**: glossy black fluted skirts with a spun aluminium insert, and a white index dot on the
  skirt (pointer knobs: a white line along the pointer).
  - Small (19): insert 15.2 mm (measured), skirt about 22.6.
  - Large (OSC-2, OSC-3 FREQUENCY): insert 19.9, skirt about 28.6.
  - Pointer (RANGE, WAVEFORM): insert 11.6, body about 24.5, pointer to r 13.2.
  - Skirts: just inside each ring's tick starts, which the bodies would otherwise hide (estimates; no
    original knob dimensions were found). Heights 19-22 mm are estimates.
- **Rockers**: 14 on the panel, paddles 23.5 x 9.3 mm (horizontal) or 9.5 x 23.5 (vertical) as seen,
  two faces meeting at "split". Orange: OSCILLATOR MODULATION, OSC. 3 CONTROL, FILTER MODULATION,
  KEYBOARD CONTROL 1 and 2. Blue: the five mixer switches, WHITE/PINK, A-440, MAIN OUTPUT. Black:
  POWER (in a chrome-edged frame). Cream: GLIDE and DECAY on the left-hand panel.
- **Lamps**: POWER, a red jewel (lens 6.8 mm) in a chrome bezel (9.3). OVERLOAD, a small amber jewel
  (4.8) in a black bezel (13). **PHONES**: a 1/4 in jack, nut 15.0 mm.
- **Deck**:
  - The walnut name board (82.64 deep) runs between the cheeks; the nameplate on it is 82.4 x 41.4 mm.
  - The keys run from y 82.64 (under the name board) to 217.02. The white keys have 1.38 mm gaps.
  - The black keys are 15.06 wide and end at y 168.82. Each sits off its white-key boundary by a
    fraction of the pitch: C# -0.099, D# +0.092, F# -0.151, G# -0.002, A# +0.146 (sd 0.015).
  - The front rail runs to y 230.05; the front corners are rounded, r about 6.
  - The left-hand controller is x 10.85-90.69, y 82.64-214.2: a dark blue-grey plate between aluminium
    sides. It has two foot-switch jacks, two cream rockers, and the PITCH and MOD. wheels in 11.2 x 60.4 mm slots.
- **Keys**: 44, F to C. `midi` follows the reissue (the C above low F is MIDI 48, so low F = 41).

## Colours

Render values; `colours` in the file gives every measured value. Units differ a lot: the faceplate is
smooth black on some (the master) and a leather-grain overlay on others, the blue rockers range from
sky blue to teal, the wood from dark reddish walnut to honey.

| Key | Render | Use |
|---|---|---|
| `faceplate` | `#1E1C1B` | The faceplate (`faceplate_grain` `#2B2A29` for the grained overlay's flecks) |
| `print_white` | `#F2EFE4` | All print: legends, ticks, numerals, glyphs, lines |
| `walnut`, `walnut_dark` | `#6E4428`, `#4A2C1A` | Trim strip, name board, rail; cheeks and seams |
| `aluminium` | `#C4C6C5` | End plates, hinge, the left-hand panel's sides |
| `knob`, `knob_shade`, `knob_cap`, `knob_index` | `#0E0E10`, `#050506`, `#D9DADB`, `#F2EFE4` | Knobs |
| `rocker_orange`, `rocker_blue`, `rocker_black`, `rocker_cream` | `#F0381C`, `#4F8DBE`, `#0B0B0C`, `#F2D98A` | Rockers |
| `lamp_red`, `lamp_red_lit`, `lamp_amber`, `lamp_amber_lit` | `#9A1A1C`, `#FF3A2A`, `#6B4A22`, `#FFC060` | Lamps |
| `bezel_chrome`, `bezel_black`, `jack_hole`, `screw` | `#D6D6D2`, `#121212`, `#060606`, `#2A2826` | Bezels, jacks, screws |
| `lh_plate`, `wheel`, `slot` | `#3A3E48`, `#5A5C5E`, `#0A0A0B` | Left-hand controller |
| `key_white`, `key_black`, `key_black_top`, `key_gap` | `#F3F0E6`, `#141618`, `#24272A`, `#2A1E16` | Keys |
| `nameplate`, `logo_white` | `#101010`, `#F2F0EA` | The nameplate and its marks (artwork pack) |

## Typography

- **Section titles** (CONTROLLERS, OSCILLATOR BANK, MIXER, MODIFIERS, OUTPUT): cap height 8.4-8.75 mm.
  FILTER: 4.6 mm. They are a geometric sans with circular O and C and a pointed M, consistent with Futura
  Medium. Only one unsourced claim says "Futura", and no specimen was compared.
- **Labels, ONs and numerals**: a bold geometric sans, consistent with Futura Bold/Demi. Labels are
  2.5-4.4 mm (most 3.2-3.7), numerals and ONs 2.25-2.9. The legends use the hyphen-minus ("OSCILLATOR - 1", "-2", "M-SEC.").
  The left-hand panel's "on" is lower case.
- Text boxes are the ink boxes at the 50 % level: cap height to baseline, +-0.2 mm.
- An open-licence stand-in is Jost* (SIL OFL), a Futura revival, set to each measured box. Adding a
  font is a shared-file change.

## Known gaps

1. **Panel tilt**: no angle found. The face is drawn straight-on; the editor may foreshorten it a little.
2. **3-D sizes** are estimates: knob skirts and heights, rocker heights, black key tops and front
   bevels. The knob bodies are black on black in the master, and the textured units' shadows swamp them.
3. **Raised parts lean in every photo.** The rockers are medians over the photos (+-0.8 mm). The POWER
   rocker, the OVERLOAD and POWER bezels and the trim screws were read off zooms (+-0.5-1.5 mm).
4. **Tick angles**: the regular scales are the design values (drawing). The 0-10 scale's 9 and 11
   o'clock ticks read 0.9 deg off on the master: taken as parallax, not print.
5. **Hidden numerals**: TUNE's "-1" (glare on the master) and OSC-2's "7" (a knob in front) are medians
   of two other photos. The TIME scales' "200" boxes leave out the dash their tick runs into.
6. **The deck** is from one photo, at 3 px/mm. The left-hand controller's screws, legends and wheel
   slots were read off a zoom (+-0.5 mm), and the wheels are drawn centred in their slots (the photo
   leans their tops 2.5 mm left). The cheeks carry parallax, and the case width (718.9) sits between
   the original spec and the cabinet drawings. The white highlights on the wheels are lighting, not marks.
7. **The nameplate** sits 1.5 deg off level on SN 1453E; the file has it level.
8. **Unit variants are not modelled**: the leather-grain overlay (colour only), teal rockers, light
   wood, clear or cream wheels, the early engraved panel, the reissue's extra rockers and LFO.
9. **Typeface** unverified. The **rear** (`panel.json` "rear", 2026-11-24) is measured off one photo
   (SN 8034), at the lip's plane; its trim and sloped cover are as that photo foreshortens them.
   Taken out 2026-12-05 and back 2026-12-07, its INPUT EXT. SIGNAL showing the cable in it; drawn
   straight on without shadows or lighting, its textures (brushed aluminium, walnut) kept. It is
   the module's back alone, the walnut trim on top: the case under the raised module (back board,
   cheeks, and the bracket holding the module up, `rear.support`) is measured but not drawn, since
   a straight-on view of those depths read as pieces floating apart (decided 2026-12-07).

## Conventions

`conventions` in the file says it in short.

- Every element has `frame` ("panel" or "deck") and `x`, `y` (its centre), `bbox` [x0, y0, x1, y1],
  `w`, `h` in that frame's mm. `nx`, `ny` are normalised to the frame's size.
- `text`: bbox = the ink box (caps: cap height to baseline), `cap_h`, `font` (`Futura Medium, caps`
  for titles, `Futura Bold, caps` for labels and numerals), `group` (`scale:<knob id>` for a knob's numerals).
- `line`: `points` = the stroke's centre line, `stroke` = width. Dividers broken by legends and switches
  are one element per segment.
- `region` / `case`: `bbox`, `colour`; `corner_r`, or `corner_r_bottom` / `corner_r_front` for those corners only.
- `symbol`: screws (`d` = head diameter) and the waveform glyphs (`paths` = stroke centre polylines in
  mm, `stroke`).
- `knob`: x, y = the tick ring's centre (= the pot shaft). `knob_d` is the aluminium insert, `base_d` the
  skirt, `height`, `index` (dot or pointer line) and `pointer` for the pointer knobs. `scale` holds the
  tick angles (from 12 o'clock, clockwise positive), `r_inner`, `r_outer`, the long ticks, and `marks`
  (each numeral's angle). `rotation` is min/max, or for the RANGE and WAVEFORM knobs `detents_deg` and
  their `values`.
- `rocker`: bbox = the paddle seen straight-on, `orientation` h/v, `on_side` (the end pressed when on),
  `split` (where its two faces meet, from the left or top), `states`, `param`, `frame_colour` where the frame shows.
- `led` (shape `jewel`): `d` = lens, `bezel_d`, `led` = what lights it (`power`, `overload`).
- `jack`: `nut_d`, `sleeve_d`, `hole_d`.
- `wheel`: `opening` (the slot), `face` (the rim seen from above), `travel` (`rest_y` and
  `detent_centre` for PITCH; neither wheel springs back on the classic).
- `key`: `points` = outline of the visible top (white keys with their notches), `white`, `midi`, `param`
  = `note_<midi>`, `top_inset` and `front_bevel` on the black keys.
- `logo`: a brand-mark slot, bbox only, `logo` = the artwork pack's id (`moog`, `music_inc`, `minimoog`).
- `param`: there is no driver yet, so interactive elements carry hints named after the legends:
  - knobs: `tune`, `glide`, `mod_mix`, `osc1_range` ... `osc3_range`, `osc2_freq`, `osc3_freq`,
    `osc1_waveform` ... `osc3_waveform`, `osc1_volume` ... `osc3_volume`, `ext_volume`, `noise_volume`,
    `cutoff`, `emphasis`, `contour_amount`, `filter_attack`, `filter_decay`, `filter_sustain`,
    `loudness_attack`, `loudness_decay`, `loudness_sustain`, `main_volume`, `phones_volume`;
  - rockers: `osc_modulation`, `osc3_control`, `osc1_on`, `ext_on`, `osc2_on`, `noise_on`, `osc3_on`,
    `noise_color`, `filter_modulation`, `keyboard_control_1`, `keyboard_control_2`, `main_output_on`,
    `a440`, `power`, `glide_on`, `decay_on`;
  - wheels: `pitch_bend`, `mod_wheel`; keys: `note_41` ... `note_84`.

## Appendix: element tables (tools/panel/panel_tables.py)

### Knobs (panel frame)

| id | param | function | centre x, y | style | cap / skirt Ø | scale | ticks (deg) | r in–out |
|---|---|---|---|---|---|---|---|---|
| knob_tune | `tune` | TUNE | 56.20, 86.65 | small | 15.2 / 22.6 | -2 -1 0 1 2 | -150 … 150 (11) | 11.8–15.14 |
| knob_glide | `glide` | GLIDE | 33.59, 130.56 | small | 15.2 / 22.6 | 0 2 4 6 8 10 | -150 … 150 (11) | 11.8–15.01 |
| knob_mod_mix | `mod_mix` | MODULATION MIX | 78.72, 130.91 | small | 15.2 / 22.6 | 0 2 4 6 8 10 | -150 … 150 (11) | 11.8–15.01 |
| knob_osc1_range | `osc1_range` | OSCILLATOR-1 RANGE | 141.88, 65.93 | pointer | 11.6 / 24.5 | LO 32' 16' 8' 4' 2' | -75 … 75 (6) | 14.4–16.93 |
| knob_osc2_range | `osc2_range` | OSCILLATOR-2 RANGE | 141.62, 110.27 | pointer | 11.6 / 24.5 | LO 32' 16' 8' 4' 2' | -75 … 75 (6) | 14.4–16.93 |
| knob_osc3_range | `osc3_range` | OSCILLATOR-3 RANGE | 141.60, 153.90 | pointer | 11.6 / 24.5 | LO 32' 16' 8' 4' 2' | -75 … 75 (6) | 14.4–16.93 |
| knob_osc2_freq | `osc2_freq` | OSCILLATOR-2 FREQUENCY | 186.12, 109.17 | large | 19.9 / 28.6 | -7 -5 -3 -1 1 3 5 7 | -155 … 155 (17) | 14.8–18.00 |
| knob_osc3_freq | `osc3_freq` | OSCILLATOR-3 FREQUENCY | 186.08, 152.72 | large | 19.9 / 28.6 | -7 -5 -3 -1 1 3 5 7 | -155 … 155 (17) | 14.8–18.00 |
| knob_osc1_wave | `osc1_waveform` | OSCILLATOR-1 WAVEFORM | 229.91, 66.08 | pointer | 11.6 / 24.5 | waveform glyphs | -75 … 75 (6) | 14.2–16.62 |
| knob_osc2_wave | `osc2_waveform` | OSCILLATOR-2 WAVEFORM | 230.03, 109.91 | pointer | 11.6 / 24.5 | waveform glyphs | -75 … 75 (6) | 14.2–16.62 |
| knob_osc3_wave | `osc3_waveform` | OSCILLATOR-3 WAVEFORM | 230.03, 153.47 | pointer | 11.6 / 24.5 | waveform glyphs | -75 … 75 (6) | 14.2–16.62 |
| knob_osc1_volume | `osc1_volume` | OSCILLATOR-1 VOLUME | 274.07, 65.66 | small | 15.2 / 22.6 | 0 2 4 6 8 10 | -150 … 150 (11) | 11.8–15.01 |
| knob_osc2_volume | `osc2_volume` | OSCILLATOR-2 VOLUME | 274.13, 109.64 | small | 15.2 / 22.6 | 0 2 4 6 8 10 | -150 … 150 (11) | 11.8–15.01 |
| knob_osc3_volume | `osc3_volume` | OSCILLATOR-3 VOLUME | 274.00, 152.74 | small | 15.2 / 22.6 | 0 2 4 6 8 10 | -150 … 150 (11) | 11.8–15.01 |
| knob_ext_volume | `ext_volume` | EXTERNAL INPUT VOLUME | 362.20, 87.89 | small | 15.2 / 22.6 | 0 2 4 6 8 10 | -150 … 150 (11) | 11.8–15.01 |
| knob_noise_volume | `noise_volume` | NOISE VOLUME | 362.25, 131.56 | small | 15.2 / 22.6 | 0 2 4 6 8 10 | -150 … 150 (11) | 11.8–15.01 |
| knob_cutoff | `cutoff` | CUTOFF FREQUENCY | 462.51, 66.16 | small | 15.2 / 22.6 | -4 -2 0 2 4 | -150 … 150 (11) | 11.8–15.04 |
| knob_emphasis | `emphasis` | EMPHASIS | 506.39, 66.07 | small | 15.2 / 22.6 | 0 2 4 6 8 10 | -150 … 150 (11) | 11.8–15.01 |
| knob_contour_amount | `contour_amount` | AMOUNT OF CONTOUR | 550.13, 66.13 | small | 15.2 / 22.6 | 0 2 4 6 8 10 | -150 … 150 (11) | 11.8–15.01 |
| knob_filter_attack | `filter_attack` | FILTER ATTACK TIME | 462.40, 106.76 | small | 15.2 / 22.6 | 10 200 600 1 5 10 | -145 … 145 (13) | 12.0–14.91 |
| knob_filter_decay | `filter_decay` | FILTER DECAY TIME | 506.18, 106.97 | small | 15.2 / 22.6 | 10 200 600 1 5 10 | -145 … 145 (13) | 12.0–14.91 |
| knob_filter_sustain | `filter_sustain` | FILTER SUSTAIN LEVEL | 550.20, 106.53 | small | 15.2 / 22.6 | 0 2 4 6 8 10 | -150 … 150 (11) | 11.8–15.01 |
| knob_loudness_attack | `loudness_attack` | LOUDNESS ATTACK TIME | 462.26, 152.95 | small | 15.2 / 22.6 | 10 200 600 1 5 10 | -145 … 145 (13) | 12.0–14.91 |
| knob_loudness_decay | `loudness_decay` | LOUDNESS DECAY TIME | 506.22, 152.91 | small | 15.2 / 22.6 | 10 200 600 1 5 10 | -145 … 145 (13) | 12.0–14.91 |
| knob_loudness_sustain | `loudness_sustain` | LOUDNESS SUSTAIN LEVEL | 550.22, 152.77 | small | 15.2 / 22.6 | 0 2 4 6 8 10 | -150 … 150 (11) | 11.8–15.01 |
| knob_main_volume | `main_volume` | MAIN OUTPUT VOLUME | 593.14, 66.07 | small | 15.2 / 22.6 | 0 2 4 6 8 10 | -150 … 150 (11) | 11.8–15.01 |
| knob_phones_volume | `phones_volume` | PHONES VOLUME | 593.15, 152.78 | small | 15.2 / 22.6 | 0 2 4 6 8 10 | -150 … 150 (11) | 11.8–15.01 |

### Rockers, lamps, jacks

| id | frame | param | function | box [x0, y0, x1, y1] or centre | colour | on side |
|---|---|---|---|---|---|---|
| sw_osc_mod | panel | `osc_modulation` | OSCILLATOR MODULATION | [91.88, 81.67, 115.5, 91.04] | rocker_orange | right |
| sw_osc3_control | panel | `osc3_control` | OSC. 3 CONTROL | [107.3, 141.41, 115.55, 164.53] | rocker_orange | top |
| sw_mix_osc1 | panel | `osc1_on` | OSCILLATOR-1 ON | [306.2, 60.59, 329.82, 70.09] | rocker_blue | right |
| sw_mix_ext | panel | `ext_on` | EXTERNAL INPUT ON | [306.45, 82.54, 330.26, 92.04] | rocker_blue | right |
| sw_mix_osc2 | panel | `osc2_on` | OSCILLATOR-2 ON | [306.26, 104.54, 329.82, 114.22] | rocker_blue | right |
| sw_mix_noise | panel | `noise_on` | NOISE ON | [305.64, 126.06, 329.51, 135.68] | rocker_blue | right |
| sw_mix_osc3 | panel | `osc3_on` | OSCILLATOR-3 ON | [305.89, 148.44, 329.64, 157.25] | rocker_blue | right |
| sw_noise_color | panel | `noise_color` | WHITE / PINK | [388.97, 119.53, 398.53, 143.21] | rocker_blue | top |
| sw_filter_mod | panel | `filter_modulation` | FILTER MODULATION | [413.18, 60.97, 436.49, 69.91] | rocker_orange | right |
| sw_kbd_1 | panel | `keyboard_control_1` | KEYBOARD CONTROL 1 | [413.27, 81.47, 436.52, 90.59] | rocker_orange | right |
| sw_kbd_2 | panel | `keyboard_control_2` | KEYBOARD CONTROL 2 | [413.18, 101.36, 436.05, 110.36] | rocker_orange | right |
| sw_main_output | panel | `main_output_on` | MAIN OUTPUT | [619.41, 60.77, 642.91, 69.77] | rocker_blue | right |
| sw_a440 | panel | `a440` | A-440 | [581.48, 105.12, 605.73, 114.18] | rocker_blue | right |
| sw_power | panel | `power` | POWER | [662.55, 140.53, 671.67, 165.61] | rocker_black | top |
| lamp_power | panel | power | POWER | centre 667.60, 122.40 | lamp_red | |
| lamp_overload | panel | overload | OVERLOAD | centre 394.60, 87.00 | lamp_amber | |
| jack_phones | panel |  | PHONES | centre 631.05, 153.06 | bezel_chrome | |
| jack_lh_glide | deck |  | GLIDE (foot switch) | centre 24.92, 95.96 | bezel_chrome | |
| jack_lh_decay | deck |  | DECAY (foot switch) | centre 25.55, 117.91 | bezel_chrome | |
| sw_lh_glide | deck | `glide_on` | GLIDE | [53.5, 91.88, 77.0, 100.62] | rocker_cream | right |
| sw_lh_decay | deck | `decay_on` | DECAY | [53.62, 113.88, 77.25, 122.75] | rocker_cream | right |

### Regions, wheels and slots

| id | frame | box | colour |
|---|---|---|---|
| trim_strip | panel | [0.0, 0.0, 688.97, 31.75] | walnut |
| end_plate_left | panel | [5.06, 31.75, 9.86, 197.3] | aluminium |
| end_plate_right | panel | [679.75, 31.75, 684.55, 197.3] | aluminium |
| faceplate | panel | [9.86, 31.75, 679.75, 196.8] | faceplate |
| hinge | panel | [9.86, 196.8, 679.75, 198.3] | aluminium |
| deck_case | deck | [0.0, 0.0, 718.86, 230.05] | walnut |
| cheek_left | deck | [0.0, 0.0, 10.85, 230.05] | walnut_dark |
| cheek_right | deck | [710.75, 0.0, 718.86, 230.05] | walnut_dark |
| keybed_end_right | deck | [704.46, 82.64, 710.75, 217.02] | key_gap |
| name_board | deck | [10.85, 0.0, 710.75, 82.64] | walnut |
| front_rail | deck | [10.85, 217.02, 710.75, 230.05] | walnut |
| nameplate | deck | [594.0, 17.88, 676.38, 59.25] | nameplate |
| logo_moog | deck | [603.0, 25.0, 654.5, 41.5] | logo_white |
| logo_music_inc | deck | [618.5, 38.8, 641.5, 42.2] | logo_white |
| logo_minimoog | deck | [618.5, 45.0, 665.0, 53.5] | logo_white |
| lh_side_left | deck | [10.85, 82.64, 13.27, 214.2] | aluminium |
| lh_side_right | deck | [87.17, 82.64, 90.69, 214.2] | aluminium |
| lh_plate | deck | [13.27, 82.64, 87.17, 214.2] | lh_plate |
| wheel_pitch (slot) | deck | [35.1, 133.3, 46.3, 193.7] | wheel |
| wheel_mod (slot) | deck | [70.9, 133.3, 82.1, 193.7] | wheel |
