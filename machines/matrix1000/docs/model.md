# Matrix-1000: model

`core/` (no JUCE): `board` (the 68B09 and its I/O), `machine` (timers, DAC, S&H, latches, voices,
noise, output), `cem3396` (the chip), `warm` (a new unit's calibration, the boot). Rates: the CPU at
E (2 MHz), interleaved with the analog side at 2x the host rate (4x up to 0.1.0) one sample at a time; the DCO timers
clocked at their own E cycles; decimated by two half-band stages.

## Values and their sources

| Value | Model | Source |
|---|---|---|
| Ramp | Vwf / (Rt Ct) V/s into 3.3 nF, reset at each CLK's rising edge | DS p. 6; C105, R105/R106 |
| Discharge hold | A 1.3 us, B 7.5 us | the differentiators (circuit.md) plus storage time [C] |
| Shaper | 0-2.5 V up, 2.5-5 V down, above 5 V zero, corners band-limited | DS p. 6 (5/24, 5/12 Vcc) |
| Pulse | high while the ramp is under Vpw; at GAIN SET 2.6 V while low | DS p. 8, p. 10 |
| Wave select | thresholds -0.30, +1.3, +2.6 V | DS p. 3 table |
| Balance | tanh pair, 0.217 V scale (80 dB at +-2 V), centred at 0 (typical) | DS p. 4 |
| Filter | 4 tanh cells, -0.50 V/oct, 700 Hz at 0 V (33 nF); fourth cell 470 pF at 70x | DS pp. 2, 4 |
| Cells' scale | a unit wave (2.6 V p-p at GAIN SET) is 2 V_T p-p at the cells [C] | to fit |
| Resonance | k = 4 (Vres - 0.15) / 3.85; loop through a 2 V_T pair; input raised (1 + k) | DS p. 4: 0-0.3 V none, 4.0 V oscillation, level constant |
| Control feedthrough | 0.0316 x 2.6 V over 5 V (freq) and 4.5 V (res), at the filter's input | DS p. 4 notes 5, 7, 8 |
| Filter FM | converter A's sloped wave, +-1 octave at 4.5 V, 1 % at 0 V | DS p. 3 |
| VCAs | linear 0.075-4.5 V; audio taper 22 dB/V to 3.3 V (-15 dB), then linear to 4.5 V | DS p. 4, p. 11 |
| Output | -current (sinks while GAIN SET is high), +-500 uA soft limit | the firmware's calibration [F]; DS |
| GAIN SET | through C109 4.7 uF / R123 10k | DS p. 10 |
| Filter noise | 2 uV rms (20 kHz) at the cells | DS p. 4 S/N [C] |
| S&H | R_on 250, 33 nF, 1M, 6.8 nF; FAST to the smoothed node; bias -0.5 nA | circuit.md; CD4051 [C]; DS |
| DAC | I_FS = 4 I_REF = 2 mA; the ranges' resistors; offset trimmed | circuit.md |
| LM311 | 2 mV offset | data sheet typ; the resonance tune needs it [F] |
| Noise | random telegraph, 6 kHz corner, 8 kHz low-pass, 70 Hz high-pass, 1.25 +- 1 V | DS p. 11 range [C: shape as machines/xpander's, to fit] |

[C]: a choice where the documents give a range or nothing; [F]: taken from the firmware's behaviour.

## Sleep

A voice whose VCAs are shut (gain under -120 dB) and whose output has stayed under -120 dB for
100 ms isn't computed but for its converters and C109: C109 follows the DC their mix puts at GAIN SET
(the filter's loop passes DC at unity), and the filter wakes at that DC, so the opening VCAs see no step
(a stale C109 put a thump on every waking voice until 2026-12-12). It wakes when its VCA CVs open it.
Against a build that never sleeps, the waking note differs only in its first half cycle (the filter
filling from DC). With every voice asleep and the output stage settled, the output is exact zeros.

## Not modelled

The power supply and its ripple; the 4051s' charge injection; the CEM3396's offsets and spread
(typical values throughout); the comparator's hysteresis; the rear panel.
