# The H3000-SE panel

The plugin draws the SE's front panel from `docs/panel.json`, in mm from the panel's top left
corner with the rack ears included. Everything on it works the way the unit does.

## How it was measured

From Eventide's straight-on product image of the SE (`h3000se-front-eventide.png`, the panel cut
out, `sources.md`). The panel is 2328 px across, taken as 482.6 mm (19 in), so 4.824 px/mm both
ways. The rack slots, 368 px apart, agree with the EIA's 76.2 mm to 0.3 %, and the plate comes out
86.6 mm high. Each box is a thresholded part of the image (a key, a LED, a legend, a frame) with
a pixel of blur taken off each edge, so about ±0.3 mm.

- **Colours** - the face from three photos (that image and two listing photos of one SE under
  even light). The LCD's glass, unlit dots and lit dots are the three levels of the text rows in
  a close-up of an original yellow-green display (`h3000se-display-closeup-reverb.jpg`): the lit
  dots are the brightest, and the unlit ones a little lighter than the glass between them. The
  product image and a listing photo of a lit unit agree that the lit dots are lighter than the
  glass. The meter's unlit LEDs, the key wells and the knob's cap come from the product image,
  whose face matches ours. The knob's rim comes from a listing photo under even light (its
  25th, 50th and 90th percentiles).
- **The keypad** - each cream key sits in a black well that shows 1.15 mm to its left, 1.24 mm
  above it and 0.41 mm to its right and below (medians over the 16 keys). Each legend is drawn
  to its measured ink box. The figures are in a squared, extended face (Michroma, SIL OFL,
  `fonts/`), scaled so the 0 is 3.94 × 3.52 mm. CXL (6.43 × 3.32 mm) and ENT (6.63 × 3.32 mm)
  are in a condensed bold sans. The arrows are 1.97 × 3.62 mm, the point a 1.04 mm dot and the
  minus 2.69 × 0.41 mm.
- **The knob** - from a radial profile of the product image about the knob's centre: the black
  cap reaches r 21.2 mm with a 0.4 mm dark seam at its edge, the aluminium rim reaches r 22.85
  mm, and a shadow falls 0.45 mm outside it. The finger dish is 12.4 mm across at 329.7, 32.8
  mm, the span of its highlights. It is shaded as a listing photo's profile down through it has
  it: a lit lip, its upper edge in shadow, its inside lighter than the cap above and darker below,
  and a glint along its lower edge. The light comes from above, so the shading stays put as the
  dish turns.
- **The LCD** - a 2 × 40 module, Optrex DMC40267 or LM035LT (schematic sheet 5). Its glass is
  154.4 × 15.8 mm, its characters 3.2 × 5.55 mm at a 3.7 mm pitch and its lines 5.95 mm apart
  (the type's data), placed on the image's glass and text.
- **The meter's colours** - the manual's: "the top yellow bar" and "the red light indicates
  clipping" (the combined manual, p. 7). The other eight LEDs are drawn green, which nothing
  states.

## Layout

The face has four outlined boxes, left to right:

- **Meters** - the two INPUT LEVELS bars with CLIP over them, and LEVELS under them.
- **Display** - the LCD, the four SOFT KEYS under it, and PROGRAM, FUNCTION and PARAMETER in a
  column at its right.
- **Knob and keypad** - the soft knob and the 4 × 4 cream keypad, with ULTRA-HARMONIZER under them.
- **Power** - the POWER rocker (1 at the top, 0 at the bottom) and LINE under it.

## Controls

The key codes are the OS's (`firmware.md`, "Keys"). Centres and sizes in mm.

| Control | Code | Centre | Size |
|---|---|---|---|
| LEVELS | 21 | 43.9, 64.2 | 17.2 × 16.8 |
| SOFT KEY 1 | 13 | 94.2, 64.1 | 17.0 × 16.8 |
| SOFT KEY 2 | 8 | 132.7, 64.0 | 17.0 × 16.8 |
| SOFT KEY 3 | 12 | 171.0, 63.9 | 17.0 × 16.8 |
| SOFT KEY 4 | 9 | 208.9, 63.8 | 16.8 × 16.8 |
| PROGRAM | 16 | 270.9, 25.6 | 16.5 × 9.0 |
| FUNCTION | 20 | 270.9, 46.4 | 16.4 × 8.9 |
| PARAMETER | 17 | 270.6, 67.1 | 16.4 × 8.9 |
| keypad (16 cream keys) | `firmware.md` | 372-415, 24-63 | 9.25 × 7.8 each |
| knob | | 323.9, 44.8 | 42.4 across, ring 45.7 |
| POWER | | 440.8, 30.0 | 16.2 × 20.7 |
| LINE | outside the matrix | 439.1, 64.3 | 17.2 × 16.8, its LED at 446.0, 59.25 |

The keypad reads, row by row from the top: 1 2 3 ↑, 4 5 6 ↓, 7 8 9 CXL, . 0 - ENT.

- **Keys** - click to press. Right-click a key to hold it down (the status bar names what's
  held), which is how you hold FUNCTION through POWER on for the reinitialization's questions.
- **The knob** - an optical encoder with no stops. Drag it up to turn it clockwise (a count
  every 4 px) or use the mouse wheel. Each count is one of the OS's steps. We don't know the
  real knob's counts per turn, so the drawing turns 0.1 rad a count.
- **POWER** - off, the relay rests and the input goes straight to the output, as on the unit. On
  again, the OS starts from reset with the programs the battery kept.
- **LINE** - the bypass relay K1. Its LED is lit when you hear the processed signal, as the
  manual says, because it shares RELAY DRIVE with the relay (`circuit/digital.md`).

## The meter

Two columns of 10 LEDs, 5.0 × 1.9 mm at a 2.53 mm pitch, the top LED at 20.6 mm. The top one is
red (CLIP), the next yellow, and the other eight are drawn green.

Each column is the board's peak detector: U29D takes 10/28 of the dry mix, which is 2.79 × the
pre-emphasized input, and charges C100 through R88 (a 10 µs attack). The release is taken as
0.3 s because the panel's load on C100 isn't on the schematic. The LM3915 has a 3.125 V full scale
at 3 dB a LED, so LED k (1 at the bottom) lights from 3.125 V × 10^(-3 (10 - k) / 20). The meter
reads the input after the input level, so LEVELS moves it and the output level doesn't.

## The LCD

The HD44780's 2 × 40 characters from its A00 character ROM (a required ROM) and the OS's own
characters in CGRAM, drawn as 5 × 8 dots on the backlit yellow-green glass. The lit dots are
brighter than the glass and the unlit ones show faintly, as on the unit. Off, or while the OS
starts, the glass is dark.

## Brand marks

The panel has no marks of its own. Three places take your own files (`README.md`, "Artwork"),
each drawn in its box from `panel.json`:

| Place | Mark | Box (x, y, w, h) |
|---|---|---|
| maker | the Eventide logo | 28.4, 3.7, 36.7 × 7.9 |
| model | "MODEL H3000 SE" over the LCD | 208.3, 5.6, 77.6 × 6.2 |
| name | "ULTRA-HARMONIZER" under the keypad | 295.8, 74.8, 126.3 × 7.9 |

## Computer keys

`?` shows them on the panel. The soft keys go by place (Q W E R, left to right) and the rest by
their labels.

| Key | Does |
|---|---|
| 0-9 . - | the keypad |
| Up, Down | the keypad's arrows |
| Return | ENT |
| Backspace, Delete | CXL |
| Q W E R | SOFT KEYS 1-4 |
| P, F, M | PROGRAM, FUNCTION, PARAMETER |
| L | LEVELS |
| B | LINE |
| Left, Right | turn the knob a count |
