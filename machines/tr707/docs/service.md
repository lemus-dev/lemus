# TR-707 service checks and adjustments

These come from the service notes (private, `private/tr707/docs/service/`; "p7" is
`Roland_TR707_0007.png`), written as checks the emulator can run by itself. The unit has three
trims, all on the Voicing board, and a built-in test program. There is no audio-level or
waveform procedure in the notes.

| Trim | What | Range | Circuit |
|---|---|---|---|
| TM1 | tempo clock rate | 200K | control.md "Tempo clock" |
| TM2 | accent reading, low end (in series) | 50K | control.md "Accent ADC" |
| TM3 | accent reading, high end (across the slider) | 200K | control.md "Accent ADC" |

## Entering and leaving test mode (p7)

- Hold CLEAR and INSTRUMENT while switching on. In firmware.md these are PATTERN CLEAR and INST
  SELECT.
- The test program starts at TEST 1. ENTER moves to the next test.
- Only a power cycle leaves test mode.

Automation: boot with those two keys held in the key matrix. Check that the firmware takes the
test path. Also check that the same boot with a cartridge inserted jumps to the cartridge
(firmware.md).

## TEST 1: LEDs in sequence (p7)

- The LEDs light one after another and the sequence repeats:
  1. main keys 1-16
  2. the scale indicators
  3. the pattern-group LEDs
  4. the cartridge LED, red and green in turn
- Check: record the LED latch writes (4000h, and bits 10/11 of the 6000h trigger address). They
  must step through every LED in that order and repeat.

## TEST 2: all LEDs and all LCD dots (p7)

- Press ENTER. Every LED and every LCD segment/dot comes on.
- Check: all LED bits are on, and the HD61602 display RAM has every segment set.

## TEST 3: keys and the ACCENT reading (p7)

- Press ENTER. The LCD clears.
- Each of the 32 numbered buttons lights its own dot:
  - buttons 1-16: on the BD row (TR-727: Bongo)
  - buttons 17-32: on the SD row (TR-727: Hi Conga)
- Moving ACCENT shows its reading in the TEMPO/MEASURE window: 1 at one end of travel, 16 at the
  other.
- Checks:
  - (a) For each key in turn, press it in the matrix and check that exactly one new LCD dot is
    set, at the right row and column.
  - (b) Run the slider through its travel and check that the reading runs 1 to 16 without
    gaps, and is monotonic.

## Accent amount adjustment (p7-p8)

Done in test mode, after TEST 3.

1. ACCENT at MIN. Set TM2 to the point where the reading changes between 1 and 2.
2. ACCENT at MAX. Set TM3 to the point where the reading changes between 15 and 16.

Automation: this is a two-trim search on the ADC model (C15, R159, TM2, TM3 and VR201; MAME
`update_accent_adc`).

- Find TM2 so that slider = 0 % sits on the 1↔2 edge. Find TM3 so that slider = 100 % sits on the
  15↔16 edge. Iterate, because the two interact.
- Store the result as the plugin's default trims.
- Check: at those trims the end readings are 1 and 16, and the reading is monotonic.

## Tempo clock rate adjustment (p8)

Done in normal mode, not test mode.

- TEMPO fully FAST. Set TM1 so the TEMPO/MEASURE window reads 250.
- Automation:
  - Solve TM1 so that the firmware's displayed tempo at VR301 = minimum resistance is 250.
    Period model: C10 through R318 + TM1 + VR301 to the 4584 threshold, then ÷2, 24 per quarter
    note (control.md).
  - Store TM1 as the default.
  - Check: 250 is shown at FAST, the displayed tempo is monotonic over the knob, and the SLOW end
    lands within the spec range. The p0 spec gives the tempo range as 38 to 250 (the OCR reads
    "j - 38"); it was not re-read in the scan.

## Checks the notes imply (circuit facts, not printed procedures)

These are not service steps. They turn values these docs read off the schematic into regression
checks, so a model change that breaks one shows up.

| Check | Expected | Source |
|---|---|---|
| Gate-array clocks | A/B/C/D = 100/50/25/12.5 kHz from 1.6 MHz; 5 µs per slot, 40 µs per voice | p15, p6; dac.md §1 |
| Counter rates | BD, SD, RIM, HCP step on B; HH on C; LT, MT, HT on D; stop at 1FFFh | p13 I 19-21; dac.md §1 |
| Variation bits | IC32 bits 0/1/6/7 pick the odd or even ROM byte for BD/SD/RIM/HCP | p6 Table 1; dac.md §2 |
| One-slot lag | voice n converted in slot n+1, IC40/IC41 on CH(n+1) | p6; dac.md §4 |
| Cymbal length | 32768 samples at 25 kHz, then hold | dac.md / cymbals.md |
| EG decay τ | BD/LT/MT/HT/HCP 0.22 s, SD/RIM 0.10 s (R_dis × 0.047 µF) | eg.md §2 |
| Hat closed/open | closed decay ≈ 10 ms τ to ~0.7 V; open several hundred ms | hihat.md |
| Mono normalling | with nothing in L, R(MONO) = (L + R)/2 | mix.md §3 |
| Power-on mute | outputs shunted for ~1 s after power-on | mix.md §3 |
| Trigger out | +5 V, 20 ms pulse with every Rim Shot | p0 |

## Results (tools/service/check.py)

- TM-1 0.3375 of its travel (just past the 249/250 edge at 0.3359) gives 250 at FAST; the knob then reads 38 at SLOW, the spec's range.
  That needs IC3's (4584) lower threshold at 2.75 V, inside its data-sheet range; MAME's typical
  2.1 V gives 27 at SLOW.
- TM-2 0.6631 and TM-3 0.3486 put MIN and MAX on the 1/2 and 15/16 edges; the reading steps
  through every value from end to end.

## Open points

- **The 38-250 tempo range** was read from the OCR text only. Re-read p0 to confirm the low end.
- **The trim values** that the procedure gives depend on the threshold model (4584 negative-going
  threshold at 5 V) and on the pot tapers (control.md Flag 1). Until those are measured, the
  solved values are estimates.
