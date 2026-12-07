# Keyboard circuit, glide and the left-hand controller (keyboard.cir)

Board 2's circuit no. 1, the KEYBOARD CIRCUIT (the A row of board 2's edge connector: R.A. Moog dwg
1436 notes "all edge connections mate with CO2A"), the 44-note keyboard it feeds, the panel's GLIDE
pot, and the left-hand controller (LHC): its GLIDE and DECAY switches (the DECAY switch's circuit is
in [contour.md](contour.md)) and the PITCH and MOD wheels as they feed the boards (the MOD wheel's
netlist is `modmix.cir`'s). The contour
generators on the same board (circuit no. 8, the B row) are [contour.md](contour.md); panel wiring and
board pins are [wiring.md](wiring.md).

**Sources** (all under `private/docs/`, not in the repo):

| Key | What | Where |
|---|---|---|
| **SM** | Service manual (Norlin, model 204D) fig 9-7 "Contour generator and keyboard No. 2 schematic diagram", right half "Circuit No. 1 - Board No. 2 Keyboard circuit", with the "Reference only keyboard wiring diagram" | `schematic/sm-fig9-07-contour-keyboard-board2-schematic.png` (4572 x 3084) |
| **RA** | R.A. Moog dwg 1436 "Keyboard circuit", circuit 1, board 2 (undated, no revisions; designators R101-R117, Q101-Q107) | `schematic/ram-11-board2-keyboard-circuit-circuit1-dwg1436.png` |
| **LHC** | SM fig 9-12 "Left hand controller schematic diagram"; R.A. Moog dwg 1449 (Rev A Jan 28 '71, ECN 0044 7/9/71) | `schematic/sm-fig9-12-left-hand-controller-schematic.png`, `schematic/ram-08-left-hand-controller-circuit14-dwg1449.png` |
| **PL** | Parts lists table 7-3 (front panel and LHC) and 7-6 (board 2) | `service/fjp-parts-lists-150dpi/replacement-parts-701.gif`, `-706.gif` (bottom), `-707.gif` |
| **TXT** | SM text: 2.2.6, 2.19 "Keyboard circuit"; 5.28 glide, 5.29 keyboard pitch contacts, table 5-4 (PITCH and MOD wheels); 8.6 (board 2 leakage modification), fig 8-1 | `service/minimoog-204d-service-manual-norlin-ocr.pdf` (text extracted with `pdftotext -layout`), `schematic/sm82-p54-fig8-1-board2-modification.png` |
| **ERR** | Kevin Lightner's errata to the SM | `papers/general/lightner_minimoog_service_manual_errata.txt` |
| **FORUM** | Owners' measurements: glide 2.6 s up, 4.2 s down lowest-to-highest key at full GLIDE; pitch bend about +8/-7 semitones; GLIDE pot 5 Mohm audio | `papers/keyboard-glide/moogforum_glide_up_down_times_measured.txt`, `moogforum_pitch_wheel_range.txt`, `moogforum_glide_pot_5M_audio_taper.txt` |

Crop boxes are fractions of the image (x0 y0 x1 y1). On SM fig 9-7: the keyboard wiring diagram
0.58 0 1 0.30; the circuit 0.58 0.27 0.80 0.75 and 0.75 0.27 1 0.75; the differential amplifier and
Q24 0.66 0.40 0.82 0.62; Q13, Q10 and the current source 0.80 0.40 0.94 0.66; CR5 0.70 0.55 0.88
0.66. On RA: 0.15 0.35 0.65 0.95 and 0.48 0.35 1 0.85. Every value on SM is legible at those scales;
RA is a photocopy, legible at 1500 px for a half sheet.

## 1. How it works, as drawn

**Current source.** R20 1k and R22 1k (both 1 %) put +5 V on Q11's base. Q11 (TIS92, NPN, collector
on +10 V) and Q9 (TIS93, PNP) are a matched complementary pair (SM note 4: "Q9 and Q11 matched pair.
PNP 10 mV to 20 mV lower than NPN at 200 mA"): Q11's emitter, on R25 1k and C3 0.1 uF to ground,
drives Q9's base, so Q9's emitter sits at Q11's base voltage, +5 V, and its V_BE drifts with Q11's.
R1 590 1% from +10 V then sets 5 V / 590 = 8.47 mA, which Q9's collector delivers to the top of the
keyboard's string (SM draws "8.33 mA", the 1 V/octave figure; RA "8.48 mA source"; TXT "8.5
milliamperes"). C3 "stops parasitic oscillations" (TXT).

**Keyboard.** 43 resistors of 10 ohm 1 % in series ("43 resistor string, all resistors 10 ohm
1%"), the CURRENT IN end at the top key (SO-4 pin 1, which fig 9-7 numbers "9": ERR; board pin
10A), the GROUND end at the bottom key (SO-4 pin 3). Each key has a wire from its tap that a pressed
key puts on the N.O. pitch bar (SO-4 pin 2, board pin 9A "keyboard pitch buss input"), and a
trigger wire that puts the +10 V bar (SO-4 pin 4) onto the trigger bus (SO-4 pin 6, board pin 6A
"trigger"). 8.47 mA less Q9's base current is 8.42 mA in the model: 84.2 mV a key, 1.010 V an
octave, the top C (43 keys up) at 3.62 V. The bottom key's tap is the grounded end: its pitch is
0 V. With several keys down the bar shorts the string between their taps; the
current from the top still runs through every resistor below the lowest pressed tap, so the bar
sits at the lowest key's voltage: low-note priority, exact (the current source doesn't care that
part of its load is shorted). "The keyboard is mechanically set up so that the pitch voltage always
occurs before the trigger and that the trigger goes off before the pitch voltage is released" (TXT
2.19). The keyboard drawing's fifth bar, "N.C. bar, not used" (SO-4 pin 5), is tied to pin 6 in
early units (ERR).

**Track and hold.** The pitch bar goes to Q23's base with C9 0.33 uF to ground ("slows down the
voltage on the input of Q23 to minimize switch bounce noise", TXT) and R53 4.7M from +10 V. Q23 and
Q14 (2N3392, a matched pair, SM note 5) share R52 43k to -10 V; Q23's collector load R58 6.2k drives
the base of Q24 (2N4058, PNP, emitter on +10 V); Q14's collector has R51 560 to +10 V. Q24's
collector, node `kq`, sits on R59 3.9k to +10 V and R54 1.5k to -10 V (with Q24 off: -4.44 V behind
1.08 kohm). From `kq`, R61 330 goes out on pin 8A "output to glide control and switch", through the
panel's GLIDE pot (or the LHC's GLIDE switch, which shorts it) and back on pin 7A "input from glide
control and switch" to the source of Q13 (2N4303, the sampling switch), whose drain holds C6 1 uF
(polyester, 63 V). C6 drives Q10 (2N4303, a source follower; R21 10k in its gate, R2 330 from +10 V
in its drain, R18 3.9k from its source to -10 V); Q10's source is the output, pins 4A and 5A
("output to osc and filter"), and goes back through R30 10k to Q14's base. The loop is negative
feedback (a rise on Q23's base raises `kq`, a rise on Q14's lowers it): the output follows the
pitch bar while Q13 conducts.

**Sampling switch.** The trigger bus (pin 6A) feeds R65 5.1k into node `kn`, which R34 100k and C13
0.01 uF hold to -10 V; CR5 (1N4004) has its cathode on `kn`, its anode on node `m5`, which R64 100k
joins to Q13's gate and R31 22M to Q13's source. With no key down the bus is pulled to -10 V through
R65 + R34, CR5 conducts and pulls Q13's gate toward -10 V: Q13 is off (V_GS about -10 V against a
pinch-off of 2-6 V) and C6 holds. With a key down the bus is at +10 V, `kn` at 9.0 V (R65/R34), CR5
is reversed and R64 + R31 (22.1 M) tie Q13's gate to its source: V_GS = 0, Q13 on, and "Q24 then
charges or discharges C6 until the voltage on the source of Q10 equals the input pitch voltage"
(TXT). With no key down R53 pulls Q23's base up until its base current balances (about +3.5 V in the
model, 4.7M against 1.4 uA): "R53 saturates the input of the differential amplifier", so Q24 is on
and `kq` sits at +9.9 V; Q13 is off, so nothing reaches C6.

**Glide.** The loop's gain is large, so while the output is more than a few millivolts from the
pitch Q24 is either saturated (`kq` = +9.83 V) or off (`kq` = -4.44 V): C6 charges exponentially
toward one of those two rails through R61 + GLIDE + Q13's channel, with tau = (R61 + R_GLIDE) C6,
until the output arrives. The rails are not symmetric about the keyboard's range (C6 runs 1.1-1.4 V
below the output: Q10's V_GS), so a glide down is slower than the same glide up. With the GLIDE pot
at its maximum, 5 Mohm, tau = 5.0 s: low A to high A (3 octaves) takes 1.83 s up and 3.49 s down to
within a cent (§7). Owners report exactly this asymmetry (FORUM: "the down glide about twice as long
as the up glide", 2.6 s up and 4.2 s down lowest to highest key; "yes that's normal and is one of the
'charms' of the minimoog"). The spec's "1 millisecond to 1 second per octave" is the glide's rate:
with the switch off (pot shorted) the follow is about 1 ms (R61 330 + Q24's 1.08 kohm on 1 uF).

**Hold.** On release the trigger contact opens first: the bus falls to -10 V through R65 + R34 (C13:
tau 1 ms), CR5 conducts and Q13 is off within about 1 ms, while the pitch contact is still made;
then the pitch contact opens and the bar drifts up through R53 (C9: tau 1.55 s), which no longer
matters. The held voltage moves only by leakage. Section 8.6 of the SM ("pitch drift when key is
released (DECAY switch on)") lifts the gate of Q10, the drain of Q13, R21 and C6 off the board and
re-routes the -10 V trace that feeds R18, R34, R52 and R54 away from Q13's gate: "Excessive printed
circuit board leakage ... the keyboard sample and hold circuit is high impedance and is affected by
this." The model has no board leakage (§6).

**Pitch wheel.** R1403, 25k linear (PL: "rotary pot, linear, 25K"; LHC: "25K LIN"), CW end (3) on
+10 V (LHC pin 4), CCW end (1) on ground (pin 5), wiper (2) to LHC pin 3 "pitch bend out": "15K to
ground at detent", "90 degrees rotation used". Table 5-4 sets the detent at 15.3k (15-15.6k) from the
wiper to ground (the orange and green wires): 6.12 V unloaded. Where it goes and its gain (the
oscillator board's summer) is the oscillator transcription's; the forum's "+8 to -7 semitones" is
the whole chain.

**Mod wheel.** R1402, 50k audio (PL: "rotary pot, audio, 50K"), a rheostat: wiper (2) on the
modulation line, CCW end (1) on ground, CW end (3) unconnected; "90 degrees rotation used from
counterclockwise stop to center", "1.2K when fully forward". The line is LHC pin 2 ("modulation mix
in from card no. 3": the modulation mix amplifier's output through board 3's R57, TXT 2.4) joined to
LHC pin 1 ("modulator mix out to oscillator & filter": the OSCILLATOR MODULATION and FILTER
MODULATION switches). So the wheel shunts the line to ground: 0 ohm (no modulation) with the wheel
down (table 5-4: "rotate the modulation potentiometer fully counterclockwise; turn MOD wheel down to
its physical limit; retighten"), 1.2 kohm fully up. How much reaches the boards is then board 3's
R57 1k against 1.2 kohm and the modulation inputs' resistors: the wheel is in `modmix.cir`, with
the amplifier and R57 it works against ([modmix.md](modmix.md); control `modwheel`), not in
`keyboard.cir`.

**GLIDE switch and jack.** SW1402 (LHC; the PL's figure 7-1 labels the GLIDE switch S1401 and its
jack J1401, swapped against fig 9-12's numbering, which is used here): pole (2) on LHC pin 6 "glide
out" (board pin 7A and the GLIDE pot's lug 1: wiring.md §6); in its OFF position (1) it goes to
J1402's normally closed contacts 2/4, whose contact 3 is LHC pin 7 "glide return" (pin 8A and the
pot's wiper): pins 7A and 8A are shorted and GLIDE does nothing. ON (3) is unconnected: the pot is
in circuit. A plug in J1402 opens its closed contact (the same as
ON: TXT 5.28 "test the GLIDE jack to ensure it turns GLIDE on by inserting a plug"); an external
switch from tip to ring restores the short.

**Octave buffer.** Board 6 (fig 9-14) is three 741 followers buffering the oscillators' RANGE switch
wipers onto board 1 (pins 14A etc.): the oscillator transcription's, nothing of the keyboard's.

## 2. Parts

Board 2 (A row). Nets as `keyboard.cir` names them.

| Part | Value / type | Nets | Notes |
|---|---|---|---|
| R20 | 1k 1% | p10 - q11b | PL 853-421001 |
| R22 | 1k 1% | q11b - 0 | |
| Q11 | TIS92 | C p10, B q11b, E q9b | matched with Q9 (PL: one set) |
| R25 | 1k | q9b - 0 | PL lists 852-512162 ("1.6k" by its code) described "1K Ohm"; SM, RA (R103) 1k |
| C3 | 0.1 uF polyester | q9b - 0 | |
| R1 | 590 1% | p10 - q9e | PL 853-425900 "590 Ohm 1%"; drawn "R1 590 1%" |
| Q9 | TIS93 | C s43 (pin 10A, string top), B q9b, E q9e | |
| string | 43 x 10 ohm 1% | s43 ... s1, 0 | on the keyboard (SO-4 pins 1 and 3) |
| C9 | 0.33 uF polyester | pbus - 0 | |
| R53 | 4.7M 10% | p10 - pbus | |
| Q23, Q14 | 2N3392, matched | Q23: C q23c, B pbus, E kem; Q14: C q14c, B q14b, E kem | |
| R52 | 43k | kem - n10 | |
| R58 | 6.2k | p10 - q23c | |
| R51 | 560 | p10 - q14c | |
| Q24 | 2N4058 (PNP) | C kq, B q23c, E p10 | |
| R59 | 3.9k | p10 - kq | RA R117 3.9k |
| R54 | 1.5k | kq - n10 | **RA R109 1k**; PL 852-512152 (1.5k by the code) described "15K"; SM 8.6 text names it "R54 (1.5K)" |
| R61 | 330 | kq - a8 (pin 8A) | RA R110 |
| R2 (panel) | 5M "No. 1 taper" (PL), "5M audio" (fig 9-17), "5MEG AUD" (RA R002) | a8 - a7, rheostat | `P2 a8 a8 a7 5meg glide a0.15` (§5) |
| SW1402 | LHC GLIDE, DPDT rocker (PL S1401/S1402 "rocker, white") | a8 - a7 closed while OFF | `S1402 a8 a7 !glidesw` |
| Q13 | 2N4303 | D c6, G q13g, S a7 | |
| R31 | 22M 10% | a7 - m5 | |
| R64 | 100k | q13g - m5 | not on RA |
| CR5 | 1N4004 | anode m5, cathode kn | RA D101 "SG3246" |
| R34 | 100k | kn - n10 | not on RA |
| C13 | 0.01 uF polyester | kn - n10 | not on RA |
| R65 | 5.1k | tbus (pin 6A) - kn | PL 852-512152 (1.5k by the code) described "5.1K"; SM 5.1K; RA R112 5.1k (from D101's cathode to -10 V, see §4) |
| C6 | 1 uF polyester 63 V | c6 - 0 | |
| R21 | 10k | c6 - q10g | |
| R2 | 330 | p10 - q10d | (board 2's R2, not the panel's GLIDE R2) |
| Q10 | 2N4303 | D q10d, G q10g, S kbd | |
| R18 | 3.9k | kbd - n10 | |
| R30 | 10k | kbd - q14b | RA R116 |

The LHC's PITCH and MOD wheels:

| Part | Value | Nets | Notes |
|---|---|---|---|
| R1403 | 25k linear | CW p10 (LHC 4), wiper pbend (LHC 3), CCW 0 (LHC 5) | the netlist: R1403A 5.95k + P1403 7.5k (the wheel's travel) + R1403B 11.55k |
| R1402 | 50k audio | wiper on the modulation line (LHC 1/2), CCW 0, CW open | in `modmix.cir`: P1402 1.2k over the wheel's travel |

## 3. Hard to read, and how it was settled

- Nothing on SM fig 9-7's right half is illegible. Two parts list descriptions disagree with their
  own part numbers: R54 "15K" with 852-512152 (EIA "152" = 1.5k) and R65 "5.1K" with the same
  852-512152. The drawing (R54 1.5K, R65 5.1K) and the SM's own section 8.6 ("R54 (1.5K)") agree with
  1.5k for R54; RA's R112 is 5.1k: R65 = 5.1k, the shared part number a slip. R25's part number
  852-512162 would be 1.6k; drawn 1K, RA 1k, described "1K": 1k.
- The pitch bar's crossing of the +10 V line at R61's top (crop 0.66 0.40 0.82 0.62): R61's upper
  lead crosses +10 V without a dot and goes on to pin 8A: R61 is kq - pin 8A, not a pull-up.
- R31 and R64: both drawn from the Q13 gate/source down to one line that ends on CR5's anode (crop
  0.80 0.40 0.94 0.66): R31 from the source, R64 from the gate.
- CR5's bar is on its left (`kn` side): the cathode on `kn`, which is the only orientation that lets
  -10 V on the bus turn Q13 off.

## 4. SM against RA (dwg 1436)

| | SM fig 9-7 | RA dwg 1436 |
|---|---|---|
| Q24 collector to -10 V | R54 1.5k | R109 1k |
| Q13's gate | R64 100k from the gate to the R31/CR5 node | the gate straight on that node |
| CR5 | 1N4004, cathode on R65/R34/C13 | D101 SG3246, cathode straight on the trigger bus |
| trigger bus pull-down | R65 5.1k into R34 100k + C13 0.01 uF to -10 V (105 kohm to -10 V) | R112 5.1k from the bus to -10 V |
| edge pins | as listed | the same: 10A current, 6A trigger ("trigger to env. gen CO2B/20"), 4A/5A outputs ("to osc", "to filter") |

With R109 1k Q24's lower rail is -5.92 V instead of -4.44 V, which makes the downward glide faster:
at full GLIDE high A to low A 2.64 s instead of 3.48 s (computed with §7's tau and C6 levels), up
unchanged; the down/up ratio 1.4 instead of 1.9 (FORUM's unit: 1.6). The RA trigger bus draws 3.9 mA
from the +10 V bar through R112 while a key is down; the SM's draws 0.19 mA (R65 + R34).

## 5. Trimmers and calibration

Board 2 has no trimmers. The keyboard's scale (1.016 V/octave at the bar as drawn, §7) is matched by
the oscillators' scale trimmers ("final adjustments of these scale potentiometers must be made for an
assembled unit, since the keyboard scale factor for different frames will vary slightly", TXT 2.3)
and the filter's (Filter Scale trimmer, KEYBOARD CONTROL; see filter.md). The adjustments that
touch this circuit:

| Item | Procedure | In the netlist |
|---|---|---|
| PITCH wheel | table 5-4: detent at 15.3k (15-15.6k) wiper to ground | R1403B + half of P1403 = 15.3k at `pitch` 0.5 |
| MOD wheel | table 5-4: pot fully CCW with the wheel down | 0 ohm at `modwheel` 0 |
| GLIDE | 5.28: off = instant, on = slow both ways, the jack turns it on | `glide`, `glidesw` |
| keyboard contacts | 5.29: with the top key held, each other key gives a clean low note; no glide when glide is off | the contact stand-ins |

The pots' tapers are not in any source: GLIDE is "No. 1 taper" (PL) or "audio" (fig 9-17, RA),
modelled as the solver's two-segment A taper with 15 % at mid rotation, the same as the contour pots;
the PITCH wheel's 90 degrees are taken as 30 % of the track (a 300-degree pot); the MOD wheel's law
is modmix.md's. These are assumptions, flagged in the netlists.

## 6. The netlist

**Interface.** Inputs: `key0`, `key4`, `key16`, `key28`, `key40`, `key43` (the bottom F, the A's,
the top C), each 0/1 = that key's pitch contact open/closed; `trig` 0/1 = the trigger contact
(whichever key is down). A key
press is: pitch contact, then about 2 ms later the trigger contact; release in the reverse order.
More keys are a line each (`EK<n>`, `MK<n>`). Outputs `kbd` (pins 4A/5A), `pbus`, `tbus`, `c6`,
`kq`, `pbend`. Controls `glide`, `glidesw`, `pitch`. Param `rbend` (the oscillator board's load on
PITCH BEND OUT, 1e12: unloaded).

**Stand-ins.** The key contacts are MOSFETs (`KEYSW`, VTO 1 V, 0.07 ohm on) whose gates E elements
drive to -20 V (open) or +20 V (closed) from the 0/1 inputs: a near-ideal switch the solver can open
and close inside a run. Nothing else is added: the string, the source and the T&H are as drawn. No
board leakage (SM 8.6), no JFET gate capacitance (the solver has no charge storage), so C6 holds
perfectly in the model.

**Semiconductors** (PROVISIONAL, at the top of the netlist): 1N4004 (IS 2.5 nA, N 1.8: 0.6 V at
1 mA); 2N4303 (VTO -3.5 V, BETA 0.57 mA/V^2: I_DSS 7 mA, the middle of the data sheet's 4-10 mA and
-2 to -6 V). Q10's V_GS sets how far C6 sits below the output (1.1-1.4 V here), which sets the glide's
up/down asymmetry (§7); a real 2N4303 anywhere in its range moves it. TIS92, TIS93, 2N3392, 2N4058
from `models.cir`.

## 7. Measurements (96 kHz, the solver against ngspice on the same deck)

Cases in `$SCRATCH/ctl/measure_keyboard.py` (scratch, not in the repo): each key held 100 ms,
read 90 ms in; the hold 45 ms after release.

**Scale.** The string carries 8.418 mA (ngspice 8.418): 84.18 mV a key.

| Key | pitch bar V | output `kbd` V | held after release |
|---|---|---|---|
| 0 (F) | 0.0000 | -0.0020 | -0.0018 |
| 4 (low A) | 0.3368 | 0.3361 | 0.3363 |
| 16 (A) | 1.3470 | 1.3499 | 1.3501 |
| 28 (A) | 2.3572 | 2.3633 | 2.3635 |
| 40 (high A) | 3.3673 | 3.3763 | 3.3765 |
| 43 (C) | 3.6199 | 3.6295 | 3.6297 |

ngspice agrees to 0.1 mV everywhere. **1.0102 V/octave at the bar, 1.0134 V/octave at the output**
(low A to high A): the current is 1.0 % above the 8.333 mA a volt an octave needs (5 V / 590 ohm,
less Q9's alpha), and the T&H adds 0.3 %: its loop gain is held down by Q24's base current, which Q23
supplies through R58 (Q24 carries 3.1 mA at low A, 6.0 mA at high A). The oscillators' scale
trimmers take both out. The hold: +0.2 mV at release (Q13 turning off), then nothing measurable (no
leakage in the model).

**Low-note priority.** High A held, the A at key 16 added, low A added, then released in reverse:
`kbd` 3.3763 -> 1.3508 -> 0.3367 -> 1.3508 -> 3.3763 V (ngspice identical).

**Glide** (GLIDE switch ON; legato low A -> high A -> low A with the trigger held; times from the
moment the new key's contact takes over; 10-90 % of the 3.04 V step, and to within 1 cent):

| GLIDE | R | up 10-90 % | up to 1 cent | down 10-90 % | down to 1 cent | up / down s per octave (middle) |
|---|---|---|---|---|---|---|
| 0 (= switch off) | 0 | 0.29 ms | 1.09 ms | 0.93 ms | 1.19 ms | 0.12 ms / 0.38 ms |
| 0.25 | 375k | 109 ms | 139 ms | 206 ms | 264 ms | 45 ms / 84 ms |
| 0.5 | 750k | 218 ms | 277 ms | 412 ms | 526 ms | 90 ms / 168 ms |
| 0.75 | 2.875M | 832 ms | 1.058 s | 1.574 s | 2.012 s | 345 ms / 642 ms |
| 1 | 5M | 1.443 s | 1.834 s | 2.733 s | 3.495 s | 598 ms / 1.115 s |

ngspice agrees to the last digit shown in every case. The 1 % and 1-cent figures follow tau = (R61 +
R_GLIDE) C6 and the two rails: at full GLIDE, up = 5.0 s x ln((9.83 + 1.10)/(9.83 - 2.26)) = 1.84
s, down = 5.0 s x ln((2.26 + 4.44)/(-1.10 + 4.44)) = 3.48 s.
Lowest F to top C and back at full GLIDE (the forum's measurement): **up 2.18 s, down 4.29 s** to
within 1 cent (10-90 %: 1.72 s and 3.34 s; ngspice the same to 1 ms). The forum's unit: 2.6 s up,
4.2 s down. The down glide matches; the up glide is 16 % short, and the model's down/up ratio (1.97)
is above the unit's (1.6): a GLIDE pot about 20 % above 5 Mohm with a smaller V_GS on Q10, or RA's
R109 1k (§4), moves both toward it. Not fitted.

**Pitch wheel.** At the detent 6.120 V on LHC pin 3 (unloaded); the travel's ends 4.62 V and 7.62 V
(the assumed 30 % of the track).

**Against real units** (2026-10-26; recordings/index.md). GLIDE at 10 (the board, the render tool's
keys 33, 42 and 2: D, B and G), against Marc Doty's SN 5055 ("some decent glide time", knob not
stated) and ita-shin's vintage unit:

| glide | model | real |
|---|---|---|
| D up to B, 9 semitones | 17.7 slowing to 16.6 semitones/s, stops dead; 90 % in 0.47 s | Doty: a constant 17.4 semitones/s, stops dead; 0.46 s |
| B down to G, 40 semitones | 14.2 slowing to 6.4 semitones/s; 3.5 s; an exponential aimed 31 semitones past G | Doty: 15 slowing to 7.5; 3.1 s; aimed 35 semitones past G1 (tau 4.74 s) |
| F up to C, the whole keyboard | 24.1 slowing to 16.4 semitones/s (0.68), stops dead; 1.88 s | ita-shin, F2 to C6: 27 slowing to 18 (0.67), stops dead; 1.68 s (GLIDE lower: tau 3.6 s) |

The shape (towards one of Q24's two rails, not towards the note) and the rails' places match. Doty's
glide fits GLIDE near 10 (tau 4.74 s against the model's 5.0 at 5M). Neither video gives the knob,
so GLIDE's law (`a0.15`) stays a guess.

**At the top setting** (2026-11-24; recordings/measurements-2026-11-24-*.md), each glide fitted as
an exponential in semitones (the time constant, and where it aims past the note):

| unit | glide | time constant | aimed past | t90 | the model, the same glide |
|---|---|---|---|---|---|
| SN 4558, "full on" | F2 up to C6, 43 st | 6.0 s | 75 st | 2.35 s | 1.82 s |
| | C6 down to F2 | 5.9 s | 37 st | 3.84 s | 3.84 s |
| SN 3856, "10" | A up 36 st | 6.0 s | 86 st | 1.82 s | 1.55 s |
| | A down 36 st | 5.6 s | 24 st | about 4.0 s | 3.09 s |
| SN 5250, "max" | A down 36 st | 4.6 s | 44 st | 2.32 s | 3.09 s |
| SN 6036, "full" | up and down alike | 6.1-6.3 s | 42-46 st | | |

The model fitted so: 4.9-5.1 s, aimed 91 st past the top and 29 past the bottom. The asymmetry
spreads from none (SN 6036) through SN 4558's 1.6 (the forum's unit's) to SN 3856's 2.2 (the
model's 2.1): Q10's V_GS, which the 2N4303's data sheet leaves anywhere from about 0.3 to 2.7 V at
its 3 mA. The time constant runs 3.6-6.3 s at the top setting (ita-shin's 3.6, SN 5250's 4.6, four
at 5.6-6.3); the model's 5.0 (5M on 1 uF) inside. Every unit with an up glide (three, the forum's
among them) glides up 17-29 % slower than the model; the downs fall either side.

## 8. Open questions

- The pots' laws: GLIDE ("No. 1 taper"), the wheels' share of their tracks. A measured unit's glide
  time against the dial would fix GLIDE's; the PITCH wheel's range in semitones (the forum's +8/-7)
  with the oscillator board's input fixes the wheel's.
- Q10's V_GS (the 2N4303's spread) sets the glide's up/down ratio; R54 (1.5k SM, 1k RA) too. The
  forum unit's 2.6 s / 4.2 s (ratio 1.6) lies between the SM's 1.9 and RA's 1.4.
- The loads on `kbd`: the oscillator board's keyboard input and the filter's KEYBOARD CONTROL
  resistors (filter.md). The loop holds the output to the pitch whatever the load (R18 3.9k already
  draws 2.6-3.5 mA), so they don't move it measurably; not included.
- Board leakage and the held voltage's drift (SM 8.6) are not modelled.
