# TR-606 model: how the board runs

What `core/` does with the netlists (`docs/circuit/` has the circuits part by part, `docs/firmware.md`
the CPU board).

## The board

- **Sections:** BD, SD, the toms (one netlist: LT and HT share their noise VCA and envelope), CY,
  the hats (one netlist: OH and CH share the VCA Q37, the high-pass and LEVEL). Shared: the trigger
  and accent driver (`trig.cir`), the noise generator, the metallic source, the mixer.
- **Lines from the CPU:** the instrument data on PE/PF as they are at every sample, not only during
  a step (between steps the CY and HT lines idle high; the voices ignore them while TRIG is low,
  each checked in its netlist), at +B (6 V); the trigger port PI2 into `trig.cir`, whose TRIG is
  the voices' common trigger and carries the accent as its height (4.76 V, up to 14.3 V at AC
  LEVEL MAX, `docs/circuit/trig.md`).
- **Rates:** the board runs at twice the host's rate below 80 kHz (88.2 or 96 kHz), once at 88.2 kHz
  and up, and decimates. The metallic source, the cymbal, the hats, the snare and the mixer run
  twice as fast again (176.4 or 192 kHz) below 150 kHz: the swing VCAs switch within a sample and
  IC12B peaks near 30 kHz, and at 96 kHz the cymbal was 16 % off ngspice against 4 % at 192 kHz
  (`docs/circuit/cy.md`); the hats likewise (16 % against 3.4 %). The other sections reach the
  mixer through half-band interpolators, the group's through a delay of the same length.
- **Trigger edges:** each edge of the trigger port steps the trigger circuit and the sections it
  reaches in 8 substeps, the first 8 by backward Euler (the toms' envelope otherwise rings over its
  rail as Q306 charges C303 in 20 us, `docs/circuit/toms.md`).
- **The trigger line** is loaded as on the unit: each section's netlist draws TRIG through a 1 ohm
  sense resistor (its `itrig` output), and the board feeds their sum back into `trig.cir` as a
  current (`iload`) a sample later. Q11's collector supply (R53 100 ohm, C14 47 uF) and its base drive
  then sag with what the step's voices take: an accent on several voices at once is a little lower.
- **Op-amps** are single-pole with slew limits and clip softly inside their single +15 V supply
  (the solver's `vmid`): the 2904s from 0 to 13.4 V, the 4558s from 1.5 to 13.5 V
  (`core/netlists/models.cir`).

## Noise

A Gaussian white source at Q31's junction (`nz`), scaled at prepare() so the noise test point (IC10b's
output) reads the notes' 130 mV rms: the circuit's response to a 1 mV impulse gives its gain (a
volt would clip IC10b). The output carries IC10b's 7.5 V bias, which the toms' Q309 needs.

## The metallic source

Six band-limited squares (polyBLEP), 0 to 4.8 V, high half the period. Nominal T = 0.291 RC with
each oscillator's R and C, as both reference units' line spectra show (the HD14584B's typical
thresholds would give 0.483 RC, 1.7 times slower; `docs/circuit/metal.md`): 336.9, 731.2, 1041.3,
409.1, 511.4 and 609.3 Hz. The unit Lemus plays has Alex Ball's: 312.2, 747.7, 1108.2, 389.2, 538.4
and 600.15 Hz. Before S/N 148400, R226's 330k puts the first 2.06 times higher.

## The tempo oscillator and the open hat

`core/tempo.h`: TP-3 is 8 ms at FAST and 65 ms at SLOW as trimmed (the notes' adjustment), VR1's C
taper a two-segment law (a calibration item). The oscillator gives a pulse of about 2.2 us each
period to the open hat's shut-off (D1, R6 into C41). That is under one step of the hats' rate, so
each pulse is one step at the level that puts the same charge into C41 (R6 x C41 is 0.84 ms, so the
charge goes as the drive over the resistance; `VoiceBoard::Impl::tclkLevel`). Each pulse adds about
10 mV to C41; around 0.5 V Q24 empties the open hat's envelope: the open hat lasts about a quarter
note at any tempo, whatever clock the sequencer follows.

## Sleep

A section sleeps once its output (its LEVEL pot's wiper) has stayed within 10 uV (0.1 mV for the
sections fed noise or the metal squares, which leak a little at rest) for 0.1 s and no timing
capacitor (0.1 uF and up) has moved more than 5 mV; its tools' outputs don't count. The plugin
outputs exact zeros once every section and the mixer sleep. The noise generator and the metallic
source run on.

## Calibration

`Calibration` (core/voiceboard.h) holds the metal oscillators, the noise level, the two revisions
that change the sound (R226, IC10) and part values by "section.param" for fitted units.
`unitCalibration()` is the nominal unit at the target revision; the accuracy rounds fit it to the
recordings (`docs/improvements.md`).
