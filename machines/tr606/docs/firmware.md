# TR-606 CPU board and firmware: I/O map, RAM, timing

Sources: *Roland TR-606 Service Notes* (S1; page 2: the uPD650C pin table, page 4: the CPU board
and switch board schematic, page 8: adjustments), MAME's `roland_tr606.cpp` (a stub: CPU, clock
and ROM only), and runs of the real ROM on `core/machine.cpp` scripted with `tools/tr606seq`,
checked against the owner's manual (S4). Everything marked *verified* was confirmed by the
firmware doing what the manual says with that wiring. Grid references are S1's ("p4 R-33").

## Hardware

| Item | Value | Source |
|---|---|---|
| CPU | NEC uPD650C-128 (IC4): CMOS uCOM-43, 2000x8 mask ROM, 96x4 RAM | S1 p2, p4; MAME |
| CPU clock | T1 (TI S74230) LC oscillator, IFT1 set for 2.2 us at TP-1: 454,545 Hz, 4 clocks a machine cycle | S1 p8; MAME |
| Interrupt | IC1 Schmitt RC oscillator, TM-1 set for 1.8 ms at TP-2 | S1 p4 B-14, p8 |
| ROM | `d650c-128.ic4`, 0x800 bytes, CRC32 `eee88f80`, SHA1 `ae605ce2b95adc2e0bacde3cd7ed0f39ac88b981` | MAME `tr606` |
| Pattern RAM | 2 x uPD444C (IC7, IC8), 1024x4 static CMOS, battery backed | S1 p4 |
| Tempo clock | IC1 Schmitt RC oscillator (VR1 TEMPO 1 M C, TM-2, R12, C8) halved by IC2a: 24 a quarter note at TP-3, 8 ms at FAST, 65 ms at SLOW | S1 p4 A-2, p8 |

The CPU core is the TR-808's port of MAME's uCOM-4 core (`core/ucom43.*`, BSD-3-Clause, hap).

## Port map

| Port | Dir | Function |
|---|---|---|
| PA0-3 | in | Switch codes of the selected column; with no column selected, the status lines (below) |
| PB0-3 | in | Step keys of the selected column (SW8-SW23): key k is column (k-1)/4, row (k-1)%4 — *verified* |
| PC0-3 | I/O | RAM data |
| PD0-3 | out | RAM address (the pattern) |
| PE0-3 | out | RAM address and bank (below), **and instrument data CH, OH, CY, HT**; PE0 also the PATTERN GROUP LEDs |
| PF0-3 | out | RAM address (the step), **and instrument data LT, SD, BD, AC** — *verified* |
| PG0-3 | out | Step LED rows (Q403-Q406), with PH as columns — *verified* (the selected pattern, the steps of the selected instrument and the running step light as the manual says) |
| PH0-3 | out | Matrix columns through Q407-Q410, active low; all high selects the status gate |
| PI0 | out | RAM write: high writes (Q412 inverts it into the RAMs' /WE) — *verified* |
| PI1 | out | RAM chip enable, decoded by IC6 with PE2-3 |
| PI2 | out | The trigger: high about 1.15 ms each step with the instrument data on PE/PF — *verified* |

The S1 p2 table titles itself "uPD650C-085", the TR-808's CPU; its content is the 606's.

### Switch codes (PA, by column) — verified

The rotary switches' commons sit on the matrix's columns (D404, D406, D405 on p4) and their
positions share three encoding lines: one into PA0 (D15), one into PA1 (D14), one into both
(D13, D16); HT, CY, OH and CH add PA2 (D17-D24). The firmware's reading of each was checked by
writing patterns: every instrument lands on its own RAM bit.

| Column | Switch | Codes |
|---|---|---|
| PH0 | MODE (SW4) | PATTERN PLAY 0, PATTERN WRITE 1, TRACK PLAY 2, TRACK WRITE 3 |
| PH1 | PRE SCALE (SW2) | 1 0, 2 1, 3 2, 4 3 |
| PH2 | TRACK/INSTRUMENT (SW3) | AC 0, BD 1, SD 2, LT 3, HT 4, CY 5, OH 6, CH 7 |
| PH3 | keys | CLEAR (SW5) PA0, FUNCTION (SW7, drawn "BAR") PA1, PATTERN GROUP I/II (SW25) PA2 |

### Status lines (PA, no column selected) — verified

| Bit | Line | Found by |
|---|---|---|
| PA0 | RUN, a level (the RUN/STOP button's flip-flop, the footswitch, DIN pin 1) | the sequencer runs only while it is high, and stops when it falls |
| PA1 | TAP (the TAP button, DIN pin 4) | tap programming writes the selected instrument at the running step |
| PA2 | not yet known (IC3's third gate, from Q7) | steps take 6 clocks either way |
| PA3 | TEMPO CLOCK, 24 a quarter note | at 120 BPM and 24 clocks a beat, scale 1 steps every 125 ms (16ths) |

## RAM

IC6 (HD14011BP) decodes the chip enable from PI1 and PE2-3: IC8 while PE2 and PE3 are both high,
IC7 otherwise. Both share PF0-3, PD0-3 and PE0 on nine of their ten address pins (p4); the tenth
(pin 15) is PE2 on IC7 and, on IC8, Q12's collector: Q12 (PNP, emitter on PE1) has its base on
82k resistors to PF1, PF2, PF3 and PE3 (and D25/R47 to PE2), so it conducts with PE1 high unless
PF1-3 are all high (its base then rises within a junction of the emitter). `Machine::ramAddress`
does the same.

Pattern data — verified by writing each instrument on its own:
- a step's AC, BD, SD, LT bits (PF3-0's order) in IC7 at PE2 low, its HT, CY, OH, CH bits (PE3-0's
  order) in IC7 at PE2 high, the step on PF, the pattern on PD, the group on PE0;
- the pattern's scale and last step in IC8 (cells `1.00e`, `1.00f` for pattern 1: 5 and 15 after
  setting scale 1 and 16 steps with FUNCTION). The scale's codes are 5, 2, 7 and 3 for scales 1-4,
  the last step's is the step - 1 (checked for each scale at last steps 4, 12 and 16, on group II's
  pattern 5 too: `0.140`, `1.14e`, `1.14f`). In IC7 a step's nibble is AC 8, BD 4, SD 2, LT 1, and at
  A9 HT 8, CY 4, OH 2, CH 1.
- CLEAR (with a pattern's key) clears its steps but leaves its scale and last step: the pattern
  runs at those until FUNCTION sets new ones.

## Timing

- The trigger (PI2) is high for 1.15 ms; the firmware sets the step's data on PE/PF 0.4-0.65 ms
  before it rises and returns PE to its idle value 0.16 ms after it falls. Between steps PE idles at
  0xC (the CY and HT lines high) and PF bursts briefly during RAM reads, with the trigger low.
- Key presses need about 100 ms: shorter taps can be missed (the firmware scans the matrix
  between its other work).

## Playing patterns from notes

SYNC: PATTERN (`core/patternplayer.h`) does what a hand on the panel and a DIN sync master would: RUN low, MODE on PATTERN PLAY,
PATTERN GROUP if it is on the other one, the pattern's key, RUN, the first clock 26.5 ms after the note. What the firmware needs for
that, measured on it with random patterns of every length and scale at 60-300 BPM, from eight states of the panel and with TM1 and T1 at
both ends (2026-12-30; 64,800 sessions of ten notes, no pattern wrong and nothing stored changed). In addresses of the CPU's own RAM:

- **State.** 00-03: the SELECTOR keys down, a bit each; 07 bit 2: PATTERN GROUP down; 04: MODE (PATTERN PLAY 0, WRITE 1, TRACK PLAY 2,
  WRITE 3); 09 bit 0: the group; 0B bit 0: RUN, bit 3: the clock; 12: the pattern picked; 22: the one that plays; 20: the clocks it
  has had of a step; 21: the step.
- **Stopped**, GROUP and a number pressed together are both taken in 1 to 16 ms, one key in 1 to 14. A GROUP pressed less than about 4 ms after
  the 606 saw RUN fall is dropped: it still counts as playing. A number pressed less than 8 ms after it saw the last key up can
  be lost (a third of them right after). MODE is seen within 7.5 ms.
- **RUN** 4.5 ms before the first clock. The clocks sent at once, to catch up, stay high and low for 3.2 ms each: at 2.2 ms it missed
  some with TM1 at its slow end.
- **While it runs** GROUP does nothing, and a number counts from the pattern's end if it goes down 3 clocks before that, 5 at 300 BPM.
  The player presses it 2 clocks and 26 ms before.

## Tracks, D.C./D.S. and FUNCTION — verified

Checked against the owner's manual (S4: Basic Course "Composing the Rhythm Track" and "Playing the
Rhythm Track", the Advanced Course's control descriptions, "Track Memory", "The D.S./D.C. Function",
"Bar Selection Within the Track", "Step & Scale") with `tools/tr606seq` (each bar told by its
pattern's step 1; `ledscan` for steady and flashing LEDs). `tr606plugintest` repeats the main ones.

- TRACK WRITE. Stopped, CLEAR goes back to bar 1, TAP moves on a bar, PATTERN GROUP picks the
  track's group (one a track). Running, the bar repeats; a SELECTOR key (or two, a chain) queues a
  pattern that takes over at the end of the bar; TAP (WRITE/NEXT) writes what is playing and moves
  on by its length (a chain of four, four bars); CLEAR or PATTERN GROUP before TAP makes the bar the
  D.C. or the D.S. (sign) bar, one of each a track (a new one replaces the old); after the D.C. bar
  the track is back at bar 1.
- TRACK PLAY. From bar 1 after CLEAR, to the D.C. bar and round again from bar 1. TAP jumps to the
  sign bar once the bar playing ends (in the bar before the sign it changes nothing; a chain's bars
  count one by one). CLEAR while running does nothing. The track's group comes up by itself;
  PATTERN GROUP does nothing.
- FUNCTION in the track modes. Held, the step LEDs show the bar: the hundreds (keys 11 and 12, "100"
  and "200") and the tens lit, the units flashing (key 10 is "0"); running, the bar playing. Held
  while stopped, the keys enter a bar ("100", "1", "5": bar 115, as the manual's example lights it)
  and RUN plays from there. CLEAR or PATTERN GROUP pressed while it is held shows the D.C. or the
  sign bar; CLEAR alone resets to bar 1, and in TRACK WRITE PATTERN GROUP pressed first switches
  the track's group (the firmware acts on its press), so FUNCTION goes first. With a bar selected in
  TRACK WRITE, FUNCTION released and held again with key 15 (DEL) takes the bar out, with key 16
  (INS) doubles it; the bars after it, the D.C. bar too, move along.
- Long songs. A track past 64 bars runs on into the next one's cells (a song written from track 6
  keeps its bars 65-70 in track 7's); track 8 holds 256 (132 written and read back, from bar 115
  too). The other tracks and the patterns are left as they were.
- FUNCTION in PATTERN WRITE, running: it stores SCALE (a step a quarter note divided by 4, 8, 3 and
  6: 62.5, 31.25, 83.3 and 41.7 ms at 240 BPM), lights the first step of each beat (1 5 9 13; 1 9;
  1 4 7 10 13 16; 1 7 13) and takes a key as the last step. Stopped, it does nothing. In PATTERN
  PLAY, TAP while running starts the pattern again from step 1 (STEP RESET).

Where the firmware keeps them (IC8, as `tr606seq` prints addresses: Q12, PE0 and PD3-0 the row,
PF3-0 the column): bar n of track t in row n - 1, column t - 1 for tracks 1-7 (64 rows), columns 7
on for track 8; a bar holds its pattern, 0-15. Each track's D.C. bar (bar number - 1, eight bits)
in column C of rows t - 1 and 16 + t - 1, its sign bar in column C of row 32 + t - 1, and its
pattern group in column D of row t - 1 (0 for group I, D for group II). Columns E and F of rows 0-31 are the patterns'
scales and last steps.

## Open

- PA2's meaning.
- The TEMPO knob law (VR1's C taper), from recordings at known settings.
