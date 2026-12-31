# SP-12: research

The target is the **E-mu SP-12 Turbo** running **OS 2.6** (the last, 1/20/87), main board
S-7800-001 as the service manual draws it, front panel Rev 2.A (the dynamic buttons on the panel,
the "B2" program ROM). Plugin `em-drums-12`, code `E12d`. Tier 1-2: every input is public except the
µC's sequencer PROM (IC67), whose order of steps is inferred (below).

The transcriptions are in `circuit/`: `cpu.md` (clocks, memory and I/O maps, interrupts, the panel),
`uc.md` (the playback microcontroller), `soundmem.md` (sound memory, sampling), `analog.md` (DAC to
MIX OUT). Each cites sheet, part and pin.

## Blocks

### Clocks
Facts: Y1 20 MHz; /3 = 6.667 MHz into a 74HCT163 pair; the Z-80, CTC and SIO run at 3.333 MHz;
one µC state = 600 ns, a channel slot = 8 states, a frame = 8 slots = 38.4 µs = **26 041.67 Hz**
(`cpu.md` 1.1, `uc.md` 2). The owner's manual's 27 500 Hz doesn't fit the drawing (it would need
21.12 MHz); the service manual's "Z-80A at 3.3 MHz" fits 20 MHz. Recommendation: 20 MHz, 26 041.67 Hz.

### CPU and firmware
Facts: Z-80A; 0000-3FFF SP12 A, 4000-5FFF SP12 B, 6000-FFFF RAM (Turbo: all of it); IM 2, I = 00,
daisy chain SIO then CTC; CTC ch0 the 1.2288 ms housekeeping tick; ports in `cpu.md` 3.3.
Recommendation: MAME 0.250's z80 core (BSD-3), ported by `tools/port_z80.py`; it passes zexdoc and
zexall (`sp12z80test`). CTC and SIO written after MAME's (`core/ctc.h`, `core/sio.h`), by the byte
for the SIO.

### The µC
Facts (`uc.md`): a TTL state machine, not programmable: a 64 x 24-bit register file (8 channels x 8
fields, 16.8 fixed point), a 24-bit adder whose other operand is the pitch byte IL:
step = (IL + 1) / 128 samples (the firmware's pitch table gives exact octaves at 3F/7F/FF), a carry
flag as the only end-of-sound signal, a 32-byte PROM (IC67) sequencing 8 states a slot. Field
meanings from the firmware: 0 length counter (counts up by the step), 1 address, 2 counter reload,
3 loop address, 4 pitch; 7 is the CPU's sound-memory address. Voices never stop: the firmware parks
them on a 3-sample loop at level 0.
Disagreement / gap: IC67's contents are unread, so the order of the steps inside a slot (when the
CPU write lands, whether the address latched in a reload slot is the old or the new one) is
inferred: `uc.md` 4.6 gives one order that fits every constraint, and `core/board.cpp` follows it.
Recommendation: that order, flagged; loop points and the first sample of a sound may be one step
off. A read of IC67 settles it.

### Sound memory
Facts (`soundmem.md`): banks of 64K samples by SMA18-16; banks 0-1 the factory ROMs (MS high byte,
LS low nibble: even address the low nibble, odd the high, checked on the images); banks 6-7 the
sample RAM (standard: bank 7 0000-7FFF; Turbo: banks 6 and 7 whole). The CPU reaches it through
ports 40h/41h once a frame (-WAIT); in sample mode an IN from 41h writes the SAR's word.
Recommendation: as drawn; the CPU's access slot (inside IC69/IC67, unread) taken as slot 7.

### Level
Facts: 5 bits a channel (port 80h + channel, bits 7-3) through the IC88 log PROM to the AD7524's 8
bits; the PROM's 32 values are a user-supplied image (a read of an SP-1200's IC88).

### Analog path
Facts (`analog.md`): AD7541 (+10 V reference, 0x800 = 0 V, ±5 V) multiplied by the AD7524; a 4051 puts
it on each channel's 4700 pF hold cap for 2.25 µs a frame; ch1-2 SSM2044 4-pole filters (C1-C3
0.01 µF, C4 820 pF, Q unconnected in use) whose FREQ pin follows a 10 µF RC keyed by the GAIN latch
bits (low: open in about 1 ms; high: closing with τ = 0.10 s); ch3-6 unity-gain 5th-order low-passes
(-3 dB 7.97 / 9.70 / 11.66 / 13.23 kHz, ngspice); ch7-8 direct; 1k to each jack, 22k from the jack's
switch into the mix amp, the MIX VOLUME pot its feedback (gain up to -10k/23k).
Recommendation: the holds as an RC per frame (CD4051B on-resistance 125 ohm typ.), the SSM2044 as four
tanh transconductance stages (trapezoidal, solved per stage), the fixed filters from their
transfer functions (bilinear, four steps a slot), all at 8 samples a frame, decimated to the host.
Open: the SSM2044's output scale (taken as unity overall), the FREQ law's direction and slope (the
SSI2144's -18 mV/oct), the trim state (taken: GAIN high gives the 1.3 kHz oscillation).

### Sampling
Facts (`soundmem.md` 4): SAMPLE GAIN pot, an inverting preamp 0/20/40 dB by the GAIN bits while
sampling, a 7th-order anti-alias filter (-3 dB 13.3 kHz), LF398, LM311 against DACOUT, a 12-bit SAR
started once a frame. Recommendation: modelled; the anti-alias filter is a first-playable gap.

### Voice mode
Facts (the sound ROMs' own directory, checked on the images): 19-byte records backwards from 7FFDh
of MS2 (bank 0) and MS4 (bank 1), the last two bytes the bank (0000, 0001). Each: loop counter
reload, loop address, length counter (minus the length), start (16 bits big-endian each), tuning
(80h none, 8 a semitone; the hi-hats' and cymbals' byte is their decay variation instead), output
channel (bits 2-0), a byte not used by voice mode, the name (7 characters backwards), the sound's
number (0-23). All 24 match what OS 2.6 writes to the µC.
Facts (measured on OS 2.6 after Clear All Memory, `core/voicemode.cpp`): MIDI notes 36-59 to sounds
in the order BASS 1, COWBELL, BASS 2, RIM, SNARE 1, SNARE 2, HIHAT 1, ESNARE 1, HIHAT 2, ESNARE 2,
HIHAT 3, TOM 1, TOM 2, CLAPS 1, TOM 3, CLAPS 2, TOM 4, E TOM 1, RIDE 1, E TOM 2, RIDE 2, E TOM 3,
CRASH, E TOM 4; level = max(velocity / 4, 2) minus the sound's distance from 31 (21-31 by sound), no
voice at 0 or below; decays step the level down one at a time on the 1.2288 ms tick (2, 8, 17
ticks for the hi-hats, 23 for the cymbals) after a hold of whole steps; the voice starts 2.0-3.3 ms
after the note's first byte (on a tick, 9-23 frames after it).
Recommendation: voice mode reads the directory and keeps the OS's defaults; it matches the
OS-driven unit within 0.22 dB per sound at two velocities, onsets within ±1.2 ms (mean -0.07 ms).

### Sync
Facts (OS 2.6 on the emulated unit; owner's manual 6D): SYNC 2 (MIDI) keeps 01h at RAM 64AAh (00h
internal); in it the OS is master from RUN/STOP or slave to MIDI IN, and echoes MIDI IN to MIDI
OUT. As a slave it takes start (FAh), clock (F8h) and stop (FCh); song position (F2h) and continue
(FBh) start nothing, and a start while running is ignored. A step plays 1.7-2.6 ms after its clock
(mean 2.2). The first start after power-on plays step 0 about 6.5 ms after FAh without waiting for
a clock; after a stop, step 0 waits for the first clock after FAh (stop and start together: 7 ms
after them).
Recommendation: SYNC (HOST) sets SYNC 2 with the panel's keys and sends the host's transport as
FA/F8/FC: the start 4.5 ms ahead of its bar line's clock where it can be, a loop's wrap as stop and
start together 4.5 ms before its end, the step lag reported as latency.

### Playing segments from notes
SYNC: PATTERN (`core/patternplayer.h`) does what a hand on the panel and a sequencer on MIDI IN would: segment mode, SYNC 2, the
segment's two digits, stop and start, the first clock 52 ms after the note. What the firmware needs for that, measured on it with random
segments (a few clocks to four quarters long, events on any clock, some empty) at 60-300 BPM, from five states of the panel (2026-12-31;
12,500 sessions of ten notes, 760,000 steps, each the right one, nothing stored changed). Addresses are OS 2.6's.

- **State.** 630A-6311: the rows of keys as last read, 6312-6319 as read before that, 631A-6321 as last dealt with (column 0 the highest
  bit, 0 down). 6324 bit 6: it runs. 6325 bit 0: it takes digits. 6328, 6329: the clock it is at and the next event's, times four. 6419: what
  the panel is at (10 segment mode, 20 running, 30 recording, 40 song mode, 50 a song running, 70 SET-UP, 90 sampling, A0 SYNC, A1 its SMPTE
  rate, B0 CASSETTE/DISK, BF waiting for a tape, 0 starting up). 643E: the next event. 6451: the segment. 6467, 6468: the tempo and its tenths.
  649E: the first digit (FF none). 64A7: the event just played, 64A8 cleared at the next clock. 64AA: the sync mode.
- **Segments.** A directory at 6F04, two bytes each (low, high; high 0 for an empty one); 6F00 where the data ends. A segment: a byte of swing and
  auto correct, its beats, its length in clocks (low, high), then its events: a clock times four, with 1 the segment's end, with 2 sounds
  after it (a byte each, 80 on the last, 40 with one more byte after it). An event comes at least every 64 clocks, if need be one without sounds.
- **Keys.** A row is read every 1.23 ms, all eight in 9.8 ms. A press counts the first time it is seen, a release the second. Digits work
  as it runs too, but a stop forgets a first digit. The new number shows about 0.3 ms after the first digit is taken off. While
  it samples (5 s at most) it reads neither keys nor MIDI.
- **Clocks.** Stop and start can come back to back, 7 ms before the first clock. A step's event is read 0.6-3 ms after its clock, up to 6 ms where a key is dealt with
  at that moment. Without clocks it stands still for as long as it takes, so the segment before can play until just before the new one.
- **The next segment** is settled exactly one clock before the end of the one that plays. For digits after that the player stops and starts it
  7 ms before the end. An empty next one stops the unit; a start on an empty one only beeps, so none is sent.

### Panel
Facts (`cpu.md` 5): 40-key matrix (8 rows by port 88h D2-D0, columns on port 18h D7-D3), 15 LEDs
on ports 8Ch/90h (0 lights), 8 sliders and the dynamic buttons' peak detector on an ADC0809, a 2 x 16
LCD (HD44780-type) at A0h-BFh, three pots off the ADC (SAMPLE GAIN, MIX, METRONOME VOLUME).

The LCD's font is the HD44780's A00 ROM (MAME's `hd44780_a00.bin`). OS 2.6, walked through every
mode key with each two-digit entry, the arrows, ENTER and RUN/STOP, puts up only printable ASCII
(no 5Ch), its own characters 0, 1 and 7 (the bar graph and the tempo's note), and 7Eh and 7Fh in
"Use <- and ->" (SYNC 3, then the right arrow: the SMPTE rate). Those two are A00's arrows; the A02
font has a tilde and a house there.

## Constants

| Constant | Value | Source |
|---|---|---|
| Master clock | 20 MHz | sheet 1 Y1 |
| Z-80 clock | 3.333 MHz | sheet 1, /6 |
| Frame rate | 26 041.67 Hz | sheet 1 counter chain |
| Pitch step | (IL + 1) / 128 | sheet 9 adder; FW pitch table |
| DAC | ±5 V, 0x800 = 0 V | sheet 18, RT4 trim |
| Hold cap | 4700 pF poly | C95-C102 |
| S&H window | 2.25 µs | IC62 SHSTB (Turbo GAL) |
| SSM2044 C1-C3 / C4 | 0.01 µF / 820 pF | C143, C131, C118 / C119 |
| SSM2044 input pad | 200 / 33 200 | R114, R117 |
| GAIN RC | 10 µF; 100 ohm low; 0.10 s high to 4.99 V | C111, R98, R135 |
| Mix | 22k + 1k a channel; 10k log feedback | R54-R65, RT10 |
| Trim target | 1.3 kHz oscillation, Q forced | service manual, RT5/RT6 |

## Open questions

1. IC67 (µC sequencer PROM) contents: the step order inside a slot.
2. IC69 (sound-memory interface PAL): which slot serves the CPU, the -WAIT length.
3. The stock IC62's -CESM and SHSTB (only the Turbo GAL is known).
4. SSM2044: the output current's scale, the FREQ law's sign and slope, the trim state.
5. The 4051's supply (VDD not drawn): its on-resistance and the top of its signal range.
6. ~~Owner's manual 27.5 kHz against the drawing's 26.04 kHz~~: settled 2026-11-25, 26 041.67 Hz
   (30 events of factory sounds at the normal pitch code match recordings at a time scale of 1.0000).
