# H3000-SE research

## Target

The Eventide H3000-SE Ultra-Harmonizer on OS 2.16, the main board of drawing 132072 rev M (all
sheets dated 07/25/89). The S, B and SE are the same board with other EPROMs (and the X7/X8
EPROM-size jumpers), so one machine covers them and the ROM set picks the model, the way an owner
swapping chips would. The build targets the SE's set. The D-series and the H3500 are other
hardware and are out of scope.

Where a fact comes from: **[read]** printed on the schematic, **[text]** the technical reference
or service manual prose, **[ds]** a data sheet or data manual, **[manual]** the 1996 user manual, **[fw]** what the OS does when it
runs, **[calc]** worked out from read values, **[assumed]** our choice where nothing says.
`circuit/analog.md` and `circuit/digital.md` have the circuit itself, `firmware.md` the maps and
`sources.md` every file.

## Summary

| Block | Source | What we do |
|---|---|---|
| Brain (68A09) | schematic, OS 2.16 | MAME's m6809 core runs the OS from reset |
| PELs (3 × TMS32010) | schematic, data manual | MAME's TMS320C1x core, every branch 2 cycles, in lockstep with the brain |
| PEL boot PROMs | technical reference prose | undumped, so our own 14-word loader in their place |
| Global bus, delay memory | schematic, OS | ports, mailboxes, status word and 64K-word DRAM as the code has them, no refresh |
| Clocks | schematic | 104 PEL cycles and 26 E cycles a 44.1 kHz period, CLK1 for the DAC clocks |
| A/D (CX20018) | schematic, data book | the sample/hold's volts to 16-bit codes, left half a period before right, idle code -5.5 |
| D/A (2 × PCM53) | schematic | each a step at its own clock edge, 4 µs after it, band-limited at 176.4 kHz |
| Analog input | schematic | receiver, level MDAC, pre-emphasis, Murata, summer, at 176.4 kHz |
| Analog output | schematic | deglitcher, Murata, sin x/x, feedback and mix MDACs, de-emphasis, drivers |
| Murata modules | "9th order" [text] only | an assumed 9th-order elliptic low-pass, with fitted insertion loss |
| Bypass relay K1 | schematic, manual | input straight to output while off or booting, or with LINE out |
| INPUT LEVELS | schematic | U29D peak detector and LM3915, release assumed 0.3 s |
| Front panel | schematic, photos, OS | keys and knob through the matrix and NMI as the OS reads them, HD44780 LCD |
| MIDI | schematic, manual | 68A50 at the board's 31.85 kbaud, Eventide SysEx only |
| NVRAM | schematic, OS | 8K kept with the session, warm boot from it |

## Brain (68A09)

**Facts.** U50, a 68A09 clocked from BRAINCLK (CLK4, 4.5864 MHz), so E is 1.1466 MHz and a
44.1 kHz period is 26 E cycles [read, calc]. BRAIN SYNC holds MRDY so E stays locked to the
counter chain [read]. The OS EPROM U53 maps its low 32K at 8000h, with the I/O over 8000h-83FFh
(blank in the EPROM) and the reset vector at 8400h. A page window at 0000h-3FFFh reaches the
application EPROMs, the NVRAM, the OS EPROM's 16K pages and the host interface to the PELs [read,
fw]. NMI comes from CLK1KS, CLK1S divided by 64, 689.06 Hz [read, calc].

**Models found.** MAME's m6809 core (BSD-3-Clause). We found no open emulation of the H3000 board
itself. Eventide's own H3000 plugins are closed.

**Disagreements.** The technical reference says BRAIN SYNC marks "the beginning of an input sample
period". The drawing has it repeat every E cycle, into MRDY.

**Recommendation.** MAME's core, ported (`tools/port_m6809.py`), running the OS from reset. The
board runs it one instruction at a time between the PELs' instructions, so a brain write lands
among the PELs' cycles where it falls (`model.md`).

## PELs (TMS32010)

**Facts.** Three TMS32010s, U110, U120, U130, in microprocessor mode (MC/MP* grounded), each with
2K words of program RAM at 800h-FFFh and a 32-word boot PROM pair below it, mirrored up to 7FFh
[read]. CLKIN is CLK2, 18.3456 MHz, so an instruction cycle is 4.5864 MHz and a period is 104 of
them [read, calc]. A clock-correction circuit drops a CLKIN cycle when a PEL's CLKOUT drifts from
CLK4, which keeps the three in lockstep [read]. BIO* is the sample clock: low while CLK1S is high,
or all the time once BIOZ ENABLE is latched [read]. The data manual lists every branch at 2 cycles,
IN and OUT 2, TBLR and TBLW 3 [ds].

**Models found.** MAME's TMS320C1x core (BSD-3-Clause).

**Disagreements.** MAME counts a branch not taken as 1 cycle. The data manual gives one figure, 2.

**Recommendation.** MAME's core with every branch at 2 cycles, and a 104-cycle period. Data memory
stops at 8Fh, as on the chip.

## PEL boot PROMs

**Facts.** Six 74S288s, 32 × 8, two per PEL (U113/U114, U123/U124, U133/U134), with their address
and data lines scrambled the same way on all three PELs [read]. The technical reference says what
they do: read an address and a data word from the host, keep the word if it is for that PEL, and
repeat. The OS's load routine pulses PEL RESET for each word [fw].

**Models found.** None. Nobody has published a dump.

**Recommendation.** Our own loader, written from that description (`firmware.md`, "Our PEL boot
loader"). It is ours, not Eventide's code, and it would go if an owner dumped the PROMs.

## Global bus and delay memory

**Facts.** The PELs share a 16-bit global bus: 8 read and 8 write ports, chosen by the IN/OUT port
number [read]. Port 0 reads a status word and writes an extended register that its top 3 bits
split up (the delay page, the frequency synthesizers, 8 flags, FASTHAND, PELFIRQ). Ports 1-3 are
mailboxes. Port 4 is the delay memory's data, port 7 (write) its address, which counts up after
each read (and reaches a read a cycle after it is written, `firmware.md`). Ports 5 and 6 read the host's address and data, and write the left and right DACs.
Port 7 (read) is READ ADC [read, text]. The delay memory is 64K words of DRAM, 1.49 s at 44.1 kHz,
with four refresh slots a period [text]. Contention between PELs is the programs' problem [text].
The brain gets one global bus access a period, in the BRAIN TIME slot that PAL U103 decodes [read].

**Recommendation.** As `firmware.md` lists it. The brain's slot sits at cycle 0 of the period
because U103's equations aren't known (an open question below). Refresh isn't modelled since no
program can see it.

## Clocks and the sample period

**Facts.** Crystal Y1 73.3824 MHz, halved in the CX20018 to MCLK, which becomes CLK1 36.6912 MHz.
CLK2 = CLK1 / 2. A counter chain divides CLK2 by 416 to CLK1S, 44 100.0 Hz exactly [read, calc].
Each CLK1S half is 52 PEL cycles. The two frequency synthesizers are 12-bit counters on CLK1:
f = 36.6912 MHz / (4096 - N), so N = CC0h gives 44.1 kHz [read, calc].

**Recommendation.** One PEL cycle is the board's unit of time: 8 CLK1 ticks, a quarter of an E
cycle. The synthesizers count in CLK1 ticks, so the DAC clocks land on their own grid.

## A/D (CX20018)

**Facts.** One Sony CX20018 converts both channels, a dual-slope integrating converter with an
external sample/hold per channel: a 2SK152 JFET into an integrator (C19/C45 1800 pF polystyrene)
inside a loop, with a fine stage at about 16.7 [read, calc]. The data comes out serially, MSB first,
16 bits in a burst during each half of the period, into U180/U181 and latched by U182/U183 at the
end of the burst [read]. An auto-offset servo (U178, U179, U16) trims the idle code against jumper
links [read]. CONVRTSH's net names put the left burst in the CLK1S-high half.

**Models found.** The CX20018 data book gives the full scale as Iset To (2^16 - 1) / (32 C_SH).

**Disagreements.** The net names on CONVRTSH say READ ADC returns the left in the CLK1S-low half.
The firmware says the left is in the first half (`firmware.md`, "Converters"), and that is what
we follow.

**Recommendation.** The sample/hold's volts to a 16-bit code at 2.465 V full scale (Iset = 6.2 V
over R71 39K, To = 1 / 36.69 MHz, C19 1800 pF, 4.93 V p-p), inverted as the loop inverts, plus an
idle code of -5.5 LSB (the servo with the links as drawn, B = 11) and 1 LSB rms of noise. The left
converts from the sample/hold half a period before the right.

## D/A (PCM53), output clocks and deglitcher

**Facts.** Two Burr-Brown PCM53s, 20 V p-p [read, text], each behind two ranks of latches. A PEL
write fills the first rank, and the DAC's output clock moves it into the second 0.5 µs later
(74HC123, 10K, 100 pF). The MSB is inverted on the way in (U204), which turns the data over
[read, text]. An AD7512 switch with C96 1200 pF holds the old output for about 4 µs after each
clock edge (74HC123, 8.8K, 1 nF), then tracks (R91 2.2K, C96, 60.3 kHz) [read, calc]. U195
picks each DAC's clock: the ADC's offset strobes (crossed, so the two DACs update half a period
apart), both on the right synthesizer, each on its own synthesizer, or an external clock that
isn't fitted [read]. A clock edge sets that side's FSYN STAT, and a PEL write clears it [read].

**Disagreements.** The drawing puts FREQ SELECT A on U195's first select input. The OS's
Diatonic Shift sets only FREQ SELECT A and the technical reference calls it an "I2" program (each
DAC on its own clock), so A must be the second select input. We follow the programs.

**Recommendation.** Each DAC update is a step at its own CLK1 tick, 4 µs after the clock edge,
rendered as a band-limited step at 176.4 kHz so the hold's droop and images stay in for the
output filters (`model.md`). The track pole and the 0.47 attenuator follow.

## Analog input

**Facts** (per channel, `circuit/analog.md`). A balanced receiver (U1, U2A) at 0.893 with the +4
jumpers fitted (4.75 without), an AD7524 level MDAC at -D/256 (0 to -48 dB), a pre-emphasis shelf
(+12.4 dB, 2442 Hz to 10153 Hz), then two paths: the dry mix buffer at 7.8 (which also feeds the
meter) and the input Murata into the summer U6A (-3.3), which also takes the analog feedback at
-0.22 through R66 150K [read, calc].

**Disagreements.** The technical reference says the pre-emphasis gives 9 V p-p at full scale. The
dry buffer's 7.8 would then need 70 V p-p, and the Murata path doesn't fit either unless the
modules lose level (`circuit/analog.md`, "Level budget").

**Recommendation.** Every stage at 176.4 kHz from its read values, clipped at ±13.5 V. The
Muratas take the loss the level budget needs (below).

## Analog output

**Facts.** The DAC through the deglitcher and U27A (-0.47) into the Murata AFL811WF, AC coupled,
then a sin x/x stage (U29A: +12.44 dB at DC, +4.7 dB more at 20 kHz) that makes the wet signal.
The wet signal feeds the feedback MDAC (AD7524, with C109 1000 pF across its Rfb) and one half of
the AD7528 mix MDAC, the dry signal the other half. The halves are swapped between channels: left
A = dry, right A = wet. Then a passive de-emphasis (-12.7 dB, 2334 Hz to 10073 Hz) and NE5532
drivers, +2.613 hot and -2.727 cold, 82 Ω out, no coupling capacitors [read, calc].

**Recommendation.** As read. The firmware's MDAC codes go straight in: dry 06h left and 13h
right, wet 16h left and 03h right, feedback 05h and 07h, input 02h and 04h.

## Murata filter modules

**Facts.** The input modules (U5, U12) have no part number printed. The output modules (U28, U34)
read AFL811WF. Both are 7-pin with the same pinout, and the text calls them "9th order" [read,
text]. We found no data sheet for either.

**Models found.** None.

**Recommendation.** An assumed 9th-order elliptic low-pass, 0.2 dB ripple to 20 kHz and 70 dB
down from 23 kHz, made by `tools/murata.py` (`core/murata.h`). Each module's insertion loss is
applied apart: 0.5 in (6 dB, a doubly terminated LC ladder's, which puts +4 dBm at 0 dB levels
1.0 dB under the A/D's full scale, the manual's THD condition) and 0.2430 out (what brings +4 dBm
in to +20 dBm out at 0 dB levels on a unity program, the service manual's distortion test).

## Bypass relay

**Facts.** K1, a 4PDT relay, connects each output XLR pin to the matching input XLR pin in its
drawn position. Q20 drives the coil and the LINE lamp from U62 Q1 (RELAY DRIVE), which RESET
clears [read]. The manual says the lamp is lit when you hear processed audio and that the unit
is bypassed when the power is off [manual].

**Disagreements.** At 200 dpi the contact arms on OUTPUTSH can't be read, so the drawing alone
doesn't say which position is at rest.

**Recommendation.** The manual settles it: at rest (coil off) K1 passes the input straight
through, while the unit is off, from reset until the OS sets RELAY DRIVE, and with LINE out.

## INPUT LEVELS meter

**Facts.** U29D, a precision half-wave peak detector, takes the dry mix through R99 18K over R100
10K (10/28), so it sees 2.79 × the pre-emphasized input. It charges C100 0.1 µF through R88 100 Ω
(10 µs). On the front panel an LM3915 in bar mode, full scale 3.125 V (R11 1K, R12 1.5K on its
reference), 3 dB a LED [read, calc]. The manual: "set so that the top yellow bar on each channel
just flickers. The red light indicates clipping" [manual].

**Disagreements.** PERIFSH names the panel's meter inputs "L/R VU OUT :INPUTSH", while OUTPUTSH
draws the peak detectors feeding them. We follow OUTPUTSH, which has the parts.

**Recommendation.** The peak detector at 176.4 kHz with a 10 µs attack and an assumed 0.3 s
release (C100 discharges into the panel's load, which isn't on these sheets). LED k lights from
3.125 V × 10^(-3 (10 - k) / 20).

## Front panel

**Facts.** A 6 × 4 key matrix without diodes: U4/U9 drive six lines (the brain writes 8057h) and
U5 reads four sense lines (8056h). BYPASS (S10) has its own line, 8056h bit 2. The knob is a
Sharp GP1A33R photo-interrupter pair read raw on 8056h bits 6-7, decoded by the OS in its NMI
handler. The LCD is a 2 × 40 HD44780 module (LM035LT or Optrex DMC40267), its contrast a 5-bit
resistor ladder from U3 at 8054h [read].

**Disagreements.** The drawing's switch names put PROGRAM (S7) on sense bit 4 and PARAMETER (S8)
on bit 0. The OS answers bit 0 as PROGRAM, bit 1 as PARAMETER and bit 4 as FUNCTION: holding the
bit-4 key at power-on brings up "Remove all presets ?", which the manual ties to FUNCTION. We
follow the OS. The keypad's legends aren't on the drawing, so they come from photos and the OS.

**Recommendation.** Key codes as `firmware.md` lists them. The LCD needs the HD44780's A00
character ROM, a required ROM like every character LCD in Lemus.

## MIDI

**Facts.** A 68A50 at 8300h/8301h clocked from BRAINCLK / 9 (U67), "divide by 10 for 48KHZ, for
44.1KHZ DIVIDE BY 9", so with the ACIA's divide by 16 it runs at 31 850 baud, 1.9 % fast [read,
calc]. THRU is hardware [read]. SysEx uses Eventide's ID 1Ch [manual].

**Recommendation.** Bytes reach the ACIA at that rate, ten bits apart. The plugin passes the
host's MIDI in, apart from SysEx that isn't Eventide's (a host's tuning dumps would hold back
program changes), and sends what the OS sends. THRU isn't emulated.

## NVRAM and power-up

**Facts.** 8K of battery-backed RAM in the page window (page A0h) [fw]. Holding FUNCTION at
power-up asks "Remove all presets ?" and then "Reset the Operating System ?", and Yes to both
reinitializes the unit, which restarts on program 100 DIATONIC SHIFT [manual, service manual].

**Recommendation.** A new instance reinitializes as the manual does, then its NVRAM goes with the
session and later loads warm-boot from it (`firmware.md`).

## Constants

From `core/board.h`, `core/board.cpp`, `core/unit.h`, `core/unit.cpp` and `core/dacout.h`.

| Constant | Value | From |
|---|---|---|
| `kSampleRate` | 44 100 Hz (CLK1S) | 73.3824 MHz / 1664 [read, calc] |
| `kCyclesPerSample` | 104 PEL instruction cycles | CLK2 / 416, a PEL cycle CLK2 / 4 [calc] |
| `kClk1PerCycle` | 8 CLK1 ticks (36.6912 MHz) a PEL cycle | [calc] |
| `kBrainCyclesPerSample` | 26 E cycles (1.1466 MHz) | [calc] |
| `kPelCyclesPerE` | 4 | [calc] |
| `kBrainSlot` | cycle 0, the brain's global bus access | [assumed] |
| `kNmiDivider` | 64: NMI at 689.06 Hz (CLK1KS) | U144 HC4040 [read] |
| `kLatchDelay` | 18 CLK1 ticks, 0.5 µs: the DAC's second rank after a clock edge | U193/U194, 10K, 100 pF [read] |
| `kDeglitch` | 147 CLK1 ticks, 4 µs: the track/hold's hold | U193/U194, 8.8K, 1 nF [read] |
| synthesizer | f = 36.6912 MHz / (4096 - N), N = CC0h at reset | [read, calc] |
| `kRate` | 176 400 Hz, the analog model's rate (4 points a period) | [assumed] |
| `kVoltsFS` | 1.736 × 7.9433 = 13.79 V peak: +4 dBu at -18 dBFS, 0 dBFS = +22 dBu | Lemus level standard |
| `kAdcVoltsFS` | 2.465 V (4.93 V p-p) | CX20018 data book, R71, C19 [calc] |
| `kAdcIdle` | -5.5 LSB | auto-offset links as drawn [calc] |
| `kDacVoltsFS` | 10 V (20 V p-p) | PCM53 [text] |
| `kMurataInGain` | 0.5 (-6 dB) | [assumed] |
| `kMurataOutGain` | 0.2430 (-12.3 dB) | fitted to the service manual's distortion test |
| `kSwing` | ±13.5 V, every op-amp stage | TL072, TL074, NE5532 on ±15 V [assumed] |
| receiver | 0.8932 (+4 jumpers) or 4.75, after the legs' 100K / 110K | R4-R6, R11-R13 [read, calc] |
| pre-emphasis | -0.8 × (1 + s 65.2 µs) / ((1 + s 15.7 µs)(1 + s 1.2 µs)) | R14-R16, C12, C13 [read, calc] |
| dry buffer | 7.8 | U4B, 1K and 6.8K [read] |
| summer | -3.3 from the Murata, -0.22 from the feedback | U6A, R17, R18, R66 [read] |
| deglitcher track | -1, pole 60.3 kHz | R90, R91, C96 [read, calc] |
| attenuator | -0.47 | U27A [read] |
| sin x/x | +12.44 dB at DC, poles 29 kHz Q 1.25 | U29A [read, calc] |
| feedback pole | 15.9 kHz: Rfb about 10K with C109 1000 pF | [assumed Rfb] |
| de-emphasis | 0.524 × (1 + s 15.8 µs) / (1 + s 68.2 µs) | R101, R102, C113, R108 [read, calc] |
| drivers | +2.613 hot (pole 482 kHz), -2.727 cold (pole 161 kHz) | U33 [read, calc] |
| meter | 10/28 of the dry mix, attack 10 µs, release 0.3 s, 3.125 V full scale, 3 dB a LED | [read], release [assumed] |
| noise | A/D 1 LSB rms, D/A half an LSB of 20 V p-p, output 13.7 µV across 20 kHz (-95 dBu) | [assumed] |
| `DacOut` | ±8 points, Kaiser β 8 windowed sinc cut at 0.42 of 176.4 kHz (74 kHz), 208 phases a point | [assumed] |
| `kSettleSeconds` | 1.6 s of silent input before sleep (the delay memory holds 1.49 s) | [calc] |

## Open questions and assumptions

- **Meter release** - 0.3 s, taken. C100 lets go through the front panel's load, and the panel
  sheet's optional R18/C12 (47K, 0.33 µF) may not be fitted.
- **Meter colours** - the manual names the top yellow LED and the red CLIP LED. The other eight
  are drawn green, which no source states.
- **The Murata response** - an assumed 9th-order elliptic, 0.2 dB ripple to 20 kHz, 70 dB down
  from 23 kHz. The modules' real ripple, stop band, group delay and insertion loss are unknown.
  The input loss (6 dB) is assumed and the output loss is fitted to one test in the service
  manual.
- **MDAC Rfb** - about 10K, the AD7524's typical. It sets the feedback path's pole (15.9 kHz
  with C109) and the 33 pF poles.
- **Knob counts per revolution** - unknown. Each count is two quadrature edges, one OS step. The
  plugin draws the knob turning 0.1 rad a count.
- **The D/A model's lag inside the feedback loop** - `DacOut` centres each step, so the wet
  signal is 8 points (45 µs) late. The dry and bypass paths are delayed to match, but the analog
  feedback (wet, U31, R66, the summer) carries those 45 µs too, which the real loop doesn't.
- **LED and face colours** - from photos under unknown light: the face, the unlit LEDs and the
  lit colours (`docs/panel.json`, `colours`).
- **The CLK1S phase of READ ADC** - the firmware fixes which half the left comes in, the first
  half (BIO* low). CONVRTSH's net names say the other half, and we haven't found why.
- **The brain's bus slot** - cycle 0 of the period. U103's equations would place it.
- **U195's select order** - FREQ SELECT A taken as the second select input, from Diatonic
  Shift, against the drawing's order.
- **The A/D idle code** - -5.5 LSB, from the auto-offset logic with the links as drawn (B = 11).
  The drawing doesn't say the links are the factory's.
- **CX20018 full scale** - 2.465 V, taking the Iset pin at ground. The pin's voltage isn't on the
  schematic.
- **Noise** - the A/D, D/A and output noise levels are reasonable figures, not measurements.
- **PEL INT** - driven by flag 7 (low). The INTERRUPT net's source on INTSH wasn't traced.
- **The -10 jumpers** - the unit model has them, but the plugin runs at the factory's +4.

## Reference recordings

Vintage Digital's H3000 D/SE sample page, the Wayback copy (`sources.md`), is the only free set
we found with a dry take next to numbered programs. It is a D/SE, not an SE, so a program's
values may differ from the SE's copy of it. What we found in the guitar clips:

- **Each guitar clip is one common guitar track at gain 1.00 with the unit's return 2-8 dB under
  it.** So the clips aren't the unit's output alone.
- **The page's dry take is another track.** An FIR fit of it explains only 5 dB of the common one,
  so we don't feed it to our unit.
- **The effect is extracted as the clip minus the mean of the other 26 clips.** That leaves the
  return alone, with the MP3's coding noise. Our unit gets the common track, on the same factory
  program after a reinitialization, and the two are aligned by cross-correlation
  (`reference/tools/vd_make.py`, private).
- **MP3 at 128 kbit/s limits waveform correlation to about 0.5.** So we compare pitch, spectra and
  levels, not waveforms.
- **Pitch shifts match** (real / ours, cents, in 5-cent steps): 642 CRYSTAL ECHOES +1195 / +1195,
  723 HEAVEN +1200 / +1195, 724 HELL -885 / -885.
- **Octave spectra are within about 2 dB on most programs**, 125 Hz to 8 kHz, against the set's
  median shape.
- **Program levels spread by up to 7 dB** (real minus ours, against the set's median): 709 BIG
  CHORUS ROOM +6.5, 231 MICROPITCHSHIFT +6.3, 652 PSYCHO-PANNER -7.7, 642 CRYSTAL ECHOES -5.8.
  The D/SE's own program values and the session's mix are both possible causes, and we haven't
  settled it.
- **The drum clips are the dry kit with the effect over it**, the kit at 0.80 on the left and
  0.67 on the right.

22 of the 27 guitar programs are on the SE (15, 152, 171, 306 and 423 aren't). YouTube demos of
real units with program numbers are listed in `reference/recordings.md` (private) and haven't been
used yet.
