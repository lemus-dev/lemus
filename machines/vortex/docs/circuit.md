# The analog circuit

The Vortex's analog stages as the model has them: sheet 1 of the schematics (022-09904 Rev 0,
"INPUT/PRE-EMPHASIS", "OUTPUT/DE-EMPHASIS", the codec), the service manual's theory of operation
(4-1) and the data sheets in `private/vortex/docs/datasheets` (CS4216, TLC2272, MC34072). Designators
are the right channel's; the left's are alike (in parentheses where the manual gives them). Where the
code is: `core/analog.h` (each linear stage's transfer from its parts, and its discrete sections),
`core/unit.*` (the stages joined, the rates, the clipping, the noise), `core/resampler.h` (the
codec's filters and the host's rate).

## Rates and levels

The host's samples are volts at the jacks, 0 dBFS = +4 dBu (1.736 V, a sine's peak), both ways.
The analog stages run at 125 kHz, four times the codec's 31.25 kHz: host to 125 kHz by a
Kaiser-windowed sinc at the lower rate's Nyquist frequency (0.3 ms each side, 80 dB from 4.2 kHz
above it: flat to 17.9 kHz at 44.1 kHz, past the codec's band), the input stages, then the A/D's
decimation filter to 31.25 kHz; after the board, the D/A's interpolation filter to 125 kHz, the
output stages, and down to the host's rate as it came up.

At the host's rate a bilinear transform of the output network was 0.6 dB off at 3 kHz and 1.2 dB
at 14 kHz (U32's feedback pole sits at 28 kHz, R70/C50's at 81 kHz). At 125 kHz each stage is split
at its poles and zeros into sections of first or second order, each the better of a prewarped
bilinear transform and a matched z-transform over 20 Hz to 15 kHz (`analog::Cascade`): within 0.04
dB and 1.2 degrees of its own transfer to 14 kHz. The cost: 12 % more CPU than the stages at the
host's rate (shimmer, the busiest workload, 0.068 to 0.078 s a second of audio on an M5 Max), and
latency 115 samples at 48 kHz (84 before), which the host is told.

## The stages

| Block | Parts (sheet 1) | Model |
|---|---|---|
| Inputs | J11 (J10); "if only one plug is inserted, the signal will be routed to left and right" (4-1) | A mono input feeds both (the plugin's layouts) |
| RFI | C70 (C79) 150p to ground | Nothing against the host's zero ohms: left out |
| Coupling, INPUT | C74 (C80) 10u into R86, a 50K dual pot, its track to VREF_R; the wiper through R90 (R91) 470R to U34's + input | s C74 R86 / (1 + s C74 R86), 0.32 Hz; the wiper's share of the track (an audio taper, 10 % at mid: the drawing gives no taper) |
| Clamps | D16, D18 (D17, D19) 1N4148 to +5VA and ground | U34's + input held between -2.7 and +3.5 V about VREF (2.1 V) |
| Pre-emphasis | U34 (TLC2272, +5VA, rail to rail): R89 7.87K with C77 100p from the output to the - input, R84 392R with R83 174R + C71 0.1u from it to VREF_R | 1 + Zf / Zg with the op-amp's gain-bandwidth (2.18 MHz, typical at 5 V): 21.1 (26.5 dB) at DC, a zero at 2.91 kHz; the shelf's pole (9.15 kHz) and the loop's (about 33 kHz at a gain of 66) make a pair at 16.1 kHz, Q 0.50; 26.9 dB at 1 kHz, 35.4 dB at 14 kHz. Its output clipped at the rails, -2.05 and +2.85 V about VREF |
| Anti-alias | R88 (R93) 150R, C58 (C56) 0.01u to ground | 1 / (1 + s R88 C58), 106 kHz. The codec's input resistance (20K at least) would take 0.065 dB at most: left out |
| A/D | U30 CS4216, 2.8 V p-p full scale about REFBUF, the firmware's input gain 0 dB | 16 bits, clipped at full scale; its noise and filter below |
| D/A | U30, 2.8 V p-p full scale, the firmware's attenuation 0 dB | Its noise and filter below |
| De-emphasis, U32 | R70 820R into C50 0.01u and C49 0.047u + R66 316R to ground; C52 10u, R75 4.22K into U32 (MC34072, +8VA, inverting about 3.5 V); R79 10K with C60 560p its feedback | -Zf G_L / (1 + R70 (G_A + G_L)) (G_A the shunt's admittance, G_L C52 and R75's): 5.8 dB at 20 Hz, 5.5 dB at 1 kHz, -4.2 dB at 14 kHz; poles at 3.2 Hz, 3.06 kHz, 28.4 kHz and 81.2 kHz, a zero at 10.7 kHz. U32 ideal: 4.5 MHz at a noise gain of about 3. Clipped at -3.4 and +3.1 V about 3.5 V |
| Output | R78 510R, R69 110R, C48 10u to the jack; R64 47K and C46 150p to ground | s C48 R64 / (1 + s C48 (R64 + 620)): -0.11 dB, open (a high-impedance input). C46 (a pole at 1.7 MHz) left out; D14, D15 never conduct (U32 can't pass its rails) |

## Noise

- **A/D**: white at 31.25 kHz, its typical 85 dB instantaneous dynamic range (data sheet) against a
  full-scale sine.
- **D/A**: white at 31.25 kHz before its interpolation filter, its typical 83 dB.
- **U34's input**: the TLC2272's 9 nV/rtHz (1 kHz, typical) and the thermal noise of R90 and the
  pot's wiper (its two parts in parallel, at 25 C), white to 62.5 kHz at 125 kHz, through the
  pre-emphasis: more hiss as INPUT goes up, most at its middle. The TLC2272's 1/f noise (below 300
  Hz) is left out, and so is U32's 32 nV/rtHz (20 dB under the D/A's).

Idle at the default INPUT: -84.6 dBFS. Sleep fits the idle output's spectrum and runs it on.

## The codec's filters

The data sheet gives a mask, not a design: passband to 0.45 Fs (14.06 kHz), -0.5 to +0.2 dB, stop
band from 0.55 Fs, 80 dB (A/D) and 74 dB (D/A), linear phase. Both are a Kaiser-windowed sinc cut at
0.5 Fs (-6 dB at 15.6 kHz), 0.8 ms each side, 80 dB (`core/resampler.h`), between 125 kHz and
31.25 kHz. What gets through between 0.45 and 0.55 Fs follows that design, not the real chip's.

## Pedal

The pedal's wiper through R14 and R15 (4.7K each) with C9 to the TLC549 (U6); its track fed from
the A/D's 5 V through R17 150R, so the reading is ratiometric. The track is assumed 10K (the manual
names no pedal): heel down reads 0, toe down 252 (`Board::setPedal`).

## Checks

`tools/spice/ac.py`: each stage of the model (`vortexanalog`, from `core/analog.h` at 125 kHz) against
the same stage as an ngspice deck (U34 a single-pole op-amp at 2.18 MHz, U32 ideal), AC 20 Hz to 20
kHz. Worst to 14 kHz: 0.041 dB and 1.20 degrees (the pre-emphasis); to 18 kHz 0.141 dB (the output
network) and 2.80 degrees. All pass (2026-12-03).

`tools/service/check.py`: the diagnostics and the owner's manual's operation (`vortexfirmware`,
`docs/firmware.md`), and the audio performance tests, 3-14 to 3-15 (`vortexservice`, in the audio
test, test 5, with INPUT fully clockwise, at 96 kHz), both sides alike. All pass (2026-12-03):

| Test | Manual | Model |
|---|---|---|
| Gain, 1 kHz at -28 dBV into 600 ohms | ".5dBV +/- 1dBm" | +0.46 dBm (-1.76 dBV; +4.35 dBV open) |
| Signal to noise, no signal, 22 Hz to 22 kHz | under -76, over -100 dBV | -79.3 dBV |
| THD+N, 1 kHz at -30 dBV | under 0.03 %, over 0.001 % | 0.0083 % |
| THD+N, 10 kHz at -42 dBV | under 0.1 %, over 0.005 % | 0.034 % |
| Response re 1 kHz, -42 dBV | 20 Hz +1/-3, 100 Hz to 11 kHz +-1, 14 kHz +1/-3 | 20 Hz -0.14, 100 Hz -0.04, 3 kHz +0.13, 8 kHz -0.00, 11 kHz -0.50, 14 kHz -1.31 |

The gain line's level reads in dBm (0.775 V into 600 ohms), as its tolerance does: in dBV the
window would sit 2.2 dB above the circuit's own gain (32.4 dB open, 6.2 dB lost into 600 ohms
through R78 and R69). The audio test passes the A/D's words to the D/A unchanged.

The response past the manual's points: 15 kHz -4.0 dB, 16 kHz -15.8 dB, 18 kHz -69 dB (the codec's
filters).

## Open

1. The codec's filter shapes between 0.45 and 0.55 Fs (above).
2. INPUT's taper: an audio taper is assumed; the drawing and the parts list give only 50K.
3. The TLC2272's gain-bandwidth is a typical figure; a unit's own sets the top octave's last few
   tenths of a dB.
