# BBE 362 Sonic Maximizer

Emulation of the BBE 362 Sonic Maximizer as drawn on its schematic, Rev A, 23 February 1993: machine
`bbe362` in Lemus FX, plugin `bb-exciter-362`. No firmware.

Each channel is the input network, one half of the Exar XR-1071 "BBE II" chip and the output network,
run at twice the host's rate (core/xr1071.h, core/unit.h). The chip's blocks are its data sheet's:
the band split, the high band's VCA driven by a peak detector and PROCESS, the bass boost through LO
CONTOUR, the output summer. The values the data sheet doesn't print are fitted to its response
figures; the detector's law and times are the NJM2153's, the chip NJR lists as its replacement, with
its floor fitted to a real 362 (docs/research.md). Also modelled: the chip's hiss, the rails' swing, FUNCTION's bypass ramp on pin
16, the CLIP LED circuits, and POWER (the reservoirs holding, a power-on starting in bypass).

## Artwork

The unit needs no ROM. Its brand marks are artwork places, filled from your own files when your ROM
folder has them (the host's Artwork pop-up lists them): `artwork/bbe362/model` (the 362 SONIC
MAXIMIZER legend on the left cap), `process` (BBE PROCESS over the controls) and `maker` (the logo on
the right cap), each an SVG or a PNG drawn as it looks, fitted to its box (plugin/PanelData.h).
Lemus ships none.

## Using it

The front is the unit's: LO CONTOUR, PROCESS, FUNCTION (in: the process, green; out: bypassed, red),
POWER, and the CLIP LEDs. The knobs read in their nine dots, MIN 1 to MAX 9. The bar under the panel
has what the front doesn't:
- **INPUT** (−12 to +24 dB, default 0): a gain in front of the unit, to hit it harder or softer. The
  output isn't made up for it. At 0 dB, 0 dBFS (a sine's peak) is +8 dBu at the jacks, so the 362's
  −10 dBu nominal comes in at −18 dBFS.

Stereo in and out are channels A and B; mono uses A.

## Building and tools

    cmake -S lemus -B build/bbe362 -DLEMUS_MACHINES=bbe362
    cmake --build build/bbe362 -j --target bbe362plugintest bbe362render bbe362bench bbe362corners

- `bbe362render`: a WAV through it; a sine with its level, THD and the VCA's gain over time; the
  response; the hiss; the CLIP LED against level; FUNCTION's timing; a benchmark.
- `bbe362bench time | golden DIR | check DIR`: the workloads' CPU, golden renders, bit-exact checks.
- `bbe362corners`: the controls' extremes: bounds, silence, NaN, the hiss.
- `bbe362plugintest [OUT_DIR]`: the processor headless: sleep, POWER, FUNCTION, the knobs, CLIP,
  stress, rates, mono, state; PNGs of the view.
- `tools/service/check.py`: the unit's calibration procedure and the data sheet's noise figures.
- `tools/research/`: the data sheet's figures digitized and the chip's values fitted to them.

## Status

Beta, 0.1.0 (2026-12-13). Numbers, at 48 kHz:
- **The 362's calibration procedure** (`tools/service/check.py`): 9 of 9. The six level checks within
  0.38 dB of the procedure's (+-0.5 allowed); noise -94.8, -92.9 and -113.0 dBA (the data sheet: -95,
  -93, -113).
- **The XR-1071's data sheet:** Figure 3's five curves within 0.06-0.08 dB rms each, Figure 5's bass
  boost within 0.04 dB rms.
- **Against a real 362** (SynthMania's, seven passages, FUNCTION in against the same loop bypassed):
  what FUNCTION does within 0.37-0.81 dB rms in third octaves, 40 Hz-10 kHz.
- **CPU:** 0.38 % of a core at most (0.0038 s/s on an M5 Max), 0.08 % asleep; bit-exact against its
  golden renders.

## Known differences

docs/improvements.md. Not emulated: the rear (the jacks and the mains selector), hum, the VCA's own
distortion.
