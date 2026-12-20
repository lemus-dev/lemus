# Research

The Kawai R-100 (1986-87): 24 sampled sounds, 8 velocity pads, 8 voices, 100 patterns and 100
songs, a stereo mix and 8 individual outputs, MIDI, DIN sync, tape sync, a RAM cartridge slot.
Sources: `docs/sources.md`. SM = service manual (page numbers as printed), OM = owner's manual.

## Target unit

OS revision C (6P13C/6P14C) with the stock sound ROM KAA (the acoustic kit, panel legends BD1 ...
CHINA). Revision B's firmware loads if C's is missing; the two optional kits (KAB, KAC) are chips to fit in
SERVICE. No serial ranges are published.

## Blocks

### CPU and memory map

Facts (SM p5 block diagram, p6 CPU schematic; MAME r100.cpp; firmware):
- Mitsubishi M50734SP (740 family), Xin 8 MHz from a 16 MHz crystal through an HC74; one bus cycle
  is 4 Xin clocks (2 MHz). MAME has the core (m6502/m740) and most peripherals; its UART is a TODO
  ("UART, baud rate generator"): the R-100 uses it for MIDI.
- RAM 0000-1FFF and 2000-3FFF: two MB8464 8 KB static RAMs on a lithium battery (B1, CR17335SE or
  BR-2/3A).
- 4000-403F: the PCM chips' voice registers, 8 voices of 8 (firmware: the trigger routine at
  DCAB-DD1D writes them, below). Written only.
- 4100-41FF: the MB63H158 touch sensor (reads only; MAME: "no CPU-writable registers").
- 4200: LCD data (HD44780, 2x16); RS and E from P0 bits 3 and 4 (MAME).
- 4300: a latch to the LEDs and the SY-100 outputs (block diagram "LATCH").
- 4400-7FFF from U18 (6P13), 8000-FFFF from U16 (6P14).
- Vectors (rev C): reset A129, FFFC E8A4, FFFA E6C7, FFF8 CE52.

Recommendation: port MAME's M740 core and M50734 peripherals (`core/m50734.*`), the UART from the
data sheet (book p2-639 to 2-640: 7/8 bits, parity, baud from timer B at f(Xin)/8 or /32, x16
receive clock).

### The sound ROM and its sample format

Facts:
- MN234001KAA (U24; the schematic says U20, the board layout and the IC list U24): 256K x 16-bit words, the top 4 bits always 0, so 12-bit samples.
- 24 sounds, each on whole 1024-word pages: the firmware's tables at E4E1 (start page) and E4F9
  (end page, exclusive; 00 = the ROM's end) give them. All three kits (KAA, KAB, KAC) put their
  sounds on the same pages, so one firmware plays any of them (checked: each sound's samples end
  inside its pages and the rest is 0).
- Sound n plays on voice n mod 8: pad k (1-8) holds sounds k-1, k+7, k+15 (BD1/BD2/BD3 ...), so
  the three sounds of a pad share a voice and cut each other (OM: only one of a pad's three sounds
  can have an individual output at a time).
- The 12-bit word: bit 11 the sign, bits 10-0 the magnitude's log2 in 1/128 octave steps,
  2^((w & 7FFh) / 128): 16 octaves, 0x7FF and 0xFFF the extremes. Kawai's own advertisement calls
  it "a 12-bit companded format".

Evidence for the format (`tools/compare/romsounds.py`; improvements.md's Done entries): against 20
of an R-100's sounds (GmokQA0A7cE, the three loudest hits of each, 120 ms) the log reading leaves
4.9 % of the energy unexplained on average (0.7-2.4 % on the drums), against 12.7 % for the first
reading (bits 10-8 an exponent, 7-0 a mantissa with a hidden bit, 2^(e-1) apart) and 7.1 % for that
reading with exponents 3.4 apart. Its slope is 2.0 octaves an exponent step to within 0.1 on almost
every sound. Under the first reading every drum decayed 3 dB too slowly by 50 ms and 6 dB by 100
ms, at every velocity. The first reading had looked right because, within one exponent, (256 + m)
is close to 2^(m/256), and smoothness can't tell the two apart (first-difference energy over
variance, the median over every sound: stock kit 0.270 log, 0.263 the first reading; electronic
kit 0.162, 0.186; 0.34-0.46 without the hidden bit or as a linear word).

### The PCM chips (AGU, DGU)

Facts (SM p4-6):
- M60009-0104FP "Address Generation Unit" (U22) and M60009-0103FP "Data Generation Unit" (U26),
  clocked from their own 5 MHz crystal. The AGU addresses the mask ROM; the DGU takes its data and
  drives the DAC312 (U40, 12 bits).
- One DAC for ten outputs: per frame of 32 us, slots of 3.2 us in the order R, 1, 2, ..., 8, L
  (SM printed p5 timing diagram, sm300 p-06: TP1-TP9 and "CH"). So every output updates at 31.25 kHz = 5 MHz / 160.
  The stereo mix (L, R) and the 8 individual outputs are each computed in the DGU.
- Voice registers (firmware DCAB-DD1D, voice v at 4000 + 8v): +1 start page, +2 end page, +3 level
  (0-7F, see below), +4/+5 the pitch step (low, high byte; 4.12 fixed point, 0x1000 = the sound's
  own rate), +6 written with 8v, +0 the pan in its high nibble (16 positions), written last. +7 of
  voice 0 (4007) is written once at reset (FF).
- The pitch step comes from a table of 16 at E4C1: 0x0A14 ... 0x1000 (entry 8) ... 0x17F9, one
  semitone apart (TUNE).

Measured against recordings (GmokQA0A7cE): the samples play at 31.24-31.27 kHz (BD1 31,270, SD1
31,240 Hz: 5 MHz / 160 within the measurement), and every hit is inverted against the ROM's sign.

Open (the chips have no data sheet): how the level register scales a sample (linear or log, its
steps), the pan law, how the mix is summed and limited to 12 bits, whether the pitch step's phase
is truncated or interpolated (the ROM is read at the step's integer part: no interpolation is the
assumption until a recording says otherwise), which register write starts a voice, what +6 does
(an individual-output assignment?).

Recommendation: model the DGU's arithmetic as the firmware drives it, fitted per hit against the
recordings: level and pan laws from the same sound at several levels and pans.

### The output stage

Facts (SM p6, p9):
- The DAC312's current into U45 (TL072, R52 3.9K, C78 47 pF), then two CD4051s (U38, U39) hand it
  in turn to ten hold capacitors (100 pF, C54-C74) with TL072 followers (U37, U41-U44), through
  R44/R45 220 ohm and the switch: they settle well within a slot, so each output is a staircase
  updated at 31.25 kHz at its own slot's time.
- PA-100: per output a unity-gain Sallen-Key low-pass (3.3K, 3.3K, 5,600 pF to the output, 2,700
  pF to ground; TL072): f0 = 12.4 kHz, Q = 0.72.
- Individual outputs: 10 uF, 47K to ground, 560 ohm, an EMI filter, the jack.
- The mix: 10 uF, R43 10K, joined by the metronome (R44/R45 22K from SY-100), the STEREO VOLUME
  pot (dual, J3), then U6 (uPC4556): non-inverting, 1 + 220K/22K = 11, C41 100 pF across 220K
  (as drawn; real units have about 22 pF, `circuit.md` 8); 10
  uF, 47K; R33/R35 10K/10K halve it, R34 1K to L/MONO (R39 and the jack's switch to R); PHONES
  through 220 ohm.

Recommendation: the hold staircase and the filters run at the slot rate, exactly discretised (as
the HR-16), checked against ngspice.

### Pads and keys

Facts (SM p11): the MB63H158 scans a matrix through a 74HC138 (SA1-SA4) and reads KS1-KS4,
KT1-KT4: the 8 pads (two contacts each: velocity by the time between them), the 8 command keys
(two contacts each, "up" and "down"), the keypad, the other keys. LEDs from latches through 820
ohm.

Open: the MB63H158's read side (4100-41FF, 4180/4181/4185/4186) is undocumented: from the firmware.

### Metronome, sync, tape, MIDI

Facts (SM p7): the metronome is analog (two HC123 one-shots gate HC00 oscillators: an accent and a
beat), to its own jack and into the mix through METRONOME VOLUME. DIN sync and the clock jacks at
24 ppqn (OM), switched through a 4052 (U3) and HC393/HC74 dividers; tape sync and dump through a
signal decoder. MIDI in, out, thru from the UART.

### The panel

OM p3-4 (names of parts): cartridge slot, COMMAND SELECT keys 1-8, GROUP SELECT, MULTI SELECT, INST.
SELECT, ERASE/NOTE with their LEDs, 8 pads, the LCD, METRONOME VOLUME and STEREO VOLUME knobs (an
advertisement's unit prints TOTAL VOLUME), the keypad, INC/DEC, TAP/ENTER/REPEAT, TIMING
ADJUST/BACK/FLAM, TEMPO, STOP/CONTINUE, START. Rear: SYNC IN/OUT, MIDI IN/OUT/THRU, POWER,
headphones, L/MONO and R, TAPE/CLOCK IN, TAPE OUT, CLOCK OUT, HH and START/STOP foot switches,
TRIG OUT, METRONOME, INDIVIDUAL 1-8.

## Constants

| Constant | Value | Source |
|---|---|---|
| CPU Xin | 8 MHz (16 MHz / 2) | SM p5, p6 |
| CPU bus cycle | 2 MHz | MAME m50734.h |
| PCM clock | 5 MHz | SM p5 |
| Output frame | 32 us (10 slots of 3.2 us) | SM printed p5 timing diagram (sm300 p-06) |
| Sample rate | 31,250 Hz (31,240-31,270 measured) | SM printed p5; GmokQA0A7cE |
| Sounds | 24 on 8 voices | OM; firmware |
| Pitch steps | 16, a semitone apart, 0x1000 = own rate | firmware E4C1 |
| Output filter | 12.4 kHz, Q 0.72 | SM p9 |
| Mix gain | 11 (220K / 22K + 1) | SM p9 |

## Open questions

1. The DGU's level law, pan law, mix limiting (needs hits at known levels and pans).
2. The MB63H158's read protocol (from the firmware).
3. Which register write starts a voice; what +6 does.
4. Interpolation of the pitch step (from pitched hits).
5. The STEREO VOLUME pot's taper and value (not on the schematic).
