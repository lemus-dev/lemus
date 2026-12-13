# BBE 362: what we know is wrong, and the plan

What the model gets wrong or hasn't checked, as the research and the comparisons with real units
found it (`docs/research.md`), and what is planned. The target is the original 362, schematic Rev A
(1993). There is no measured unit: the references are the XR-1071's data sheet, the 362's calibration
procedure and manual, and recordings of real units (below).

## Known inaccuracies

### Sound

- **The detector.** Its law's shape and times are the NJM2153's (the XR-1071's listed replacement):
  63 % of the boost 15 dB over the floor, attack 100 us, recovery 500 ms. Its floor is -65 dBV, 15 dB
  under the NJM2153's, fitted to a real 362's passages and the calibration procedure's 5 kHz check
  (research.md). The unit's boost is still 0.2-0.9 dB over the model's in those passages (10 ms
  frames, 3-6 kHz), inside the frames' 1.1 dB spread. Waits on data: a recording of a 362 with a tone
  at several levels at PROCESS MAX, or a level-stepped passage with its settings on screen.
- **LO CONTOUR's taper.** An audio taper reading 10 % at mid-rotation (the data sheet's "audio taper";
  the 362XL's 100KC). A C taper at 15 % would move noon about 1 dB at 50 Hz. Waits on data: the 362's
  own pot, or a recording at noon with a bass tone.
- **CLIP.** Sheet 2 as drawn can't light; the 362XL's topology is used. It comes on between +13 and
  +14 dBu in at noon (5.2 V peak out); the manual says 3 dB below clipping (about +15 dBu out).
  The circuit's point kept (decided 2026-12-03); the manual's is a known difference. Waits on data:
  a video where the LED and a known level show together.
- **FUNCTION's threshold.** Pin 16's switch point is assumed two diode drops over V- (-10.6 V): 18.7 ms
  to bypass, 0.47 s back. Waits on data: a video where the LED and the sound both show a press.
- **The mid band.** The data sheet's A_MB (1.6 dB) disagrees with its Figure 3 (about 0 dB at 1 kHz
  with DEF at zero); the model follows the figure.
- **Not modelled:** hum (no source gives a figure); the VCA's own distortion (not given; the
  chip's 0.01-0.02 % THD at 1 V rms is below the model's own); POWER's fades are estimated from the
  reservoirs and the chip's draw.

### Behaviour and features

- **Not emulated:** the rear (the jacks and the mains selector do nothing the plugin could use).
- **End caps:** units with red caps exist; the view draws the measured unit's blue (decided 2026-12-03).

### UX

- **The knobs' readouts** count the dots, MIN 1 to MAX 9: the panel prints no numbers. The key list
  says so.

### Reference data

| Unit | Where | What it has | Known settings |
|---|---|---|---|
| A 362, racked (SynthMania) | `private/reference/recordings/youtube/U14ELP7j_No*` | instruments and loops through it, FUNCTION in and out, the knobs moved on camera | FUNCTION read from the video; knobs fitted. A/B scenes 474-480 (`private/reference/scenes`) |
| A 362 (MUSICIAN GeeK) | `private/reference/recordings/youtube/FU6G5yQ89gs*` | guitar played live, in and out | FUNCTION and PROCESS read; LO CONTOUR not. No repeats to pair: not usable |
| A Sonic Maximizer (Prologue Studio) | `private/reference/recordings/youtube/K279oEihzgs*` | white noise in and out, mixes | unknown; not a 362 Rev A (research.md) |
| A Sonic Maximizer's phase shift (Eric Harbauer) | `private/reference/recordings/youtube/K7irhEwMtV8*` | a measurement on a scope | unreadable at the video's size |

## Budget

- **CPU:** `bbe362bench`'s worst workload under 0.5 % of a core at 48 kHz on an M5 Max (0.005 s per
  second of audio). Last measured: 0.38 % (sine-1k-18), 0.0038 s/s, 2026-12-03.
- **Check set baseline:** 2026-12-03 (cpu round 1; ux round 1 bit-exact against it), golden renders `build/bbe362-golden-3` (with
  the asleep workload); plugintest all pass; host test all pass; corners hold; service checks 9/9;
  paced deadline 0 misses at 128 (worst 0.9 %) and 1024 (worst 2.1 %); auval passes. No SPICE suite: the chip's insides aren't published, the
  data sheet's figures are the reference (`tools/research/fit_xr1071.py`).

## Plan, in order

Nothing open that the data can settle; see "Known inaccuracies" for what waits on data.

## Tried and dropped

- CPU, what's left (2026-12-03, at 0.38 % of a core): the detector law's pow is 16 % of the time
  (0.06 % of a core); a table or a cheaper exp would cut it but isn't bit-exact. The two channels in
  one vector might save a third; a refactor for a plugin at 0.004 s/s, not done.

## Declined

## Done

- 2026-12-13, release 0.1.0 beta. The first tag didn't build from a clean tree: HardwareView.h
  included an uncommitted shared header (host/Rack.h) that another change in progress had added to
  the working copy, and a path commit of machines/bbe362 took it in. The view's size went back to
  literals (the same values) and the tag moved. Lesson: build from `git archive` of the commit
  before tagging, not from the working tree.
- 2026-12-13, ship gate: listened to (A/B 474-480) and played. Checked against every
  common_gotchas.md entry: the plugin test gains NaN and infinity in (0.3 s mid-tone; finite, and
  the tone back as after silence, 0.000 dB); each file includes the headers it uses (the Linux
  trap). No `long`; no boot; no sequencer (a 1 s tail); the idle panel draws nothing. Bit-exact
  against golden-3.
- 2026-12-12, ux: LEVEL (what 0 dBFS is in dBu, -2 to +24, default +8) replaced by the RAT's INPUT
  (-12 to +24 dB, default 0, a gain in front of the unit gliding over about 10 ms, the output not made
  up for it; 0 dBFS stays +8 dBu at the jacks). The gotcha: LEVEL was a new kind of bar control, copied
  from te-comp-2a without asking, for the job the RAT's INPUT already did in a released plugin. Decided
  2026-12-12: the RAT's INPUT here, and a new kind of bar control is asked about first. Bit-exact at the
  default against golden-3; plugintest, host tests, corners (INPUT's ends), service 9/9, paced deadline
  0 misses (worst 1.2 % at 128, 0.8 % at 1024), auval.
- 2026-12-03, ux round 1: the CONTRIBUTING.md list against the RAT, LA-2A and the 1U racks (QuadraVerb
  GT, Bass Station Rack). Three findings, fixed: the knobs' tooltip carried a note the others don't
  ("NAME  value" now); the key list repeated the shared mouse line; PROCESS's line said 9 dB at 5 kHz
  where the model and the procedure give 8. Holding: the bar from host/PanelFrame.h, drag/Shift/
  double-click/wheel as the others, warm load, POWER from cold, the whole state in the session, no
  ROMs, Space left to the host, parameter names as the LA-2A's, the panel measured. Bit-exact.
- 2026-12-03, cpu round 1: bench gains an asleep workload (the plugin's asleep path, Unit::idle):
  0.08 % of a core against 0.31 % awake on silence. The law skipped at PROCESS MIN (exact). Bit-exact
  against golden-2; worst workload 0.38 % (sine-1k-18), 0.0038 s/s on an M5 Max; the oversampler
  (polyphase IIR half-bands, both chains in one vector) and the filters come to about 17 ns per
  channel per oversampled sample, nothing fidelity-neutral left worth taking.
- 2026-12-03, accuracy round 2: the other recordings. None settles LO CONTOUR's taper, the
  detector's law or CLIP: MUSICIAN GeeK's is live playing with no repeats, Prologue Studio's unit
  isn't a 362 Rev A, Eric Harbauer's plot can't be read (research.md, "Reference recordings"). No
  change; what's left waits on data.
- 2026-12-03, accuracy round 1: A/B scenes 474-480 from SynthMania's 362 (seven passages, FUNCTION
  in against the same loop bypassed). The detector's floor -50 -> -65 dBV: the high band's boost
  against the unit's, median gap 0.95 -> 0.47 dB (10 ms frames, 3-6 kHz, four PROCESS MAX passages);
  long-term fits 0.59/0.48/0.66/0.48/0.51/0.37/0.86 -> 0.47/0.48/0.53/0.37/0.48/0.37/0.81 dB rms;
  the calibration procedure's 5 kHz PROCESS MAX check -2.22 -> -1.92 dBu (-2 asked). Noise figures
  unchanged. CPU unchanged (0.38 %).
- 2026-12-03, build: phases 0-5. The model within the calibration procedure's +-0.5 dB at all six
  test points and the data sheet's noise figures within 0.2 dB; 0.43 % of a core.
