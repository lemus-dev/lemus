# The service manual's adjustments and specifications

What the Minimoog service manual (Moog/Norlin, the 82-page edition with Section 9's schematics;
`private/docs/service/minimoog-204d-service-manual-norlin-ocr.txt`, paragraphs 5.6-5.38 and the
Specifications page) sets each unit to, or says a working unit does. These are the checks the model
must pass (a tools/service checker, as the SH-101's), and the trims they fix are the netlists'
trimmers. Levels in dB are the manual's AC-voltmeter readings: dB re 0.775 V (0 dBm across 600 Ohm)
unless a check says otherwise.

| Para. | Setting | Target | Fixes |
|---|---|---|---|
| 5.6 | Power supply trims | +10.000 V and -10.000 V on the oscillator board (sense lines) | the rails |
| 5.7 | A-440 on, HIGH MAIN OUTPUT | 440 +- 1 Hz; level -8 +- 2 dB | R68 A-440 ADJ (pitch: C13; level: a resistor across R47) |
| 5.8 | S-trigger plugged (gate on), each oscillator in turn, triangle | 1 +- 3 dB at the output | |
| 5.10 | PHONES (the monitor plug half in: one side, unloaded), VOLUME full | -1 +- 3 dB | |
| 5.11 | LOW MAIN OUTPUT | -30 +- 3 dB | |
| 5.12 | CUTOFF -1.1, EMPHASIS rising | regeneration (self-oscillation) starts between 7.5 and 8.0 on the dial | R73 REGEN CAL |
| 5.13 | CUTOFF -1.1, EMPHASIS 10 | self-oscillation zero-beats the A-440: 440 Hz | R39 RANGE |
| 5.13 | CUTOFF full clockwise, EMPHASIS 10 | amplitude within 2 dB of the 440 Hz one, frequency at least 16 kHz | |
| 5.13 | CUTOFF counter-clockwise, EMPHASIS 10 | the lowest self-oscillation before it dies is below 300 Hz | |
| 5.14 | KEYBOARD CONTROL 1 and 2 on, third A from the bottom at 1760 Hz | each A zero-beats an octave apart, over three octaves | R49 SCALE |
| 5.15 | KEYBOARD CONTROL 2 off (1 only), low A tuned to 440 | high A gives 880 +- 50 Hz (a third of the keyboard's scale) | |
| 5.16 | KEYBOARD CONTROL off, filter at 440, +2.00 V into FILTER CONTROL | 1760 +- 100 Hz (1 V/octave) | |
| 5.17 | AMOUNT OF CONTOUR fully clockwise | 440 Hz rises to 35 +- 10 kHz | |
| 5.18 | CUTOFF FREQUENCY knob | 440 to 1760 Hz in about 2 divisions (an octave a division) | |
| 5.19 | FILTER MODULATION on, MOD wheel up, osc 3 the lowest square; CUTOFF for 440 Hz on the low half | at least 2.4 kHz on the high half | |
| 5.20 | Filter contour: S-trigger out, CUTOFF -2, AMOUNT 3, SUSTAIN 0 | ATTACK: longer attacks with a sudden fall; DECAY: a sudden attack, slow decay; SUSTAIN 10: rises and holds, falls instantly on release | |
| 5.22 | Loudness contour: CUTOFF full, EMPHASIS and AMOUNT 0, osc 1 on | as 5.20; then DECAY at 1 s with the DECAY switch on: a gradual release | |
| 5.23 | LOUDNESS ATTACK, DECAY 0, SUSTAIN 10, S-trigger in; +2.00 V into LOUDNESS EXT | output falls 10 +- 3 dB | the jack's normalling bias |
| 5.24 | osc 1 off, VOLUME full, S-trigger in | noise at HIGH OUTPUT -65 dB at most | |
| 5.24.1 (2nd VCA) | 0 dB 1 kHz square into LOUDNESS EXT, no trigger | -60 dB at the filter board | R12 2ND VCA BAL |
| 5.25 (1st VCA) | S-trigger in, LOUDNESS SUSTAIN 10 | minimum output, -55 dB at most | R14 1ST VCA BAL |
| 5.26 | -30 dB 1 kHz into EXT. SIGNAL INPUT | OVERLOAD lamp lights before visible distortion; mixer noise below -45 dB | |
| 5.27 | NOISE on (white, pink) | -5 +- 3 dB | the noise level trim (power supply board) |
| 5.36 | OSC. 3 CONTROL off, sawtooth, RANGE LO, OSC 3 FREQUENCY fully counterclockwise | a click every 2-5 s; LO's top overlaps 32's bottom | none (a check) |
| 5.37 | osc 1 at 2', triangle, OSCILLATOR MODULATION on, MOD wheel up, osc 3 the lowest square; then osc 2 | 13 to 23 semitones | |
| 5.38 | each oscillator tuned to 440 Hz, +2.00 V into OSCILLATOR (the rear's control input) | 1760 +- 150 Hz | |

Specifications page: oscillators 0.1 Hz to 20 kHz in six overlapping ranges; filter cutoff "10 Hz"
(OCR damaged) to 20 kHz, 24 dB/octave; attack 10 ms to 10 s, decay 10 ms to 10 s, sustain 0-100 %;
glide 1 ms to 1 s per octave; HIGH LEVEL OUTPUT 0.5 V typical, 3k nominal output impedance; LOW
LEVEL OUTPUT 15 mV typical, 1k; HEADPHONE OUTPUT 0.3 V maximum into 8 Ohm; EXTERNAL PITCH CONTROL 1
V/octave +- 2 %; EXTERNAL FILTER CONTROL 1 V/octave +- 5 %; EXTERNAL AMPLIFIER CONTROL linear, gain
range spanned by 0-4 V; preamp input 10 mV minimum, 2 V maximum, 100k or more.

Circuit description (2.9): the EXTERNAL LOUDNESS jack J3 is a shorting jack that applies a positive
bias, keeping the second VCA stage on until a plug breaks it; the low-level output is the divider
R57/R58.

## How check.py reads them

Every row above but 5.6 is a case in `tools/service/check.py` (25 in all; `--list` names them). The panel
starts as the procedure before it leaves it: from 5.8 the filter open (CUTOFF +5), EMPHASIS and
AMOUNT 0, the loudness contour at its shortest with SUSTAIN 10, VOLUME full, the S-trigger plug in;
the filter checks (5.12-5.19) on its self-oscillation with the oscillators off. Where the manual
asks a technician to look or listen, the check measures what they would see, on the model's own
signals (`minimoogrender --probe`):

- **5.10, 5.11**: the PHONES jack's output (`--phones --probe phones`) and LOW OUTPUT's node
  (`--probe vca@low`), the meter unloaded.
- **5.19**: the self-oscillating filter's pitch in 50 ms windows over two of the square's halves
  (about 2 s each), CUTOFF set so the low half is 440 Hz.
- **5.20, 5.22**: the contour's own output (`fout`, `lout`) at the printed TIME scale's marks (10 ms,
  600 ms, 1 s, 10 s, full: `docs/model.md`, "Pots"). Longer attacks: the time from the key to the
  peak rises from mark to mark; a sudden fall: from the peak to a tenth in under a tenth of the 1 s
  mark's attack; a sudden attack: the peak within 20 ms; slower decays: the time from the peak to a
  half rises from mark to mark; holds: within 1 % over a second; falls instantly: to a tenth within
  20 ms of the release. 5.22's gradual release, DECAY at the 1 s mark with the switch on: at least
  half a second to a tenth, and within 10 % of the same DECAY's fall with the key held.
- **5.26**: the lamp lights when its volts pass 3 V (where the plugin draws it lit,
  `Board::overload` above 0.2). The distortion it warns of is the pre-amplifier's (the 1973 field service manual:
  the driver "turns the overload light on when external signal levels become excessive"): its
  output's THD where the lamp lights must be under 1 %. HIGH OUTPUT's THD there is printed too: the
  filter's own input is driven by then (5.1 %), and whether a real unit's
  output shows that on a scope is open (`docs/improvements.md`). The noise: EXTERNAL INPUT VOLUME
  from 1 to 10, the plug out, the largest.
- **5.37**: the pitch's 5th and 95th percentiles over two of the square's halves.

Not checks here: 5.6 (the rails are ideal sources, `docs/circuit/power.md` §7); 5.9 (a turn of the
MAIN OUTPUT switch and VOLUME, covered by 5.8); 5.21 and 5.29 (the key contacts' bounce and dirt:
the model's contacts are clean); 5.28 (GLIDE by ear: compared with real units instead,
`docs/circuit/keyboard.md` §7-8); 5.30-5.34 (the oscillators' tuning, which `calibrate.py --osc`
does by Table 5-3); 5.35 (the OCR lost the semitone figures: to be read off the page images).
