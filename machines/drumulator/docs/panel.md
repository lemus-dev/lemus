# E-mu Drumulator: the panel

`docs/panel.json` is the top panel in millimetres from its top-left corner, drawn by
`plugin/HardwareView.cpp` at 2.6 px/mm.

## How it was measured

- **The print:** the service manual's panel drawing (SM p.73), an orthographic view of the
  silkscreen, rendered at 300 dpi. Its printed frames' lines found by their dark rows and columns:
  the outer frame 348.5-2302.5 x 590-2323.5 px, the inner (keys) frame 376-2274 x 1059-1801 px, the
  divider at x 1964 px from y 1462 to 1799 px. Each legend's glyph extents measured in the drawing:
  cap height 16 px for the small legends, 24 px for the digits 1-8, 25 px for A-D, 20 px for RUN/STOP.
- **The controls:** the Wikimedia Commons photo (`private/docs/photos/drumulator_front_commons.png`)
  rectified onto the drawing by a homography from the outer frame's four corners (photo 343,239;
  2005,256; 232,1501; 2184,1504). Keys and pads found by colour (the blue caps, the black pads),
  the lit LEDs by colour, the rest from the rectified image. The legends centre on the keys found to
  within 2 px (0.35 mm), which checks the rectification.
- **Scale:** no published dimension was found. The keys' pitch, 130.3 px in the drawing, is taken as
  0.9 in (22.86 mm, a multiple of the PCB's 0.1 in grid; the caps then measure 11.6 mm): 5.70 px/mm.
  The panel's top surface comes out 358.2 x 355.8 mm. One measured dimension of a unit would replace
  this assumption; every position scales with it.

## What is where (mm)

Keys 11.6 mm caps: the top row at y 155.3, the sound row at 217.7, columns 164.7 + 22.86 n; TEMPO,
ACCENT, LEVEL at x 72.6-73.0; SONG/SEGMENT and PERC./DRUMS at x 130; CASSETTE (264.5, 78.9), EXTERNAL
CLOCK (324.3, 78.2). Pads 21.6 mm at y 319: RUN/STOP x 159.1, A-D x 219.4, 253.8, 288.4, 322.4.
LEDs 3 mm. Displays 22.5 x 14.4 mm at (39.6, 79.8) and (72.6, 79.8), TIL312 digits 7.6 mm high.
Knobs 20.9 mm at (144.0, 78.6) and (205.0, 78.6). The slider: slot x 35.4, y 144.6-224.2; the cap
travels 154.6-214.2 (60 mm).

## The print

Liberation Sans Bold (OFL, Helvetica's metrics) for the legends, at the measured cap heights.
The photographed unit's sound key 6 reads CYMBAL where the 1983 drawing has RIDE; the panel follows
the photograph. Brand marks: two places, `name` (the Drumulator logo, 83.0 x 12.5 mm) and `maker`
(E-mu Systems, Inc., 93.2 x 12.1 mm), drawn only from the user's artwork. Each box is the mark's
extent in the rectified photo (lighter than halfway between the panel and the print), the y's and
the comma's descenders included.

## Colours

Sampled from the photo: the panel 0x4c4e57 (the photo's mean of three patches), the caps 0x2a93cf,
the print 0xececec.

## The rear

`panel.json`'s `rear`, from the Commons rear photograph (`private/docs/photos/drumulator_rear_commons.png`,
straight on), scaled by the SM's rear print (the same sheet as the front's): its labels' spacing is
0.7346 of the drawing's, so 4.187 photo px a mm at 1800 px wide. The face is 390.5 x 114.2 mm (its
bottom edge; the sides slope). Two jack plates, POWER (the rocker at the left), RUN/STOP and REPEAT,
GATE D-A (1/4 in), CLK/CAS OUT and IN (RCA), MIX OUT (1/4 in), MET/TRIG and the eight channels (RCA),
the MIDI IN DIN of the photographed unit's MIDI board, the print stacked letter by letter, the two
notices, and the two brand marks from the user's artwork (the same files as the front's).

The print, measured letter by letter in the photograph: caps 2.9 mm, a letter every 4.3 mm, the first
at 33.6 mm. The case's outline (`rear.case`, in the same mm, from the photograph's outline and its
brightness down a column between the plates), drawn flat and straight on: the lid's rear face from
-8 to 24 mm (half widths 178.9 to 184.4 mm about x 189.7, its top corners rounded), the gap under it
to 30 mm, the bottom pan from 30 to 107 mm (half widths 187 to 194.4 mm, the sides sloping out).
Colours: the plates #969184 and the print #eeeae0 against the panel's #4c4e57 (the photograph's plate
and case in the same ratio).

## SERVICE

`docs/board.json`: the main board, component side, seen from inside the opened case (the rear at
the top), from the overhead photograph in the Ohio Sound Labs MIDI install guide (2016, the page 10
figure, 1400 x 1050). Scale 2.08 photo px a mm, from the rear jacks MIX OUT to BASS (124.1 mm on the
rear); with it the board is 340 x 335 mm. It is the panel mirrored left to right: RUN/STOP to the
slider measures 123.1 mm on the board against the panel's 123.7, the pads within a few mm, and the
two big cans sit under MIX and METRONOME VOLUME, so the keys' and pads' outlines, the LEDs, the
displays and the pots are placed from `panel.json` (board x = 346.4 - panel x, board y = panel y -
18.9). The 66 chips are traced from the photograph and named by the schematic's grid codes (rows
A-F, H, J, K; the four TIL312s at 14B-17B are on the panel's side), each with what it does on the
schematic; the ceramic discs are found in it by colour; the resistors where they are legible.
Each chip is drawn at its package's size about the traced centre: pads on the 2.54 mm grid, the
legs, the type printed along it, the silkscreen outline with pin 1's notch toward the rear (as the
photograph's print and sockets show) and the grid code under it. The sound ROMs, the program ROM
and the two RAMs sit in sockets; the RAMs are 6116s at the front of 28-pin sockets (the socket also
takes a 2817), as the photograph shows. No copper is drawn: no drawing of it exists, and in the
photograph a trace is a pixel wide.

The tom filters' corner (SM p.18: the upper right of the board) from a sharper photograph of a
unit's board (polynominal.com's Drumulator page, the SSM2044 close-up, 2000 x 1333), traced in its
own mm and scaled into the board's (1.097, from the two trimmers 67.3 mm apart in both): the two
SSM2044s (14A the mid/hi tom's, 16A the low tom's), the two 10k trimmers (RT3 under MID TOM, RT4 on
its spacer under LO TOM), the test points' pads by JPR FOR MT OSC / LT OSC, the resistor groups in
their silkscreen boxes, the ceramic discs bent over in two stacks (104 and 103 as marked), AGND's
link and the print that is legible. The resistors' values aren't legible, so they carry no colour
code.
