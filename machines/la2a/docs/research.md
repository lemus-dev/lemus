# Research: Teletronix LA-2A

Target: the Teletronix LA-2A as drawn on S-1014-1J (dated 12-21-65, revised 3-18-66), in the
instruction manual LA-2A (3-66), with T4A cells. Files: sources.md. The circuit part by part:
circuit.md.

## Reference data

- **SignalTrain LA-2A** (Colburn and Hawley 2019, CC BY 4.0, Zenodo 3824876, v1.1): paired input and
  output recordings of one unit at 44.1 kHz, PEAK REDUCTION 0-100 in steps of 5, in both positions of
  its Compress/Limit switch, the gain fixed. The stimulus is the same 20 minutes of music and
  synthetic sounds at every setting (Yu and Fazekas 2025, section 4.1). Their paper names the unit "a
  Universal Audio LA-2A" (Hawley et al. 2019, section 3), so it is a reissue with UA's own T4 cell
  (below). This is the measured unit: the cell model is fitted to it. The paper gives no levels
  ("input and output gain knobs were left fixed"): the unit's gain comes from the PEAK REDUCTION 0
  file, and the input's level is fitted with the cell (Levels, below). The reissue was first sold in
  2000 (UA's revision history) and still is.
- **Moore 2025** (Huddersfield, AAM): six units, three vintage Teletronix and three UA reissues,
  measured with a Metric Halo interface (EBU R68, -18 dBFS = +4 dBu). Frequency response 30 Hz-15 kHz
  within 0.50-1.34 dB, the worst parts below 30 Hz (-2.2 to -3.5 dB) or above 14 kHz (-5.2 to
  -5.5 dB on two units); THD at 6 dB of gain reduction, +4 dBu in, 0.8-4.2 % at 1 kHz, the third
  harmonic 10-20 dB over the second; tone bursts: attack 33-81 ms (mean 53), release 449-1,670 ms
  (mean 917). Summary tables only, no raw data. These set the spread.
- **The manual** (page 2): gain reduction up to 40 dB; THD under 0.35 % at +10 dBm and 0.75 % at
  +16 dBm; response +-0.1 dB 30 Hz-15 kHz; noise 75 dB under +10 dBm; gain 40 dB; output +10 dBm
  nominal, +16 dBm maximum; release about 0.06 s to 50 %, then 0.5-5 s to complete, "depending upon
  amount of previous reduction"; output source impedance about 150 ohms at 800 Hz. Page 3 says 1 to
  15 s for the slow part. Figure 1: the static curve, breakaway at -30 dBm in, flat at +5 dBm out
  from -20 to +2 dBm in, at a gain of 30 dB.
- **Stroe 2018** (Huddersfield MSc, CC BY-ND): home-built EL-panel cells, measured: CdS with a green
  panel, 63 % of the reduction in 90 ms, all of it by 1500 ms; release after a 5 s burst 1600 ms,
  after 1 s 1200 ms, after 300 ms 150 ms (the memory). EL panel capacitance 1.6-2.3 nF.
- **UA's own notes** (WebZine 2003, Shanks): attack averages 10 ms and depends on frequency; the cell
  "really seems [to have] a time constant of several minutes" and can be trained by running material
  through it for a minute or two; panel ageing raises the threshold and changes the release. The
  reissue's T4 holds the EL panel and two photo resistors pressed against it, one for the gain and one
  for the meter (June 2003); they are custom CdS parts that "don't respond like the typical 'cad'
  cells" (July 2003). So one gain cell, not the T4B's two.
- **UA's reissue manual** (`private/docs/ua-la2a-manual.pdf`, 2002): the side chain's schematic
  (Figure 6) is the 1966 drawing's but for C11, .1 uF where the drawing has .01. With a 2 nF panel that
  is 1.4 dB more voltage on it, which the fitted light law takes up. R37 is "factory set for a flat
  side-chain response (clockwise)"; R3 is set clockwise and turned down only on the hotter unit of a
  stereo pair. "Very fast attack time"; the release "40-80 milliseconds" to about half.
- **An owner's report of GAIN** (Gearspace, "LA2A configure"): +4 dBm in comes out at +4 with GAIN at
  15, and overloads at +18 from 37. On a log law that is 10 % of the track at half rotation.

## Blocks

### Input transformer T1 (UTC HA-100X)

- UTC catalogue (1963, 1970): Hipermalloy core, primary taps 50-600 ohm, secondary 60k, +-1 dB
  30 Hz-20 kHz, +16 dBm maximum. The curve: about -2 dB at 20 Hz, -1 dB at 30 Hz, about -1 dB at
  20 kHz, test conditions not stated.
- GroupDIY teardowns: 900:9000 turns (1:10), 31 UI laminations of 80 % nickel; primary 64.7 ohm
  (1-6, 3-4 strapped), secondary 3.04k; 2128 H on the secondary at 120 Hz (an LCR meter, Q 1.7), but
  180-380 H at 20 Hz and 0.1 V on the same unit.
- The 1966 drawing uses the whole primary (600 ohm) and the whole secondary.
- **Recommendation:** referred to its secondary (the source and primary resistance times 100, an
  ideal 1:10 gain), with the magnetising inductance and leakage and the secondary's capacitance as
  parts. The catalogue curve with UTC's own 600-ohm/60k terminations gives a primary inductance of
  3.3 H (330 H on the secondary), which agrees with the 20 Hz measurement; the LCR's 2128 H is at a
  higher level. Start at 330 H; fit it, the leakage and the capacitance to SignalTrain's lowest
  PEAK REDUCTION recordings (no compression: the unit's own response). The core's hysteresis
  (Holters and Zolzer DAFx-16, Jiles-Atherton) is an accuracy item: low-frequency distortion of a
  nickel core falls under 0.001 % above 50 Hz at normal levels (Whitlock, Jensen).

### The optical attenuator and the T4A

- R6 68k in series, R7 2.7k to node B, the photocell from B to ground, R1 GAIN (100k) across it.
  The side chain is taken at node A, between R6 and R7, so it sees the attenuated signal plus a
  little of the input: a feedback compressor that R7 pushes towards limiting. Forty dB of reduction
  needs the cell near 700 ohm.
- Later units add a switch across R7: Compress shorts it, Limit leaves it in (GroupDIY, consensus of
  the thread, both the 1965 Teletronix and the 1968 UREI drawings). This drawing has no switch, so
  it is always in Limit. Vintage King's revision history (read as a summary, not verbatim): the
  switch came with Revision 2A (Babcock, "silverface", about serials 573-1000, 1965-67) on the rear
  panel in place of an octal jumper socket, some later units still without it; on the rear through
  UREI's units (to 1969) and the 1979 and 1992 reissues; on the front only on UA's reissue (2000-). SignalTrain's Compress recordings are the same circuit with R7 shorted:
  more fitting data.
- The cell: an EL panel (drawn as a capacitor, 2.2M across it) lit through C11 by the 6AQ5A's plate,
  shining on CdS. UREI's T4B used a Clairex CL-505L (no data sheet found) with a fast CL-705HL in
  parallel on the gain cell (IGS teardown); UA's reissue cell a GSI panel and Silonex NSL cells with
  4.7 nF in series with the panel.
- EL light: the Alfrey-Taylor law B = B0 exp(-b / sqrt(V)), b about 50-63 sqrt(V) from Sylvania's 1961
  curves, threshold 40-50 V rms, about linear in frequency to 1 kHz, the light following each half
  cycle within microseconds. The real unit's reduction is flat within a dB from 250 Hz to 4 kHz but
  falls for bass-heavy passages; rounds 6-9 fit that as a shelf on the voltage the light law sees
  (round 9: below 144 Hz, 0.53 deep; improvements.md). Above it the light still rises with frequency
  (round 9: a second shelf, +2.1 dB of voltage over 3.0 kHz, about twice the light), which the real
  unit's hits show though its static curve hardly does (a feedback limiter's loop takes up a
  brighter panel); the T4's frequency law is still flatter than Sylvania's panels' from 200 Hz to 3 kHz. The panel is a capacitor with the phosphor
  between insulating layers: the charge a half cycle moves builds a voltage against the drive, and in
  steady state the next half cycle moves it back, so the panel lights its two half cycles alike even
  when the drive's differ (core/t4.h, elCharge; round 7).
- CdS (Clairex 1978 handbook, type 5): R = k E^-gamma, gamma about 0.55-0.8; rise and decay slow
  down at low light (rise 0.14 s at 1 fc, 10 ms at 100 fc; decay 0.11 s and 14 ms); light history
  changes the resistance by 5-27 % over minutes to hours.
- **Recommendation:** core/t4.h. The panel's light from its voltage by the Alfrey-Taylor law, with
  no afterglow to speak of; the photocell as free carriers and traps (fast recombination, slow
  release), which gives the two-stage release and its memory from one mechanism. The constants are
  fitted to SignalTrain's Limit recordings (the Compress ones held out), b and gamma held to the
  ranges above, then checked against Moore's figures. A slow third state for the minutes-long
  training is an accuracy item (improvements.md: a long loud passage is reduced too little). A second,
  fast cell in parallel is the T4B's; UA's reissue cell has one gain cell, and one fits.
- The cell's resistance also depends on the voltage across it a little (CdS is slightly non-ohmic),
  which makes odd harmonics at any frequency: Moore's third harmonic, flat from 63 Hz to 1 kHz at
  -28 to -42 dBc during reduction, points there rather than at gain ripple. Moore's Table 2 (units
  2, 4, 6 are the Teletronix ones; 1, 3, 5 UA reissues), +4 dBu in, 6 dB of reduction, 2nd / 3rd in
  dBc:

  | Unit | 63 Hz | 125 Hz | 250 Hz | 500 Hz | 1 kHz |
  |---|---|---|---|---|---|
  | 1 | -47.3 / -31.7 | -50.2 / -32.2 | -50.9 / -32.5 | -51.5 / -32.5 | -51.5 / -32.5 |
  | 3 | -59.4 / -32.1 | -71.1 / -33.7 | -67.5 / -35.2 | -72.1 / -34.6 | -74.8 / -33.8 |
  | 5 | -71.3 / -34.0 | -65.4 / -35.1 | -64.0 / -35.0 | -64.0 / -34.1 | -64.2 / -33.2 |
  | 2 | -63.6 / -30.6 | -66.2 / -29.8 | -69.1 / -29.2 | -76.0 / -28.6 | -71.8 / -27.9 |
  | 4 | -81.2 / -61.9 | -56.7 / -37.5 | -57.3 / -37.5 | -58.0 / -37.5 | -58.0 / -37.4 |
  | 6 | -55.4 / -39.6 | -67.4 / -41.8 | -62.0 / -42.6 | -58.2 / -41.8 | -56.8 / -40.8 |

  With a linear cell the model's distortion is the side chain's ripple alone, falling 12 dB an
  octave (1.1 % at 63 Hz, 0.01 % at 1 kHz). The model's cell is i = g v (1 + a V^2) (la2a.cir's
  wcubic, tools/fit/moore_thd.py, fitted to unit 4 at 1 kHz). The 63 Hz figures also bound the
  ripple that reaches the cell, which the 10 ms envelopes can't see: they are in la2afit's error, the
  reissues' since round 5 (2nd harmonic no higher than -47.3 dBc, 3rd than -31.7). Rounds 3 and 4
  held the 2nd to the Teletronix units' -55 with an EL afterglow of 8 ms, which a hit can't have.

### V1 (12AX7A) and the overall feedback

- Two common-cathode stages, unbypassed cathodes, about 20 dB of feedback from the output stage's
  middle (node X) through R21 100k / R22 33k (C4 50-380 pF across R22) into V1a's cathode through
  R11 68k, DC-coupled.
- Tubes: Koren's equation, our own fit to the data sheets (below).

### V2 (12BH7A), the totem pole, and T2 (UTC A-24)

- V2a on top, its cathode through R18 1k to node X, V2b below, driven from V2a's plate through C3.
  C5 10 uF into T2's 15k primary.
- T2: UTC catalogue: 15k split primary (no DC), 600-ohm secondary, +-2 dB 20 Hz-40 kHz, 1430 ohm
  primary, +15 dBm maximum. Teardown: 2 x 2900 turns primary (1468 ohm), about 1160 secondary (5:1);
  LCR 1560 H at 100 Hz, 608 H at 1 kHz; secondary 85 ohm. The manual's 150-ohm output impedance is
  the copper alone (1430/25 + 85 = 142 ohm).
- **Recommendation:** referred to its primary, the load times 25. A modern 10k load by default.
  The magnetising inductance is 97 H, what UTC's own curve implies (and Sowter quotes for its
  replacement), with a 200k core loss across it; the LCR meter's 1560 H made C5 and T2 ring at 1.3 Hz
  whenever the cell let go, a thump SignalTrain's unit doesn't make (improvements.md, round 1).

### Side chain: V3 (12AX7A, both halves), V4 (6AQ5A)

- R37 (rear, 0-1 MEG, C12 .001 uF across it) and R2 PEAK REDUCTION into V3; C9 to R3 STEREO ADJ. into
  V4's grid; C6/R30 from V3's output to ground; R31 1k with C8 .03 uF in V3's cathode. V4 drives the
  EL panels through C11 .01 uF from R34 22k.
- R37 "flat" is its lowest resistance (page 7: more resistance cuts the low frequencies to R2), the
  default here; R3 full on, as the manual's stereo set-up starts. The whole chain, input (a 600-ohm
  source, open circuit) to the EL panel at full PEAK REDUCTION with the cell dark: 59.7 dB at 1 kHz; the
  6AQ5A starts to clip at about 60 V rms on the panel (-20 dBu in) and gives about 90 V at most.

### Gain-reduction meter

- A second T4A cell in a bridge off a 65 V neon-regulated supply (R28 470k, NE-2), zeroed by R4
  (front, screwdriver), R25 selected per cell. The drawing as read joins the meter across nodes that
  leave the meter cell out (circuit.md): open question. Until it is settled, the meter reads the
  gain cell's reduction through the same bridge idea (core/unit.h, gainReductionDb).

### Power supply

- 500 V C.T. full wave, C7A 40 uF, R29 4.7k, C7B 40 uF: 275 V at rest per the drawing. In the model a
  raw supply (341 V) through R29 into C7B, so the B+ sags with the tubes' current as it does.
  The ripple into C7A: full wave at 120 Hz, I/(2 f C) = 2.9 V peak to peak at 14 mA, a fast charge
  at each peak; with the input's thermal noise and V1a's own, the hum and hiss (core/unit.cpp).
- **Warm-up.** At POWER on B+ comes up in a few mains cycles (a rectifier into C7A, about 20 ms), and
  the cathodes take seconds. Oxide cathodes work at about 1050 K with a work function of about 1 eV;
  emission goes as Richardson's T^2 exp(-W/kT), so it passes the few milliamps the tubes draw at
  about 750 K. The heaters (indirectly heated 12AX7A, 12BH7A, 6AQ5A) are taken as warming with a
  7 s time constant and cooling with 20 s, typical for small receiving tubes; each cathode's full
  emission as about 0.3 A/cm2 by its size (12AX7A 80 mA a section, 12BH7A 300 mA, 6AQ5A 600 mA). All
  estimates: no recording of a real unit's warm-up.

### Panel

- 19 x 5.25 in, grey paint, the red TELETRONIX ENGINEERING CO. logo and red stripes; GAIN and PEAK
  REDUCTION on black skirted pointer knobs over 0-100 scales; the meter selector (GAIN REDUCTION,
  OUTPUT +10, OUTPUT +4); a POWER toggle; the zero-adjust screwdriver pot at the left; a cream VU
  meter. No pilot lamp on grey units. Rear: terminal strips, fuse, R3, the T4A can, the jumper plug.
- No free-licence straight-on photo of an original exists; dealer photos (private reference, all
  rights reserved) of grey units #252, #286, #425; the best straight front is #286's
  (`photos/reverb-99255188-sn286-grayface-front-2.jpg`, about 1450 px across the panel). Measure from
  it with a stated scale (19 in across the ears).

## Tubes: our fits (tools/models/fit_tubes.py)

Published models (Koren, Piazza, Munro, Ayumi) are under no open licence, so we fitted Koren's
equations to the data sheets ourselves:

| Tube | Points | mu | ex | kg1 | kg2 | kp | kvb | rms error |
|---|---|---|---|---|---|---|---|---|
| 12AX7A | RCA/GE table (Ip, gm, rp at 100 V/-1 V, 250 V/-2 V); one real tube (Mitchell, 6 points) | 110.7 | 1.175 | 861.8 | | 744.8 | 12830 | 9 % |
| 12BH7A | GE table (3 Ip, gm, rp); GE plate curves around 100-230 V (9 points) | 20.0 | 1.041 | 471 | | 119.1 | 300 (floor) | 7 % |
| 6AQ5A | GE pentode table (2 points: Ip, Ic2, gm, rp); triode connection (2 points) | 9.245 | 1.467 | 3326 | 11230 | 48.74 | 32.96 | 4 % |

- The 12AX7A's curves and its table disagree by about 0.5 V of bias; the table won (real tubes
  measured by Cohen and Helie, AES 129, lie near it). The 12BH7A's kvb has a floor of 300: without
  one the fit sets it to zero, which makes the plate current singular as the plate falls to the
  cathode, and a hard overload of the output stage then failed every sample.
- Grid current: a diode (IS 10 nA, N 1.5) and a resistor per grid, 1.3k for the 12AX7A (Cohen and
  Helie measured onset 0.18-0.35 V, about 1.3k), 500 and 300 ohm for the 12BH7A and 6AQ5A
  (provisional; the GE sheets' grid-current curves are the accuracy item).
- Capacitances from the sheets (12AX7A 1.7/1.6/0.46 pF, 12BH7A 2.6/3.2/0.5 pF, 6AQ5A 0.4/8.0/8.5 pF).
- The DC point against the drawing's voltages, first run (B+ 275 V): V1a plate 105 V (115), cathode
  1.06 V (1.2); V1b plate 111 V (120), cathode 1.14 V (1.1); V2a plate 216 V (220); node X 98 V (100);
  V3 cathode 0.85 V (0.75). The drawing's three 12AX7A sections disagree with each other by more than
  the sheet's spread, so they are checks within a tolerance, not fit points.

## Levels

0 dBFS at the jacks = +18 dBu (EBU R68, as Moore's measurements), a sine's peak. The unit's nominal
+10 dBm out is then about -8 dBFS and its +16 dBm maximum input about -2 dBFS.

SignalTrain's own level isn't given. Fitted with the cell (accuracy rounds 5 and 6, improvements.md):
0 dBFS = +2.2 dBu (round 5: +0.8), taken as a 600-ohm source's open-circuit level (a low-impedance interface would be about
5 dB lower for the same voltage at the terminals). The real unit's reduction at PEAK REDUCTION 100
starts at about -44 dBFS and rises 0.72 dB a dB to 20 dB at -13 dBFS without flattening, and a hit
takes its gain down 10 dB within 10-15 ms: the side chain has headroom throughout. At +18 dBu the
drawing's side chain would have the panel at 36 V rms at that threshold and the 6AQ5A clipping from
-23 dBFS; at +2.2 dBu a 1 kHz tone puts 6 V rms on the panel at the threshold and 40 V at 19 dB of
reduction (-13 dBFS). That is low for a panel made for 120 V, so the real chain may instead be less sensitive than the drawing's
by some of those 17 dB (R3, the tubes); the recordings can't tell the two apart.

## Constants

| Constant | Value | Source |
|---|---|---|
| T1 turns | 1:10 | GroupDIY HA-100X teardown |
| T1 primary, secondary DCR | 64.7 ohm, 3.04k | GroupDIY 2017 |
| T1 magnetising inductance | 330 H (secondary) | fitted to UTC's curve; to fit to SignalTrain |
| T2 turns | 5:1 | GroupDIY A-24 dissection |
| T2 primary, secondary DCR | 1430 ohm, 85 ohm | UTC catalogue, GroupDIY |
| T2 magnetising inductance | 97 H, 200k core loss | UTC's curve (GroupDIY's 1560 H at 100 Hz rang with C5 at 1.3 Hz: improvements.md) |
| C4, the feedback trim | 203.4 pF | calibrated for 15 kHz level with 1 kHz (tools/service/calibrate.py) |
| EL panel capacitance | 2 nF | Stroe 2018 (1.6-2.3 nF) |
| The cell's non-ohmic term | 1 + 0.064 V^2 | fitted to Moore's unit 4 (tools/fit/moore_thd.py) |
| Raw B+ | 341 V, 2.9 V p-p ripple at 120 Hz | set for 275 V at C7B (the drawing); I/(2 f C7A) |
| Heaters | 7 s warming, 20 s cooling | estimates for small indirectly heated tubes |
| Cathodes' full emission | 12AX7A 80 mA, 12BH7A 300 mA, 6AQ5A 600 mA | about 0.3 A/cm2 by size; estimates |

## Open questions

1. The meter's connection in GAIN REDUCTION (circuit.md). Another copy of the drawing, or a UREI
   one, would settle it.
2. The T4A's photocell(s) and panel: no data sheet for the CL-505L, no published T4A resistances.
   SignalTrain's is UA's reissue cell; vintage-cell recordings would show how far a T4A differs.
3. T1's leakage and capacitance, and T2's: no published values; fitted to SignalTrain.
4. The gain pot's and PEAK REDUCTION pot's tapers (both 100k): not on the drawing or in the manual.
   PEAK REDUCTION's is measured from SignalTrain's recordings at its 21 Limit settings (accuracy round
   8, tools/fit/knob.py: the rotation at which the model matches each): a track of three films with
   a dead zone, nothing to 23 % of rotation, 0.111 of the track at 66 %, 0.277 at 80 %. GAIN's is a
   log law with 5.5 % at half rotation (an owner's report suggests 10 %, above). A photo of the parts
   or a measurement would settle GAIN's, and whether SignalTrain's settings were set by the scale.
5. R37's setting on SignalTrain's unit (assumed flat) and whether UA's reissue has it at all.
6. Whether to offer the later rear Compress/Limit switch (R7 shorted), which this drawing lacks.
