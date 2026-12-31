# RY30 firmware: what the board model rests on

Program v1.10 ('91.03.16, XJ850A0), run on `core/hd6303y`. Everything here was found by running
the firmware headless (`tools/seq`, `tools/probe`) and reading its code (`tools/dasm`); what is
inference says so. `docs/research.md` is the first survey; this file supersedes its sections 2-4.

## CPU and clock

- HD6303Y (the Y-only registers TRCSR2 and P5DDR are written at reset; vectors at ROM 1FFEA-1FFFF).
- E clock 3.0 MHz nominal, confirmed twice: MIDI runs from timer 2 (TCONR 2, one bit per 32
  matches: 31,250 baud needs exactly 3.0 MHz), and the sequencer's output compare 2 counts the tempo
  table's 2,500,000 / BPM a beat (72 counts a beat, 24 a MIDI clock), which is the displayed tempo at
  3.0 MHz (120.002 BPM at "120").
- The measured unit (YouTube aVtCQr4a-nI) runs 0.7096 % fast: both demo songs play at
  1/0.992954 of the nominal speed over 136 and 148 s (alignment residual 4 ms rms), while the tone
  generator's pitch matches the ROM within a few cents. The CPU has its own oscillator (a ceramic
  resonator's tolerance, presumably). The model runs the measured unit's clock (`core/board.h`).
  A second unit's demo songs (YouTube lqrLPPQta8U) play +0.79 % fast, in tune: neither unit runs
  the nominal 3.0 MHz.

## Memory map

| Address | |
|---|---|
| 0000-013F | CPU registers and internal RAM |
| 0200 | key matrix row select (write, active low): bits 0-1 the pads' switches, 2-5 the keys |
| 0240-0247 | ADC0808: a write to 0240 + n starts channel n, a read of 0240 is the result |
| 0280/0281 | HD44780: command/status, data (the firmware polls the busy flag) |
| 02C0-02FF | the tone generator (`core/tg.h` has the register map) |
| 0300-7FFF | 32 KB battery-backed SRAM; stack at 03FF |
| 8000-BFFF | 16 KB ROM bank: port 2 bits 2, 5, 7 drive ROM A14, A15, A16 |
| C000-FFFF | ROM 1C000-1FFFF |

Interrupts: SCI (MIDI) E7E7, output compare (the sequencer) E690, timer overflow E9E7.

## Panel

- **Keys:** columns read on port 6 bits 0-6, active low. Rows 2-5 from 0200, a fifth row on port 5
  bit 0 low. The map (`core/board.h`, `enum Key`), row:column:

  | Row | 0 | 1 | 2 | 3 | 4 | 5 | 6 |
  |---|---|---|---|---|---|---|---|
  | 2 | 6 | 5 | 4 | VOICE EDIT | PAD BANK | TEMPO | STOP/CONTINUE |
  | 3 | 9 | 8 | 7 | UTILITY | SONG | PATTERN | SENSE |
  | 4 | - (SPACE) | 0 | PAGE | ENTER (YES) | EXIT (NO) | MACRO | START |
  | 5 | 3 | 2 | 1 | PAGE+ | PAGE- | MACRO REC | CLEAR |
  | 6 (port 5) | REC | INC | > | < | DEC | | |

- **Pads:** matrix rows 0 and 1, column = pad % 6; the firmware's pads 5..0 are the top row A-F,
  11..6 the bottom row G-L. Velocity: the piezos' peak hold on ADC channel 2.
- **PARAMETER selector:** port 5 bit 1 low with the row select, bits 0-4: PITCH, DECAY, PAN,
  FILTER, BALANCE top to bottom.
- **ADC:** 0 DATA slider, 1 the control wheel (centre detent at half), 2 pad peak, 3 the backup
  battery: the power-on check (bank 1 BEC2, called from C050) shows "Change Battery" for a second
  unless it reads 84-B2.
- **LEDs:** port 5, lit high: bit 6 the beat LED by STOP/CONTINUE, bit 5 SENSE's.
- **FOOT SW:** taken as START or STOP/CONTINUE.

## State

- **ALL CLEAR:** POWER on holding 6 and STOP/CONTINUE; the LCD asks "RY30 ALL CLEAR ?" with
  "'91.03.16 [ ver 1.10 ]"; ENTER (YES) writes the factory data (preset voices, pad banks, MIDI
  setup). A new instance is that state (`Machine::factoryState`), with the SRAM filled with FF first
  (a new battery).
- **Running flag:** RAM 0942 is 1 while the sequencer plays or records, 0 once stopped.
- **Preset patterns** 100-199 play in the order the recording's chapters list them (Funk1V at 100,
  SongoC at 199); the demo songs are songs 20 and 21.

## Wave table

90 wave records in bank 0 at A269, 17 bytes apart; the firmware reads +06..+11 into the tone
generator's start, flags, loop start, end and loop end (registers D2-DD). Waves 0-83 are one-shot
drums (their ends loop a few words, mostly zeros), 84-89 single-cycle synth waves. +01..+05 hold
per-wave constants (00 30 00 13 AB on the drums) that the model doesn't need: the firmware computes
the pitch register itself.

## Tone generator

The register map is in `core/tg.h`'s header. Its decode: each register's meaning is read from the
code that computes the value and the tables it uses (the cutoff a 13-bit float that is the
one-pole coefficient), then checked by playing every voice. What the code can't settle is fitted to
the recordings (`docs/improvements.md`): the decay and attack time scales, the filter sweep's, the
resonance gain, the level step, and the lift a voice with attack 64 starts with (2.65 dB for its
first 20.5 ms; no register write makes it). The damp time (key off) isn't measurable in them.

- **Pitch:** D0/D1 is a 4.12 step a 48 kHz frame; most drum voices at their nominal pitch write
  0800 (half a word a frame: waves stored for 24 kHz), others 0700-0C00.
- **Level and pan:** F8-FB, a step below FF each. The firmware's tables don't fix the chip's step:
  the recordings do, at 1/16 octave (0.375 dB; 1/32 fits both demo songs 0.8 dB rms worse, and
  the intro's roll fades 12 dB over 30 steps on the unit). The pan pairs (ED/ED in the centre,
  00/FF hard right) then sum to a constant voltage.
- **A note** keys two channels, one per wave of the voice (masks such as 2000 and 0020).
- **Decay:** F3, 6 bits. The default kit writes 00-02 and its voices play their whole wave; the
  model takes 63 as the fastest. 0 (the voice's DECAY 63, "the longest") holds the level for 2^18
  frames, 5.46 s, then fades at 4.5 dB a second: fitted to the last sound of demo song 2 on
  recordings of two units, 0.3-0.4 dB rms on each. Whether other slow rates change after 5.46 s too
  isn't known.
- **Filter:** the firmware shows each cutoff step's frequency from two string tables (LPF: 128
  steps, "0.00" to "22.4k", ending at file offset DBF2; HPF: 115 steps to "11.7k", ending at DE31),
  next to its code tables (LPF 3437, HPF 3537; resonance 3637, 100 steps, 99 = 1EFF). They fix
  the stages: the low-pass y += G (x - y) has its -3 dB point at the shown frequency within 0.4 %,
  and the high-pass, at unity gain at Nyquist, (1 - G/2)(1 - z^-1) / (1 - (1 - G) z^-1), within
  0.4 %. How the resonance is built isn't in the code: fitted (`docs/improvements.md`).

## MIDI sync

- **SYNC CLOCK** (UTILITY, page 4 SYSTEM, JOB 01): INT or MIDI, RAM `184B` (0 or 1), the only byte
  its page writes and all the sequencer reads at a start. With MIDI the sequencer runs from
  MIDI clock, Start, Stop and Continue, and the tempo reads "Ext". The demo songs (20, 21) play on
  their own clock whatever it says.
- **Lag:** a clock's step sounds 3.0 ms after it (2.7-3.5 ms over many steps); a MIDI note 3.1 ms.
- **Song Position** is taken in song mode only; in pattern mode Continue goes on from where the
  pattern stopped (the owner's manual, MIDI data format).
- **The locate:** the main loop finds the place with the message in RAM 07E0/07E1 (F2 01) until it
  has, then clears them. A Continue before then is lost: the unit stays stopped. Found by RAM
  diffs through a locate (`tools/seq`, `ram:`), and timed against Continue at every half
  millisecond: 07E0 clears inside the window where a Continue starts working, every time. The
  locate takes 5 ms near the top, 9-21 ms at measures 40-151 of a song of 2-measure parts, 11-31
  ms with 1-measure parts; a Stop just before adds 3-10 ms.
- After Stop the firmware needs no more clocks.

### Playing patterns from notes

SYNC: PATTERN (`core/patternplayer.h`) does what a sequencer on MIDI IN would: Stop, a program change that picks the pattern, Start, and
the first clock 32 ms after the note. What the firmware needs for that, measured on it with 100 random patterns (one to four bars of 1/4 to
8/4 and 1/8 to 16/8, events on any clock, up to 760 bytes, some empty) and the presets, at 60-300 BPM, from five states of the panel
(2026-12-31, version 1.10; 7,500 sessions of ten notes, 1,283,000 steps right, nothing stored changed).

- **State.** `0942`: it runs. `0943` 1: clocks are taken (set at a Start or Continue, 0 at a Stop). `0945`: the pattern, `0946`: the next (FF none), `07D0` 1:
  `0946` was just picked. `0A75`: what it is at (0 the pattern pages, 1 a song's, 2 UTILITY, 3 a pattern playing or just stopped, 4 record standby,
  5 a real-time recording, 6 a step recording, 7 a song playing, 10 a song being edited), `0A76` a job, `0A77` the page. Over that: `90` a page number asked for, `93` a
  voice's or pad bank's page or a message, `0A55` a macro's menu, `0A56` a macro being recorded. Rows 2-6 of the keys as last seen: `41`, `45`, `49`, `4D`, `51`.
- **Picking.** A program change on the PTN channel writes the pattern to `0946` and 1 to `07D0` (DBF9-DC0B); the player writes the two itself, so that it works
  whatever UTILITY's MIDI jobs are set to and all 200 can be reached. The main loop then goes to it, in 1 to 12 ms, or with a pattern running keeps it for that one's end.
  It looks at a Start before it looks at a pick, so the pick has to be done first. With a pick, a Stop before it and a Start after it take 4 to 30 ms,
  half of them under 24 (1 in 20 more, up to 60, where another note's pick was under way).
- **Patterns.** A directory at `3A6A`, four bytes each: the data's place after `3BFA` (bit 15: there is some), the time signature's code (0-7 n/4, 8-23 n/8, from 24
  n/16), and quantise and bars (bits 2-4 and 0-1, bars less one). The data: the clocks to the next event (bit 7 set; two bytes over 127), then
  up to eight sounds (voice, velocity; velocity's bit 6: a byte follows that says which of five settings come after it), and so on to the pattern's exact length. `147E`: where the data
  ends. The presets the same in ROM bank 5, at 8000 and 8190. An event's address is in `09AF` as it plays. A pattern is looked up as it is picked.
- **Place.** `09B1`: clocks into the pattern, `09B9`: its length (24 a quarter note). It goes over to the next pattern as it deals with the last clock of the
  one before (D3DE-D48B). `1481`: the tempo; a preset picked brings its own.
- **Ways out.** PATTERN leads back to the pattern pages from most places; EXIT closes what is over a page, STOP ends a recording and a song's edit. A
  tape save (CASSETTE SAVE, two minutes) and a bulk dump take no keys until they are done.
- **Sounds.** It plays a step's sounds one after the other, 2.3 ms each, so the last of an eight-sound step comes 19 ms after its clock.

## Open

- The test mode (DEC + PATTERN + PERC 2 at power on, per a repair blog): not entered yet.
- Cassette (TAPE IN/OUT) and the card slot (wave and data cards): not modelled.
- The registers the firmware writes once and never changes (C4/C5, C8/C9, CA; F1, F2, F4-F7):
  kept, no effect modelled.
