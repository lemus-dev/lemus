# MDE (MB87405): what the instruction set looks like so far

Spike started 2026-11-24. The aim is to decode the effect DSP's instruction set from the Rev 19 OS alone,
then get one program (Stereo Delay) running in an interpreter.

Tools: `tools/mde/`.
- `osrun.py` runs OS routines on a 16-bit x86 emulator; Unicorn and Capstone sit in a scratch venv, not
  the repo's.
- `oscompile.py` builds the 128-word program the OS uploads for a given effect block, through E000:A4B3.
- `fields.py` splits a word into fields; `mdedis.py` disassembles with the pairing below.
- `mde.py` is the decoded interpreter. `mdesim*.py` are earlier hypothesis interpreters, kept as the record of what was tried.

Each finding below is tagged **verified** (read in the OS or checked against its data), **strong**
(several independent programs agree) or **hypothesis**.

## Upload and memory map

- **Verified (E000:A2B7).** The CPU writes 6 data bytes to ports 0x500, 0x502, ..., 0x50A, then the
  word address (0..127) to 0x50C. 0x50E is a control register: 0x13 before an upload, 0x12 after it.
  While uploading, the OS mutes through port 0x80E bit 0 and waits for its timer.
- **Verified (E000:A36D).** The program has three parts:

  | Words | Contents |
  |---|---|
  | 0..56 | Effect 2 |
  | 57..113 | Effect 1 |
  | 114..127 | Output section: Out 3/4 panpots and the serial routing |

  - Each effect type has a 58-word template in segment F428 and a 0x28-byte descriptor at DS:0x836C.
  - For the effect-1 copy, the OS sets bit 15 of every address and rewrites the two Q bits (below).
  - The template's 58th word carries one flag, P, which the OS copies into the first word of the next
    part. So P belongs to the word before it.
- **Verified.** Internal type index = the manual's effect number - 1. Index 33 is No Effect.

## Word format

Bytes are in port order b0..b5. W0 = b1:b0, W1 = b3:b2, W2 = b5:b4.

| Field | Bits | Meaning | Status |
|---|---|---|---|
| A | W0 | Delay-RAM offset, relative to a pointer that moves one word per sample: offset k this sample is offset k+1 next sample. Effect 1 uses 0x8000..0xFFFF, effect 2 uses 0x0000..0x7FFF. | verified (line layouts, OS delay maths) |
| C | W1 0..8 | Coefficient magnitude, /512 | verified (F2C3:058A: v x 511 / 100) |
| S | W1 9 | Coefficient sign: 1 = minus | verified (same routine) |
| b10 | W1 10 | Coefficient from an internal register (LFO fraction?) | hypothesis |
| src | W1 11..13 | Operand X: 0 = MR (data read by the previous instruction), 1 = ACC, 2 = ?, 3 = LFO unit, 4..7 = input buses A..D | buses verified (F2C3:003A); 0 and 1 strong |
| op | W1 14..15 | ALU operation of the *previous* word: 0 ACC = c·X; 1 ACC = c·ACC + X; 2 ACC = ACC + c·X; 3 ACC = T + c·X | strong (EQ gains and Hall RT, below) |
| Q | W2 0..1 | ((address + 2) >> 5) & 3 in every template; on output words the OS sets the DAC channel (4 sample-and-holds) | hypothesis |
| F8 | W2 3 | T <- ACC after the previous word's operation | strong |
| G | W2 4..7 | LFO / modulated-read control | open |
| H | W2 8..12 | LFO unit operation; bit 0 differs between the effect slots | open |
| P | W2 14 | The *previous* word's memory access is a write | verified |

The pairing: an instruction is the address, operand and coefficient of word k plus the op, write flag
and F8 of word k+1. The fields a later pipeline stage needs are fetched one word later.

**The decisive checks (2026-11-24, `mde.py`).**
- **Stereo Delay's EQ.** Each first-order shelf moves its own band by exactly ±6/±12 dB at the
  manual's settings and leaves the other end within 0.05 dB. The section is
  y = 2(1+c_g)·(x + b·x[n-1]) + p·y[n-1], with the factor 2 restored by the two ACC += ACC steps at the
  output.
- **Hall.** Measured RT60 is 1.26, 3.22 and 5.14 s for reverb-time settings of 1.0, 3.0 and 5.0 s. Each
  comb is in = -(1-d)·(r + g·out) + d·in[n-1], with the shared input r held in T.

**Evidence for the pairing (strong).**
- The OS patches each balance coefficient into the same word as its bus select.
- The Hall's two input words then sum C + D.
- The Stereo Delay's input word, with coefficient 0, passes its bus through only if op bit 0 comes from
  the next word.
- With this pairing, both 0 dB EQ shelves come out as an identity: the first is within 0.3 %, the
  residue is coefficient rounding (0.502 against 0.5).

**Timing (strong).**
- A read is available to the next instruction.
- A write stores the accumulator from before its own instruction.
- Delay RAM offsets 0..7 are per-sample registers: even offsets are written, odd offsets are read one
  sample later.

## What the programs show

- **Sample rate (verified).** 31.25 kHz. The OS converts delay times as ms x 3125 / 100 samples
  (F2C3:05C4), and adds 8 to every delay tap address.
- **Coefficient fades (verified).** Balance and effect on/off fade in 16 steps of 0x10, one word at a
  time (F2C3:04D2).
- **Delay group (verified).** Stereo Delay, Cross Delay, Chorus 1/2, Flanger, Cross Flanger and
  Delay/Delay, Delay/Chorus, Delay/Flanger all use one template; only the patch routines differ.
- **Stereo Delay layout (strong).** Per channel:
  - input;
  - two first-order shelves (EQ low/high), with their states at offsets 0..5;
  - the LFO block (6 words);
  - the modulated tap read;
  - feedback with high damp;
  - the delay line written at offset 6 (tap = offset 6 + delay + 2);
  - wet/dry mix, x4 output gain, then a write to the mailbox 0x7FFC/0x7FFD.
- **Hall layout (strong).** The lines can be read off the addresses:
  - a pre-delay, then 4 combs of 4595, 4027, 3774 and 1975 samples, and 4 allpasses of 647, 732, 1014
    and 1124 samples;
  - the OS's comb gains times the high-damp factor 0.967 match the reverb-time formula
    g = 10^(-3L / (RT x fs)) to within 0.01 at RT = 5.0 s.

## Stereo Delay runs (2026-11-24)

`mde.py`, impulse in, with the program the OS builds for L 100 ms, R 150 ms:
- the echoes land at 3127 and 4689 samples (100.06 and 150.05 ms);
- feedback +50 % gives successive echoes of the same sign at a ratio of 0.466, and -50 % alternates the
  sign;
- high damp softens and shortens the tail.

**Modulated reads** (the decode, checked against Chorus/Delay, Symphonic and both Rotary sets):
- G bit 2, next word: AR <- this instruction's address. It marks the base read.
- G bit 1, next word: MOD <- ACC after this instruction. That is LFO x depth.
- H == 1: the read address is AR + A + int(MOD x 256). These are the two taps, with A = 0 and 1.
- b10: the coefficient is the fraction of MOD x 256, 1-f when the sign bit is set and f when it is
  clear. It multiplies the operand, which interpolates linearly between the two taps.
- The scale of 256 samples per unit is a **hypothesis**; it is not tested until the LFO runs.

## The frame, the output strobes and the router (2026-11-25)

**The frame starts at word 126 (strong).** Q is ((k + 2) >> 5) & 3 in every template word: the
quarter of a frame that starts at word 126. The delay pointer moves between words 125 and 126, so
words 126/127 address with the next frame's pointer. With that, words 123 and 127 write two
different cells (A = 7FFA), which effect 2's first words read as its R and L inputs (words 1 and 0).
With the frame at word 0 they would write one cell and word 0 would read a cell nothing writes.

**Output strobes (strong).** A word whose Q differs from its slot value sends the ACC from before
it (what a write stores) to an output DAC: Q3 Out 1/L, Q2 Out 2/R, Q1 Out 3, Q0 Out 4. Every
program has exactly those four, once each (factory programs 0, 1, 9, 27, 83, the boot program,
and program 0 with serial and parallel placement):

| Placement | Out 1/L | Out 2/R | Out 3 | Out 4 |
|---|---|---|---|---|
| serial | effect 2's L output write (word 27 or 44) | effect 2's R output write (word 56) | word 119: bus C x 4 | word 117: bus D x 4 |
| parallel | word 127: 4 x effect 1 L + Out 3/4 Pan share of 4 x effect 2 | word 123: the R mix | word 119: 4 x effect 2 L | word 117: 4 x effect 2 R |

**The router (words 113-127)**, from the board's words for each placement (the program's flags
bit 4 = serial; the OS changes words 1, 27, 29, 56, 115, 117, 123, 127 between them):
- serial: effect 2's input L = 4 x effect 1 L + the Out 3 Pan share of 4 x C (words 122/126, e.g.
  Universe's Pan3 22 gives 0.887 and 0.156) and the Out 4 Pan share of 4 x D (words 121/125 through
  T); R likewise. Effect 1's input is buses A/B.
- parallel: effect 2 reads C/D; words 115-127 mix 4 x effect 1 with the Pan shares of 4 x effect 2.
- With both effects off or at dry balance, bus to Out 1/2 is +11.4 to +12.0 dB: the router's x4.
  The buses' scale is not drawn: `core/board.cpp`'s kBusScale (an eighth of a voice, with the
  TG II's 1226/2048) is inferred from Korg's demo songs (improvements.md, "Level").

**Effect 1 stays in its half.** Offsets 8000-FFFF are effect 1's ring and 0000-7FFF effect 2's.
Stratos (Stereo Flanger 1 into Large Room, serial) ran away: the behavioural LFO takes MOD to
about -0.03, the flanger's modulated read (AR 8008) falls nine cells below 8000 into effect 2's
output cell, and the x4 serial path closes a loop. The OS sets the flanger's MOD = depth x (T -
k x ACC) with k from a parameter, so on the chip MOD stays in range; the interpreter clamps a
modulated read to its own half until the LFO unit is decoded.

## The LFO unit, partly (2026-11-25)

From Stereo Tremolo I and Stereo Chorus I/Stereo Flanger I as the OS builds them (`tools/mde/oscompile.py`,
one parameter moved at a time):

- **Speed (verified):** the first phase word (H = 2) has A = the speed byte + 1, so f = A x 31250 /
  2^20 Hz: the tremolo's S1.59 (byte 53) is A = 54, 1.61 Hz.
- **Depth:** a plain coefficient after the block (the tremolo's word 76, the chorus's word 73: 0 at
  depth 0, +0x0FF at 50, +0x1F9 at 99).
- **Interpolation (strong):** words 70 and 72 (tremolo) compute (1 - f) T[i] + f T[i+1]: word 70
  op1 with a b10 coefficient of sign minus (X + c X with c = -f), then a phase offset of 0x2000
  (word 71), then word 72 op2 with +f (ACC + f X). So inside the LFO block a b10 coefficient is
  +-f, the phase's fraction within a table step, and the table steps 0x2000 of the 16-bit phase:
  eight entries a cycle, interpolated by the program, the sum latched into T (F8 on word 72). Words
  73/74 do the same with H bit 4 set, the other channel's LFO (Stereo Tremolo I's inverted one).
- **The shape:** b5_5 on the table reads moves with the shape byte (triangle against sine).
- **The parameter bytes (verified for Stereo Chorus I):** byte 0 depth, byte 1 speed, byte 2
  flags (bit 1 clears H bit 3 on the right channel's table reads, bit 2 sets word 72's coefficient
  to -0x6B), byte 3 feedback (word 77), bytes 4-5 the delay in ms, little-endian, at most 500: the
  modulated reads' base AR = 8 + ms x 31.25 samples (25 ms: 0x8315; 60 ms: 0x875B), bytes 6-7 the EQ.
  Across the factory programs the choruses sit 0-10 ms (AR 8-320) with depths 0.28-0.6, Rotary at
  AR 25-4292 with depth 0.188, Symphonic Ensemble at 9788.
- **The modulation scale, two ways:** Rotary's depth 0.188 at 256 samples per unit of MOD is a
  1.5 ms Doppler swing (a horn's is about 0.9 ms); at 32 it would be 0.19 ms. Against that, Stratos'
  flanger (delay 0, flags bit 2) would sweep below its line's start at 256 if word 71 were the other
  channel's LFO. 256 is kept; word 71 is the suspect.
- **Not settled:** what H bits 3 and 4 do (the right channel's bit 3 moves with the chorus's delay
  byte, not monotonically); the coefficient on word 72 (-0x6B for some delay bytes, else 0); the
  table's contents; and the modulated read's scale: with 256 samples per unit of MOD, Stratos' flanger
  (AR 8008, MOD = depth (T - 0.209 x ACC)) would sweep below its line's start, with 32 it sweeps
  1.4-39.5 samples (0.05-1.3 ms), a flanger's range. The interpreter keeps 256 and its behavioural
  LFO (an exact raised cosine or triangle for every table read, b10 coefficients 0 in the block),
  which gives T the same interpolated value, and clamps a modulated read to its half of the memory.
- **The scale, against KORG Collection M1 (2026-11-25):** 256 samples per unit of MOD matches its
  Chorus 1 (six programs: the smearing of a held note's harmonics within 0.5 Hz up to the 12th);
  32 smears 3-4 times too little. Symphonic Ensemble smears 5-30 times more than KORG's at
  either scale, so its modulation path is still wrong (improvements.md).
- **The line's start (2026-11-25):** in the chorus and flanger layout each channel's line sits at
  the start of a 16 K block: cells 0-5 hold the EQ's state, the line's input is written to cell 6
  after the modulated reads, so the newest sample is cell 7, and the base AR is 8 + the delay. Across
  the factory programs the behavioural sweep bottoms out at MOD 0, but on eight programs it goes
  below, and on the zero-delay flangers (Nimbus, MagicOrgan, Stratos: AR x008) by 8-10 samples,
  into the EQ's state: a burst once a sweep (Nimbus' release, about 20 dB over its tail). The
  interpreter stops a modulated read at cell 7, the line's start; elsewhere that never binds.

## Overdrive and Distortion (behavioural since 2026-11-25)

Types 21 and 22 are the only ones with H 4, 8 or C and no LFO phase word. Their program: buses
A/B, five doublings (op 2 with c 0.998 on ACC: x32, a gain stage that relies on saturation), word
64 (H 4) and 68 (H 4), word 66 adding src 3, word 69 (H C), four blocks of MOD and CR latches
(words 70-97: MOD <- 0.031 ACC, CR <- 0.5 MR, then T + CR x MR, a data-dependent multiply), word
100 (H 8). Read as the LFO, src 3 injects a raised cosine and the effect latches to a constant;
read as 0, it is silent. So src 3 here is the special unit's output, fed by the H 4/8/C words: a
clipper or table of some kind. The OS's parameters (compiled at several settings): Drive sets the
four doubling stages' coefficient d = drive x 511/100 /512, so the gain goes as (1 + d)^4; Level is
the coefficient on the H 8 word (offset 29 in Overdrive, 43 in Distortion, in either slot); the
DRY/EFF pair sits on the output words. Until 2026-11-28 the interpreter replaced the words before
the H 8 word with a curve fitted to KORG Collection M1; now it runs them ("The sign step", below).

**What the words compute (2026-11-26, one sample traced word by word, Overdrive at drive 80).**
x = (A + B)(1 + d)^4 is written at word 64 (H 4). The state s = 0.998 (1.998 s_prev + 0.998 S3)
is latched into T at word 67 and written at word 68 (H 4) to the cell word 63 reads back next
sample. Word 69 (H C) forms e = s - x. Words 70-83 square e in a chain, each step scaled by 1/32
then multiplied by half of itself through CR (e^2/64, then its square /64, and so on: four
blocks), so they take off only a small correction, and word 84 subtracts 0.994 s: the output is
about s less that correction, then the level word (H 8). So the sound is decided by S3, which the
unit supplies from e: for s to stay bounded it must be about F(x) - 2 s_prev, so the unit sets s.
Against KORG's renders (Voices, keys 48/60/72) the effect behaves as a fixed curve (the level
change is flat across keys: -2.5, -2.7, -1.5 dB; the third harmonic's rise with key is the output's
200-sample comb), not a slew limiter. Forcing s = F(x) for clip, tanh and x/(1+|x|) at levels
1/256-1 leaves the output near silent with the squaring chain read as above, so its scaling (or
src 2 / b10 in this context) is also not right yet. Open: the unit's operations (H 4 twice, H C,
src 3) and the chain's exact role. The M1 uses them nowhere else; other firmware on this chip
(Wavestation, 01/W, 03R/W) would give more examples.

## Overdrive and Distortion against other firmware (2026-11-27)

**The source.** The 01/W (OS 62) and 03R/W (0.13) store their effect templates in the M1's word
format, and their two tables are byte for byte the same. The 03R/W's OS is x86. It maps the MDE at
2200:0000 (bytes 0-5 a word, byte 6 its address, byte 7 the control register, written 0x13/0x12 as
on the M1), and its effect compiler runs under emulation: `tools/mde/rwrun.py` documents the entry
points. That gives exact programs and parameter maps for all 47 of its types. The M1's OS writes
nothing to the MDE except program words and that control register, so there is no lookup table
to load.

**H 4 + src 3 loops build a constant.** The loop v = 2^n v_prev + S3 (n = 1, 2, 3) also appears
in the 03R/W's Harmonic Chorus, Flangers and Phasers, and with n = 0 in the prefix the compiler
puts before Distortion, Over Drive and Parametric EQ. In Harmonic Chorus and the Flangers the LFO
is computed by the CPU and written into a coefficient: the dynamic-modulation handler D667:20A1
accumulates a phase, folds it into a triangle, scales it by the depth, smooths it, and writes it
to the coefficient on slot word 16. The chip multiplies v by that coefficient, so v only has to
be a constant: any S3 > 0 drives the loop to the data path's limit, where it stays. Speed and
depth change no other word. Read this way, src 3 here is the LFO table, H 4 does nothing
arithmetic, and there is no nonlinear unit.

**The M1's programs under those plain rules.** Take one saturation level R for the accumulator
and memory, with CR loaded as 16 x ACC in the interpreter's units. (Equivalently, chip units are
16 x ours: the table runs 0..1, MOD is 256 samples per unit, CR = ACC, the limit is 64. The
Rotary's amplitude modulation and the chorus scale come out the same.) Then:
- s = R (the loop);
- e = R - x;
- each chain block squares, normalised so that R maps to R;
- out = 0.99 R - q_N(e), about R [1 - (1 - x/R)^(2^N)] for x > 0 (N = 2 Overdrive, 4 Distortion);
- the program's final coefficients cancel the DC at rest;
- CR stays within +-1;
- the small-signal gains are 4 and 16, against 4.3 and 14.3 for KORG's.

But e clamps at R for x < 0, so the negative half is flat: a half-wave soft clipper.

**Why it isn't the answer yet.**
- KORG Collection M1's waveforms are symmetric. Through the same EQ and output words, the fitted
  curves match its Voices renders to a -21 dB (Overdrive) and -33 dB (Distortion) waveform
  residual. This reading gets -11 and -17 at its best single input gain, though it does
  reproduce KORG's three-level output shape.
- The 03R/W's own Distortion, which uses the same chain, outputs only a constant under the same
  rules: its input never reaches the chain.
- Taking src 2 as the last written value instead of T doesn't fix it.

So the H 4/8/C bits carry semantics still unknown. The natural candidate is a sign step:
magnitude in at H 4, sign restored at H 8, which would make the curve symmetric. (It is: "The sign step", below.)

**A real M1 is symmetric (2026-11-27).** DistGuitar (Distortion at full drive, fully wet) from a
real M1, in two public recordings (private `docs/sources.md`), measured as the median per-frame
waveform skew:

| DistGuitar | skew | max/|min| |
|---|---|---|
| Real M1, video (mono) | -0.01 | 0.98 |
| Real recording, preset examples | +0.03 | 1.02 |
| The fitted curves, ours | -0.01 | 0.97 |
| The plain-rules decode, ours (half-wave) | -0.43 | 0.78 |

The video keeps waveform shape: its Trumpet shows +1.43 against our -1.04, so its polarity is
inverted and the asymmetry survives. So the plain-rules reading is wrong for the negative half,
and the H 4/8/C bits do make the curve symmetric. The fitted curves keep the shape the hardware
has.

## The sign step (2026-11-28)

**The rule.** An H 4 word latches the sign of its operand X; an H 8 word multiplies its operand by
the latched sign; H C does both (the multiply with the sign from before, then the latch, from the
raw operand). In both M1 programs the second H 4 word (word 68: X = MR, the input x read back)
latches sign(x), H C (word 69) forms e = s - |x|, and the level word (H 8) puts the sign back on
the chain's output. Everything else reads as the plain rules above. So:
- out = sign(x) (0.97 s - q(e)), about s [1 - (1 - |x| / s)^(2^N)]: an odd, symmetric curve;
- the final coefficients cancel the output at x = 0 exactly: e = s there, each block's CR then
  saturates at 511/512, and 0.9688 / 0.998 = 0.998^15 (Distortion, four blocks) while 0.9941 =
  0.998^3 (Overdrive, two);
- the b10 word on T in each block (followed by x 1/512) adds a product's low part (CR holds nine
  bits, MOD latches the rest), so in float it is 0.

**Against KORG Collection M1, the slot alone** (its Voices dry renders in, the waveform residual
after alignment and gain, nine notes, one input gain for both programs):

| | Overdrive | Distortion |
|---|---|---|
| plain rules (half-wave) | -11.6 dB | -17.9 dB |
| fitted curves (the interpreter until now) | -22.2 dB | -37.5 dB |
| the sign step | -36.8 dB | -45.8 dB |

Per note at velocity 64 and up the sign step is -41 to -52 dB, and at 127 its first eight
harmonics are within 0.1 dB of KORG's. Most of the quiet notes' residual is KORG's own noise.
Both programs want the same input gain.

**The level inside.** Through the whole interpreter, at our bus level (set from Korg's demo songs,
improvements.md "Level"), both effects come out about 27 dB underdriven. Raising the input 22 times
fits the harmonics but puts the wet/dry level 25-26 dB high. Lowering the slot's limit 22 times
(up to the level word, with CR loading 64 / the limit x ACC) fits both: harmonics within 0.58 /
0.53 dB rms (the fitted curves: 2.63 / 1.06) and the wet/dry level within -0.30 / -1.40 dB, with no
output level fitted. A 4-bit shift in the H 4 and H 8 words (input x 16 at the clipper, output / 16
at the level word) would do the same at 16, which would need our bus 2.8 dB higher. The
interpreter keeps 22, fitted (`kDriveScale`). Open: what sets it.

**The 03R/W's Distortion** still gives no sound, but it fails earlier, so it says nothing about the
sign step yet. Its signal dies in the resonant filter in front of the clipper: two first-order
allpasses on CR (from the Hot Spot word, 62) with feedback from the Resonance word (66), whose
output words 73-77 never read the allpasses' output.

## Open

1. ~~op 1/3~~: solved 2026-11-24 (table above).
2. **LFO unit**: partly decoded (above); H bits 3/4, the word-72 coefficient, the table and the
   modulation scale are open. Chorus, Flanger, Tremolo, Phaser, Rotary and Symphonic all need it.
3. **src 2.** The dry path in delay-group programs, and an operand in the allpasses.
4. ~~Q and the output section~~: solved 2026-11-25 (above). Left: the DACs' scaling and clipping.
5. **Word widths.** 20-bit RAM, the accumulator width, saturation and rounding.
