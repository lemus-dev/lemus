# The audio path after the DM3AG

No schematic of the board is public (searched 2026-11-28; the service manual refers to one). What is
here is the service manual's text (5.1) and its parts list, and an inference from the parts that
come in fours and eights; the recordings then fit it (docs/improvements.md).

## The DAC

PCM54HP (U18), 16 bits, +/-3 V voltage output (data sheet); the DM3AG's 18-bit output reaches it with
the two extra LSBs through R63 (300K), R73/R74 (100K), R75 (100 ohm) (SM 5.1). R90 (10K trim) sets
its MSB (SM 6.3); not modelled (linear).

## The hold capacitors

The DAC's output goes through R68 (470 ohm) to the CD4052 (U19), which the ASIC switches between
OUT 1 L/R and OUT 2 L/R (SNH0, SNH1, SNHIN). Each output holds on a capacitor. The parts list has four
1,000 pF film (C48, C49, C57, C58) and four 0.022 uF (C26-C29). With 1,000 pF and R68 plus the
switch (about 0.7 us), the capacitor follows the DAC in a fraction of its slot (a quarter frame,
5.3 us, less the DAC's settling); with 22 nF it couldn't. The model: in its slot the capacitor takes
`holdCharge` of the step to the DAC's output (`core/analog.h`): fitted, 0.50 on the HR-16's unit,
0.43 on the HR-16:B's (a time on of about half the RC).

## The filter

"Each output section (1/4 of U20, 1/4 of U21, and misc. resistors and capacitors) serves the dual
purposes of filtering and buffering (with a little gain added in)" (SM 5.1). U20/U21: TL084 (LF347).
In fours and eights: R55-R62 5.6K (8), 2,200 pF film (8), R64/R67/R69/R72 1K (4), R65/R66/R70/R71 2K
(4). The model: a buffer on the hold capacitor with gain 1 + 1K/2K = 1.5, then an equal-component
unity-gain Sallen-Key low-pass (5.6K, 5.6K, 2,200 pF, 2,200 pF): f0 12.9 kHz, Q 0.5
(`core/netlists/output.cir`). Two units' responses fit the gain there better than in the filter
(where it would make Q 0.67): docs/improvements.md.
It runs at four times the frame rate, discretised exactly for its held input; `tools/spice/suite.py`
checks it against ngspice (within 0.002 dB to 20 kHz).

## VOLUME and the jacks

OUT 1 through the VOLUME slider (J11; a 10K linear stereo slide pot), OUT 2 straight. A jack with
one side plugged takes both sides' mix (OM p.4): a mono bus gets (L + R) / 2.
