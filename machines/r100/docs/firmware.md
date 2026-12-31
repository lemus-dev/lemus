# Firmware

## M50734

The CPU is a Mitsubishi M50734SP (740 family, no internal ROM or RAM). Core: `core/m50734.*`,
with the instruction bodies in `core/m740_ops.inc` made by `tools/port_m740.py` from MAME
(commit 2f06cdd2: m6502/m740 by Olivier Galibert, m50734 by AJR). Data sheet: Mitsubishi 1989
single-chip 8-bit data book, M50734SP/FP, pages 2-625 to 2-662
(`private/docs/datasheets/mitsubishi-1989-single-chip-8bit.pdf`, PDF page = book page + 43).
Check: `tools/cputest/main.cpp` (CPU self-check, then the firmware's boot).

### Memory map and interrupts

- SFRs at 00DA-00FF; 00D0-00D9 are reserved and can't be used (Fig. 1 p2-628; notes p2-655).
  Everything else is external.
- Vectors (Fig. 1 p2-628): FFFE reset, FFFC _INT2, FFFA RI or _INT1, FFF8 timers 1-3, FFF6
  HE/VE, FFF4 timer X/CNTR and BRK. Table 1 (p2-631) has _INT1 at FFFC and "R1 or INT1" at FFFA;
  Fig. 1 and the firmware's FFFC handler (E8A4 clears ICON1 bits 2-3, _INT2's) put _INT2 at FFFC.
  MAME agrees with Fig. 1.
- BRK has the lowest priority (p2-630), so FFF4. MAME sends BRK to whichever interrupt vector
  was last set up; the core uses FFF4.
- ICON1 is 00FF, ICON2 00FE, ICON3 00FD (Fig. 1). `tools/dasm740.py` labels them the other way
  round (ICR1 = $fd, ICR3 = $ff), following MAME's array order.
- Reset (Fig. 22 p2-646): port directions 00, ICON1-3 00, timer X 0200, timer W FF (WDout low),
  P0 function 00, P2/P3 function bits 7, 6, 2, 1, 0 cleared, A-D control bit 2 set, UCON 00,
  processor status I only. MAME's reset leaves the T bit set in P while it decodes in the normal
  state; the core clears T.

### UART (not in MAME)

- Registers (p2-639 to 2-642, Fig. 14): 00E4 transmit shift register (written; no transmit
  buffer), 00E5 receive buffer, 00E6 UCON, 00E7 USTS (read only). Timer B, the baud rate
  generator, is 00FB.
- UCON: b7 RE, b6 TE, b5 unused, b4 RIE, b3 timer B source (0 = f(Xin)/8, 1 = f(Xin)/32),
  b2 even/odd parity, b1 parity on, b0 8/7 data bits.
- USTS: b0 RI, b1 TI, b2 PE, b3 FE, b4 OE.
- Baud rate = f(Xin) / (8 or 32) / (B + 1) / 16.
- TI: cleared by a write to 00E4, set when the stop bit has been sent. There is no transmit
  interrupt: only RI interrupts, through FFFA with _INT1.
- RI: set when the stop bit is taken in. RI, PE, FE and OE are cleared by RE = 0 or by a write
  to 00E5. OE is set when a character arrives while RI is 1.
- The data sheet doesn't say: TI's state when TE goes to 1 (core: set at once); whether an
  overrun keeps the old byte (core: the new byte replaces it); the sample point (core: RI in the
  middle of the stop bit, 9.5 bit times after the start edge for 8N1).

### Other differences from MAME

- Timer X pulse output mode (01) toggles CNTR at each underflow (Fig. 6 p2-633, p2-634); MAME
  doesn't drive CNTR. Event count mode (10) counts CNTR edges; MAME doesn't count them.
- Watchdog (p2-635): a 10-bit prescaler then timer W (00FC, reset FF); WDout goes high when timer
  W reaches 00 and stays high until reset. MAME has no WDout.
- BUSYout is set on _INT1's falling edge (p2-626); MAME sets it on the rising edge.
- Writing a timer 1-3 latch while it runs: MAME times the first period as data x prescaler; the
  core uses data x (prescaler + 1), as the counters run.
- DME (P0 function bit 5): the data sheet doesn't say which accesses assert it. MAME, and the
  core, assert it only on the data access of (zp),Y instructions.
- P0 function register 00F5 (Fig. 23 p2-648): b2 CNTR, b3 BUSYout, b4 STBout, b5 DME, b6 TxD.
  P2/P3 function register 00ED (Fig. 24): b0 PWM, b1 Sclk, b2 timer S source (f/64, f/16),
  b7-b6 P2 phase outputs.
- MAME table entries kept as they are: dm740 uses the 6502's sbc_zpx at F5 and jmp_ind at 6C,
  and the nop_* forms do their dummy reads.

### How the R-100 sets it up (rev C, reset at A129)

- UCON D1 (RE, TE, RIE, 8 bits, no parity, f(Xin)/8), timer B 01: 8 MHz / 8 / 2 / 16 = 31,250
  baud. P0 function 44 (CNTR, TxD). MIDI out waits on TI (`bbc 1,USTS` at DBF1, DC1B); the RX
  handler (E6C7) reads 00E5 and writes it back to clear RI.
- ICON3 01: timer X pulse output, reload 00D0, so P02 carries a 1196 Hz square wave from boot on.
  The firmware also loads 0068 and 0012 (9E98-9EAC, D37E-D40E). Where P02 goes on the board is
  open.
- ICON2 05: the timer 1 and 2 interrupts. Timer 1 (PRE1 09, T1 F9): 10 x 250 x 4 cycles = 5 ms;
  its handler (CE52) reads the touch sensor. Timer 2 (PRE2 18, T2 D9, also kept at 0320/031F):
  25 x 218 x 4 = 21,800 cycles = 10.9 ms. Timer 3 (PRE3 00, T3 C8) runs without its interrupt.
- Timer W is never written: WDout goes high 0.52 s after reset and stays high, so it can't be
  wired to reset.
- Bit 5 of 4186 (MB63H158) set at reset makes the firmware rewrite two 128-entry tables and
  a 24-entry one (A13C-A1B3); that matches the errata's ERASE-at-power-on reset of the MIDI key
  settings, so the bit is likely ERASE.

## The board as the firmware sees it

Decoded by running revision C (tools/seq, `--ports`, `--pcm`) and reading the code
(`tools/dasm740.py`); the same holds for revision B.

### Sensor (MB63H158)

- `4180h + row` (rows 0-6, the HC138's Y0-Y6): eight contacts, bit 0 = KS1 .. bit 7 = KT4, 1 =
  closed. `4100h + pad`: the pad's velocity, 7 bits (127 hardest). The firmware reads each twice
  and keeps the second.
- Rows 0 and 1: pads 1-4 (BD, SD, TOM HI, TOM MID) and 5-8 (TOM LO, HH, RIDE, CRASH); the low nibble
  is each pad's first contact (KS), the high nibble its second (KT), which is the hit. A pad's
  velocity is set before its contacts close (`Board::setPad`).
- Rows 2 and 3: COMMAND SELECT 1-4 and 5-8. Bits 0-3 the rockers' lower halves, bits 4-7 their
  upper halves (1U raises MULTI LEVEL's value, 1D lowers it).
- Row 4: the keypad 0-7. Row 5: 8, 9, the keypad's down and up keys, TEMPO, TIMING, TAP/ENTER/REPEAT
  (bit 6). Row 6: START, STOP, GROUP SELECT, MULTI, INST. SELECT, ERASE/NOTE (bit 5).
- The sound a pad plays is pad | `$029D` (the group: 0, 8 or 16).

### LEDs

Port pins, lit when high:

| Pin | LED |
|---|---|
| P1 bits 3, 2, 1, 0 | PATTERN, SONG, CHAIN, FUNCTION |
| P1 bits 4-7 | LEVEL, SENS, TUNE, PAN |
| P2 bits 3, 4, 5 | INST. SELECT's three |
| P2 bit 2 | PLAY BACK |
| P2 bit 1 | REC. |
| P2 bits 6, 7 | NOTE SELECT's two (quarters, triplets): one or the other in step record, ERASE/NOTE swaps them (EA76: `eor #$C0`); EB6C picks bit 7 for a note value from 8 up |
| 4300h latch bit 7 | TEMPO (below) |

Not yet traced: SAVE/LOAD. P2 bit 0 pulses around a delay at 6749-6793 (the tape or the cartridge,
not an LED).

### The 4300h latch

U23 on the CPU board, write-only, the firmware's copy in `$6C` (set through D044 `ora`, D04E `eor`,
D047 store). What each bit drives is from the schematic (SM p5, `docs/circuit.md`):

| Bit | Drives | What the firmware does with it |
|---|---|---|
| 0 | TAPE OUT, through Q1 (most likely) | toggled with bits 1 and 2 (D3F5, `eor #$07`) on the TX timer (reloaded $D0 or $68), 24 a beat |
| 1 | DIN sync's clock (J8-3) | the same while running; alone every 10.9 ms while stopped (D3D3, D41F) |
| 2 | CLOCK OUT (C36 to J7-4) (most likely) | toggled with bits 0 and 1 while running |
| 3 | DIN sync's start/stop (J8-4) | high while running |
| 4 | MET.1, the metronome's accent (12.5 kHz) | set with bit 5 on each bar's first beat |
| 5 | MET.2, the beat (10.2 kHz) | set by D042 (`#$20`) every beat; bits 4 and 5 cleared 3 ticks later (D10F, counter `$051E`): 10-17 ms |
| 6 | TRIG OUT (J7-3) | a 4-tick pulse when the sound played is the TRIG OUT sound `$0551` (DD33, counter `$0552`) |
| 7 | the TEMPO LED, lit while 1 (through U32, an HC04) | a 62 ms pulse from 2.3 ms before each bar's first beat (D3AB from `$A6` bit 7, 16 ticks of `$C2`) |

CONT OUT (J8-5) comes from U25, not this latch.

### SYNC

The SYNC command's setting is zero-page `$B8`: bit 7 EXT (0 INT), bits 0-3 what EXT follows, one bit
each: MIDI, TAPE, DIN, CLOCK. It comes as `01`, INT with MIDI chosen. For EXT on MIDI, setting the byte while the
sequencer is stopped is enough: the next start follows the MIDI clock (50 sounds
in 8 s on INT at any tempo; 38 at 90 BPM and 75 at 180 on EXT). For INT it isn't. The unit's own clock is timer X's
interrupt, which the firmware leaves off from its first tick on EXT (CEA3), and only the command's page (9E8C-9E9B) and a power-on
turn it back on: with the byte alone START runs and nothing plays. `Board::setMidiSync` does what the page does.

### Playing patterns from notes

SYNC: PATTERN (`core/patternplayer.h`) does what a hand on the panel and a sequencer on MIDI IN would: CALL PATTERN, the pattern's
digits, Stop and Start, the first clock 50 ms after the note. What the firmware needs for that, measured on it with 100 random patterns
(one to four bars of 1/4 to 7/4, events on any tick, some empty) at 60-300 BPM, from five states of the panel (2026-12-31, revision C;
12,500 sessions of ten notes, 1,199,000 steps right, nothing stored changed; B the same over 3,000). Addresses are revision C's, the RAM's are B's too.

- **State.** `54` bit 7: it runs. `A4` bit 7: MULTI is over the page, `A6` bit 7: TEMPO; digits do nothing under either. `B9` bit 7: a clock or a
  Start the timer hasn't dealt with. `BA`: the pattern. `C3` bits 7 and 6: a Start and a Stop the panel hasn't dealt with; `03DD` bit 6, `C1` bit 7, `B7` bit 6:
  a Stop on its way. `CB`, `CC`: the page and what it is at (0/00 CALL PATTERN, 0/20 PLAY, 1/60 a real-time recording running, 2/50 a step recording,
  08 on a song's, 10 on a chain's, 18-1F the functions, any/F0 ERASE READY, 08 or 10/50 the end of a song or chain); `0224`, `0225` the same once in use: a
  message (ERASE CANCEL, END) takes no keys and no Start for 1.5 s. `02A6` bit 7: a Start is taken. `0231`: the next pattern, `0232`: a digit was
  typed. `02AE`-`02B4`: the rows of keys as last dealt with (STOP's `030C`). `031D`: the tempo.
- **Patterns.** A directory at `0840`, two bytes each (low, high); `09E6` where the data ends. A pattern: its number, bars, beats, their note value, a
  bar's length (ticks, 48 a quarter note; whole notes), its quantise and a 0; then an event each sound (tick, velocity, sound, level and pan), `C1` at a
  whole note's end inside a bar, `C2` or `C3` at a bar's, `C4` at the pattern's. Where it is: `0326`-`0328` (tick, whole notes, bar), of `0324`, `0325`
  (a bar's length) and `032F` (bars).
- **Keys.** A press counts the first time it is seen; two new keys in one scan are both ignored. Two digits take up to 47 ms with the Stop before them (it takes 10
  ms, the page 7 more). As it runs digits count too, at PLAY. A second Stop or STOP starts a recording again, and a step recording takes none from MIDI,
  only the STOP key.
- **Clocks.** The firmware looks for them every 5 ms, so a sound comes 0.9-7.4 ms after its clock. It goes over to the next pattern as it deals with the last clock of
  the one before; the player holds that clock back until the digits are in. An event on a whole note's last tick never plays on MIDI clock.
- **Its own races,** each with a real sequencer too: a Stop in the few microseconds its timer reads and clears `03DD` is lost (about 1 in 600; the player sends
  it again). A Start or a clock that comes as one tick of the timer interrupts the one before counts twice (a Start about 1 in 30,000: the pattern
  is a clock or two early to its end). The panel misses about 1 Start in 100,000 and stays at CALL PATTERN.

### LCD

Data from the latch at `4200h`; RS on P0 bit 3, E on P0 bit 4, written on E's falling edge. The
ports start as inputs at their pulls (P0 = 20h, P3 = 02h), so E is low at reset: a port that
started high would make a false falling edge and an early command that MAME's function-set rule
then holds against the real 38h.

### PCM chips

Voice v at `4000h + 8v`:

| Offset | Meaning |
|---|---|
| +0 | pan in the high nibble (8 centre, 1-15 = -7..+7), bit 3 STEREO, bit 2 INDIV, bit 0 start. Written twice: pan << 4, then with the routing and bit 0 (bit 1 clear). The routing is the sound's OUTPUT setting: BOTH 0Ch, STEREO 08h, INDIV 04h (table at 07E2h, strings at 511Ah) |
| +1, +2 | start and end page (end 00 = the ROM's end) |
| +3 | level, 00-7Fh |
| +4, +5 | pitch step, 4.12 (1000h = the sample's own pitch; TUNE -8..+7 from the table at E4C1h) |
| +6 | written with 8v (unknown) |

`4007h` = FFh at reset. The level (DC6F-DCDE): LEVEL 0 gives 0; LEVEL 1 the sound's floor
(DD42h + sound); otherwise 7Fh - (2(15 - LEVEL) + `$0308`). `$0308` (DD5D) is (127 - velocity)
times SENS's four bits, highest first, each half the last (127 - velocity, then halved, ...), the
sum halved: about (127 - velocity) x SENS / 16. 6Fh and over becomes 7Fh, under 10h becomes 0, never
under the floor, capped at `$0222`. The factory state has SENS 8 (the MULTI SENS page): a velocity of
1 takes 63 off.

### Memory as it leaves the factory

`Machine::factoryState`: POWER on with ERASE held (bit 5 of `4186h` at reset: the table setup at
A13Ah, which sets the OUTPUT table to BOTH and the MIDI note table), then ALL MEMORY ERASE (1D held,
ERASE: "ALL MEMORY / ERASE READY"; TAP/ENTER: "ERASE SURE?"; TAP/ENTER again), then a power cycle.
It comes up on "CALL PTN 00. / BAR 01 04/04". From zeroed RAM (no setup) it shows "BAR 75 55/64"
and MIDI notes play nothing: the note table is empty.

With Kawai's factory settings SysEx (`R100.syx`, `Machine::factoryDump`), the demo then goes in
through MIDI IN: GROUP three times (the FUNCTION group), COMMAND SELECT 5 up ("SYSTEM EXCLUSIVE
OFF"), ">" (ON), TAP/ENTER ("DATA DUMP CH: 1"); the unit takes a dump on that screen and shows
"RECEIVED" (TAP/ENTER again is "READY", and then sends its own). Then GROUP, "<" (SYSTEM EXCLUSIVE
back OFF) and a power cycle: "CALL PTN 00. / BAR 02 04/04".

Where the memory goes (rev C, as seen after dumps): word pointers to the patterns at 0840h (100),
the songs at 0908h (100) and the chains at 09D0h (10), FFFFh for an empty one; 09E4h points past
the last; the data from 09E6h, patterns first, then songs and chains. The 16 KB SRAM ends at 3FFFh.

### Data dumps

ALL DATA DUMP (owner's manual p83): F0 40 0n 21 02 01, then 10h, the pattern data, 20h; 11h, the
song data, 21h; 12h, the chain data, 22h; F7. Each data byte goes as two, low nibble first. An empty
song is 31h and its number, an empty chain 32h and its number. Our unit's dump of an erased memory
is 2,233 bytes; Kawai's factory file is 18,811.

A song record in the dump, as Kawai's file has them: the song's number, its step count, 00, the
first step's pattern, the name (16 characters), three bytes (00 27 00 for most), then four bytes
a step (the pattern first), and D0h to end it; a song with an overdub follows its steps with
10-byte D1h/D2h events. In Kawai's file song 04 (MEATY) ends on a step of pattern FF and runs on
into about 2.3 KB of stale memory: the firmware (rev B and C) takes every pattern and songs 00-03,
then shows ERROR in that song, at full and at a third of the cable's pace.

### MIDI

From the factory state notes on channel 10 play the sounds by the firmware's table, which the ERASE
power-on sets up: the owner's manual's factory chart (13.6, 13.8). At the sounds' own pitch: 38 BD1,
36 BD2, 37 BD3, 40 SD1, 41 SD2, 39 SD3, 42 CLAPS, 44 HH CLOSE, 46 HH OPEN, 45 TOM HI, 48 TOM MID,
52 TOM LO, 49 CRASH 1, 51 CRASH 2, 54 RIDE 1, 56 RIDE 2, 58 CHINA; the notes between play the same
sounds at other TUNE settings, and 53-91 the rest of the kit (CONGA, SHAKER, AGOGO, COWBELL,
TIMBALE, TAMBOURINE, CLAVES). Each plays about 5 ms after its note on (the next 200 Hz sensor
tick).
