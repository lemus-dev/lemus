# Firmware 2.01

What `core/board.*` gives the 80C31, found by running the image (`tools/qv2run`, the probe of
2026-11-27) and reading its code (`tools/port_i8031.py`'s disassembler output kept privately).

## Image

128 KB, not scrambled; LJMP 0267h at reset in both halves, which share 0000h-17C1h. The bank switch
is a write of bit 0 to 8008h (ROMP). Byte sum D9ABh, the service manual's 2.01 checksum.

## Boot

From blank SRAM: the banner, then `PROG: Preset 00 "Concert Hall  "`. The power-up program clears
the delay memory (96 writes of zero 2,728 words apart while the pointer steps), then loads the
program; LFO registers follow. Program selection mode is DEFERRED from blank SRAM: turning the wheel
flashes the new number, pushing it loads the program.

## Keys

Key k = 4 x column + row; column c is U11 (8002h) bit 4 + c driven low, row r is P1.r. What each
brings up from the program page (to name from the panel at phase 5):

| Key | Display |
|---|---|
| 0, 1, 2 | page and block steps (from a block page: the next block, ...) |
| 3 | PROGRAM (back to the program page) |
| 4, 5 | PAGE < > (from the program page: PROGRAM SELECTION MODE) |
| 6 | BYPASS (the mute program loads; the selected one waits) |
| 7 | STORE (`STORE AT: ...`) |
| 8 | block function (`BLOCK 1 FUNCTION: REVERBERATION`) |
| 9 | routing (`ADD ROUTE FROM: ...`) |
| 10 | block parameters (`DECAY:2.70s  DAMPING HI:60 LO: 0`) |
| 11 | levels (`LEVEL TO L/R:RVB= 70%`) |
| 12 | global (`ADJUST DISPLAY CONTRAST:  6`) |
| 13 | NAME (`EDIT NAME: ...`) |
| 14 | MIDI (`MIDI CHANNEL: 1`) |
| 15 | modulation (`MOD 1 TO:RVB 1-INPUT HI ROLL OFF`) |

## Power-up keys

About 84 ms into a boot (1B2Ah) the firmware drives key column 0 low (8002h = EFh) and enters the
self-test (bank 1, D611h) if PROGRAM (P1.3) and BLOCK right (P1.0) are both down. It skips the check
when 20h.3 is set, which the RAM's initialization sets (199Fh, seen from blank RAM), so a boot from
blank RAM never enters it. PROGRAM, COMPARE and BLOCK left held reinitialize the RAM (the plugin's
first load does this).

2.01's self-test, each next one on PROGRAM and BLOCK right pressed together:
`TEST FRONT PANEL LEDS...` (one LED at a time, round again), `TEST SWITCHES AND ENCODER...` (a key
toggles its LED), MIDI (`MIDI OK` or `MIDI JACK BAD`: BAD here, nothing comes back from MIDI out),
`PROCESSOR SRAM OK` (shown briefly), optical (`OPTICAL BAD` here: not emulated), `SAMPLE HARDWARE OK`
(or `SAMPLING MOD NEEDED`), `CHECKSUM OK`. The next press leaves it (1B54h): 00D1h and 00D3h-00D6h
cleared, 20h.3 set, PROGRAM's release awaited, then on from 1841h on Preset 00. The RAM is otherwise
kept (5 working bytes differ). The service manual's list (LEDs, switches, custom characters, the ROM
checksum) is an earlier version's.

## Wheel

Each detent: the direction on P1.4 (high: down), then a pulse on T0. Timer 0 runs in mode 3 with TL0
counting T0 and preset to FFh, so a pulse overflows it and timer 0's interrupt (000Bh) takes the
step; its handler reloads TL0. A few ms between detents. The push switch is P3.5 (low: pressed).

## DSP1

`dsp1.md`. The firmware polls status bit 4 after each word, and bit 0 after each register 7 write in
its tick (a timeout there switches to the internal clock with "BAD SAMPLE CLOCK").

## MIDI

Program changes are ignored with the blank SRAM's globals (not looked into yet).

**MIDI clock** sets the tap tempo delays (TAP TEMPO MONO and the like; Alesis's notes for 1.05 say so). The handler
is at BA72, its variables in the second bank (8270h-8278h of the board's RAM):
- 0278h counts the clocks down from 24 to a beat. It starts at 0, so the first beat takes 256.
- 0274h-0275h is the last beat's length, in 256 us. A tempo is taken when two beats in a row agree within 20
  (5 ms), and it is 20 away from the last one taken (0276h-0277h): from 120, 121 isn't taken and 122 is.
- It is rounded to a whole BPM, and set in the delay **only as it is taken**. So a tap tempo delay chosen after that
  keeps its stored time as the clock goes on.
- A beat of 256 k + 1 of those 256 us is read as 256 short: BB4C stores 0101h less the beat, and 6C33 takes the low byte's
  00h as no borrow. So 91.5 BPM (0A01h) sets 102.0, on the LCD too, and 152.5 sets 183. Of the tempos from 40 to 240 in
  steps of 0.5 only those two do it.
- START, STOP and the end of the clock change nothing. A steady tone through the delay doesn't move with the clock.
- No other delay follows it: the factory presets sound the same with a clock and without.

## The glass

Line 2 of the LCD shows CGRAM characters 0-7 at fixed places (DDRAM 43h-5Fh: 0 0 1 1 1 1 1 1 2 2 3
3 3 3 3 3 4 4 5 5 5 5 5 6 6 6 6 6 7), so the custom glass's icons are CGRAM's 320 bits. Taken as one
40 x 8 bitmap, column c = character x 5 + dot (dot 0 = bit 4) and row r = the character's byte, the
meanings below were found by driving the firmware (selecting functions, types, routes and pages from
an empty program, preset 99) and checked against Line 47's video of a real unit, where every preset
the two share draws the same blocks, functions and channels.

| Bits (c, r) | Icon |
|---|---|
| (3-4, 1-7) | the program number: r 1-7 segments d c e g b f a, c 3 tens, c 4 units |
| (3, 0), (4, 0) | PRESET, EDITED |
| (0, 3), (0, 5), (0, 7), (2, 7) | fixed legends (PAGE, MIDI, DIG.IN, PROGRAM) |
| (0, 6) | the MIDI flag |
| (1, 7) (1, 5) (1, 3) (1, 1) (0, 1); (2, 6) (2, 4) (2, 2) | page numbers 1-5 and 6-8, lit for the pages the function has |
| (1, 6) (1, 4) (1, 2) (0, 2) (0, 0) | the current page's underline, pages 1-5 (6-9 not seen yet) |
| (6, 4), (6, 3) | IN L and IN R straight into block 1 |
| (6, 6), (6, 1) | IN L up to the top bus, IN R down to the bottom one |
| (6, 2) | block 1's input tapped down to the bottom bus |
| (39, 7) (39, 6); (39, 2) (39, 1) | the top bus down into OUT L and its arrow; the bottom bus up into OUT R and its arrow |
| block k: columns 4k + 3 + o, o = 0-3 | |
| (o0, r5) | the block pointer |
| (o0, r2), (o0, r4), (o1, r1), (o2, r5) | the bracket and number (a block is there) |
| (o0, r3) | the input's arrow (the block has an input) |
| (o1, r5) (o1, r4) (o1, r3) (o1, r2) | EQ, PCH, DLY, RVB |
| (o2, r4) (o2, r3) (o2, r2) | L, M, R (M always; L and R for stereo types) |
| (o2, r6) (o2, r7) | the route to OUT L: up to the top bus |
| (o2, r1) (o2, r0) | the route to OUT R: down to the bottom bus |
| (o1, r7) (o3, r7); (o0, r0) (o3, r0) | the buses' long pieces over the block and the gap after it, always lit |
| (o0, r6) (o1, r6); (o0, r1) (o1, r0) | a route passing over the block on the top bus; on the bottom one |
| (o3, r5); (o3, r2) | the top bus down into the next block's input; the bottom bus up into it |
| (o3, r4); (o3, r3) | straight on from this block's L (or M) and R into the next block |
| (o3, r6); (o3, r1) | the bus joins before the next block (seen lit with a bus route; drawn with the passing pieces) |

Found from routes set on the ROUTING page (ADD ROUTE FROM: INPUT LEFT, INPUT RIGHT, block 1's input,
block 1's mix, into block 2) and the quick routes a new block offers. The glass's own cords are
short angled pieces; the panel draws the same topology with straight ones.
