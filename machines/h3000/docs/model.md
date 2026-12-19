# The model

How ev-fx-3000 runs the H3000-SE: the board (`core/board.*`) with the real OS and our PEL boot
loader, between models of the analog stages (`core/unit.*`), and the plugin around them
(`plugin/`). `research.md` says where each value comes from.

## Board timing

One PEL instruction cycle (4.5864 MHz) is the board's unit of time, and a 44.1 kHz sample period
is 104 of them. In that time the brain runs 26 E cycles (4 PEL cycles each) and the frequency
synthesizers count 832 CLK1 ticks (8 a PEL cycle).

`Board::runPeriod()` runs the brain and the three PELs side by side: whoever is furthest behind
goes next, the brain one instruction or a PEL one instruction. So a brain write lands among the
PELs' cycles where it falls, which the OS's PEL loader needs because it paces its words by its
own instruction times and doesn't poll. Each PEL's IN and OUT reach the global bus at the cycle
it is on, so READ ADC, the status word's odd/even bit and BIO* (low while the cycle is in the
first half, or while BIOZ ENABLE is latched) all see the time within the period. The brain's own
bus access waits for cycle 0 of the next period (`firmware.md`, "The global bus").

At each period's start (the CLK1S edge) the board latches BIOZ ENABLE, lets RESET TO PELS go if
PEL RESET is 1, counts the NMI divider and moves the knob, and takes the A/D's two codes for the
period. The DAC clocks run on their own grid inside the period: each synthesizer edge (or fixed
strobe, by U195's select) sets FSYN STAT, loads the second latch 18 CLK1 ticks later, and puts a
DAC event 147 ticks after the edge (the end of the 4 µs hold) with the latched code. The unit
gets those events with their exact CLK1 times.

## The unit at 176.4 kHz

The analog side runs at 4 × 44.1 kHz, four points a sample period per channel, so both
converters' clocks fall on its grid:

- **Input** - host samples to volts across the XLR (`kVoltsFS`), the receiver (with the legs'
  100K / 110K), the input level MDAC, pre-emphasis, then the dry buffer (kept for the mix and the
  meter) and the input Murata into the summer with the analog feedback.
- **A/D** - the sample/hold's volts to a 16-bit code at 2.465 V full scale, inverted, plus the
  -5.5 LSB idle code and 1 LSB rms of noise. The right converts at the period's start and the
  left from the point half a period before.
- **Board** - one period with those two codes.
- **D/A** - each DAC event a band-limited step (below), inverted as the PCM53's turned-over data
  is, plus half an LSB of noise.
- **Output** - the deglitcher's track pole, the 0.47 attenuator, the output Murata, the 1.59 Hz
  coupling and sin x/x make the wet signal. The feedback MDAC (with its 15.9 kHz pole) feeds the
  summer, and the mix MDAC sums dry and wet into the de-emphasis and the two drivers, hot minus
  cold, plus 13.7 µV of output noise.
- **K1** - with RELAY DRIVE off, the output is the input XLR's volts instead.

Every op-amp stage clips at ±13.5 V. The filters are bilinear transforms of the stages' s-domain
responses, prewarped where it matters. The Muratas are `core/murata.h`, five biquads each.

**Resampling.** The host's rate goes to 176.4 kHz and back through `core/resampler.h` (24 taps a
side, cut at 0.9 of the lower Nyquist frequency). At 176.4 kHz there's no resampling. The output
goes through a FIFO primed with the whole delay, so the plugin reports a fixed latency:

| Host rate | Latency (samples) |
|---|---|
| 44.1 kHz | 39 |
| 48 kHz | 40 |
| 96 kHz | 50 |
| 176.4 kHz | 12 |

## D/A as band-limited steps

Each PCM53 holds its code from one clock edge to the next, and its clock (a synthesizer at 22-88
kHz, or CLK1S) isn't the host's. `core/dacout.h` renders each update as a step at its own time:
a Kaiser-windowed sinc (β 8, cut at 0.42 of 176.4 kHz, 74 kHz), integrated, ±8 points wide, with
a table for each of the 208 CLK1 phases within a point. So the hold's sin x/x droop and its images
up to 88.2 kHz stay in for the output stages to shape, as the unit's do, and a pitch shift's
clock lands where it should.

Centring the step makes the D/A 8 points (45 µs) late. The dry mix and the bypass path go
through 8-point delay lines so they meet the wet signal in step at the mix MDAC and at K1. The
analog feedback loop carries those 45 µs too (`research.md`, open questions).

## Sleep

Once the input has been silent (under -200 dBFS) for 1.6 s, longer than the delay memory's
1.49 s, and the output has settled, the unit sleeps:

- **Settled** - the output's power over the last 0.8 s within 1 dB of the 0.8 s before, and every
  0.1 s block under -40 dBFS. By halves rather than block by block, so a modulated program's hiss
  (222 FLANGER's swings 6 dB with its sweep) settles too.
- **The hiss tail** - a 10th-order all-pole filter fitted (Levinson-Durbin) to each channel's last
  0.25 s, driven by white noise, so the hiss goes on with the same spectrum and level. It isn't
  turned off.
- **Asleep** - the PELs, the delay memory and the analog stages stop where they are.
  `runSampleHeld()` keeps the brain running at its own time, with the LCD, keys, knob, MIDI and
  NMI, so the panel works while it sleeps.
- **Waking** - any input, key, knob turn or MIDI byte, and it carries on from where it stopped.

The hiss asleep is about -88 dBFS.

## Levels

0 dBFS at the host is +22 dBu at the XLRs (a sine's peak), so +4 dBu is -18 dBFS, the Lemus level
standard. The plugin runs with the +4 jumpers fitted, as the factory shipped it. After the
reinitialization the OS sets the levels to -8 dB in and out, and at those a sine at -18 dBFS in
comes out at -18.0 dBFS. That is what the Muratas' insertion loss was fitted to
(`research.md`, "Murata filter modules").

## Power, booting and the relay

- **K1 at rest** - while the plugin is off (POWER), while the OS starts, and with no ROMs, the
  output is the input, delayed by the plugin's latency so nothing jumps when the unit takes over.
  Once the OS runs, RELAY DRIVE (and LINE) decide.
- **Starting** - the OS runs from reset on a worker thread without audio, as fast as the computer
  can: a warm boot (6 s of the unit's time) from the session's NVRAM, or the factory
  reinitialization the first time (`firmware.md`, "Power-up"). Rendering offline, the plugin
  waits for it (up to 20 s) so a render doesn't start bypassed.
- **The session** - keeps the NVRAM and whether POWER is on. POWER off keeps the NVRAM, as the
  battery does, and POWER on boots from it.

## Mono

A mono input goes to the left input only, the way a mono cable into the left XLR would (the
inputs aren't normalled). Most of the H3000's mono-in algorithms read only the left input. A
mono output is the average of both outputs.

## MIDI

The host's MIDI goes into the 68A50 at the board's rate. SysEx that isn't Eventide's (ID 1Ch) is
dropped first (`firmware.md`, "MIDI"). What the OS sends goes back to the host as whole messages,
and a message still being sent waits for the next block.

## Cost

About 14 % of one M5 Max core at 48 kHz, so 0.14 s of work for each second of audio. The paced
deadline test misses no blocks at 128 and 1024 samples.
