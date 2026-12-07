# Contour generators (contour.cir)

Board 2's circuit no. 8, the DUAL CONTOUR GENERATOR: the FILTER CONTOUR and LOUDNESS CONTOUR
generators, their shared trigger section and the board's +9.3 V decoupling, on the B row of board 2's
edge connector (CO2B: [wiring.md](wiring.md) §7.2), with the panel's ATTACK TIME, DECAY TIME and
SUSTAIN LEVEL pots, AMOUNT OF CONTOUR, the S-TRIG jack and the left-hand controller's DECAY switch.
The keyboard circuit on the same board is [keyboard.md](keyboard.md); the filter and VCA the outputs
drive are [filter.md](filter.md).

**Sources** (all under `private/docs/`, not in the repo):

| Key | What | Where |
|---|---|---|
| **SM** | Service manual (Norlin, model 204D) fig 9-7, left half "Circuit No. 8 - Board No. 2 Dual contour generator" | `schematic/sm-fig9-07-contour-keyboard-board2-schematic.png` (4572 x 3084) |
| **RA** | R.A. Moog dwg 1437 "Mini Moog contour generator", circuit 8, board 2 (rev C/D 1971; "old drawing 1437 RevA filed obsolete; this drawing was used for all PC boards 91-114A serial no. 1001 thru 1959"); designators R801-R850, Q801-Q819, D801-D811; it draws the panel pots and the LHC's DECAY switch too | `schematic/ram-01-board2-contour-generator-circuit8-dwg1437.png` |
| **LHC** | SM fig 9-12 "Left hand controller schematic diagram"; R.A. Moog dwg 1449 | `schematic/sm-fig9-12-left-hand-controller-schematic.png`, `schematic/ram-08-left-hand-controller-circuit14-dwg1449.png` |
| **PL** | Parts lists table 7-3 (front panel and LHC: pot values and tapers) and 7-6 (board 2) | `service/fjp-parts-lists-150dpi/replacement-parts-701.gif`, `-706.gif` (bottom), `-707.gif` |
| **TXT** | SM text 2.2.12, 2.10 "Contour generators" (theory), 5.20 and 5.22 (filter and loudness contour checks), 5.21 (double triggering), 8.3 (board 2 modification) | `service/minimoog-204d-service-manual-norlin-ocr.pdf` (text by `pdftotext -layout`) |
| **ERR** | Kevin Lightner's errata: "Error on decay switch (LHC) schematic showing pin 10 going to pin 2 of switch. Pin 10 actually goes to pin 3 of switch." | `papers/general/lightner_minimoog_service_manual_errata.txt` |
| **REID** | Gordon Reid (SOS): a real Minimoog's attack "typically about 30 samples (625 us)" at 48 kHz | `papers/contour/moogforum_how_fast_is_fast_attack_measurement.txt` |

Crop boxes are fractions of the image (x0 y0 x1 y1). SM fig 9-7: filter section 0 0 0.30 0.42 and
0.25 0 0.56 0.42 (zooms 0.30 0.18 0.45 0.40 on Q21/Q22, 0.42 0.18 0.56 0.40 on Q8, 0.27 0 0.56 0.22
on the pin lines); loudness section 0 0.40 0.30 0.78 and 0.25 0.40 0.56 0.78 (zoom 0.18 0.40 0.40 0.62
on Q16); trigger section 0 0.58 0.16 0.78 and 0.20 0.68 0.56 0.76 (CR10); decoupling 0 0.72 0.56 1.
RA: 0 0 0.5 0.38, 0.5 0 1 0.38, 0 0.36 0.5 0.80, 0.5 0.36 1 0.80; followers 0.42 0.18 0.66 0.36 and
0.42 0.53 0.66 0.71; the DECAY switch 0.72 0.52 0.98 0.78; trigger and decoupling 0 0.68 0.56 0.92.
Every value on SM is legible at 1400 px for a quarter sheet; RA at 1500 px for a half sheet.

**Signal order.** Key down: the trigger bus (+10 V) charges C7 through CR10/R60; Q20 pulls the reset
line `rst` down; Q12 lets go of the V-TRIG line `vtrig`, whose rise kicks both R-S flip-flops set
through C1 and C4. Set, each flip-flop turns on its attack switch (Q5, Q16), which charges the timing
capacitor (C5, C2: 10 uF) from +9.3 V through the panel's ATTACK rheostat. A follower (Q22/Q21,
Q3/Q2) gives the output; the output divided against -10 V trips the flip-flop's reset through a
germanium diode (CR3, CR6) at the peak. Reset, the decay switch (Q7, Q18) joins the capacitor
through the panel's DECAY rheostat to the sustain driver (Q8, Q19), which holds the SUSTAIN level.
Key up: Q20 lets `rst` rise, which resets both flip-flops and turns Q12 on; Q12 pulls both sustain
drivers' emitters to ground through CR2 and CR9 (the final decay at the DECAY rate), and with the
DECAY switch OFF also dumps both capacitors through CR7, CR4 and R1401 1.5k.

## 1. Trigger section: CR10, R60, C7, R55, Q20, Q12 (SM 0 0.58 0.56 0.78)

- **gate** is board 2 pin 20B "keyboard trig." (fig 9-17: from the keyboard socket's pin 5, which it
  joins to pin 6, the trigger bus; RA: "SO4/6"). The bus is +10 V while a key's trigger contact is
  closed and -10 V otherwise (the keyboard circuit's R65 5.1k + R34 100k pull it down: keyboard.md;
  RA annotates "+10 V / -10 V").
- **CR10** 1N34A (anode on 20B), **R60 100k** into **C7 0.1 uF**, **R55 47k** into **Q20**'s base
  (2N3392, emitter grounded). R60 C7 = 10 ms.
- **R37 10k** from +9.3 V is the reset line `rst` (Q20's collector), which feeds **R19 10k** to
  **Q12**'s base (2N3415 in PL and RA, "2N3392" on the SM drawing; emitter grounded), **R35 10k +
  CR1** to Q4's base (the filter flip-flop's reset), **R36 10k + CR8** to Q15's base (the loudness
  one's), and **R49 220** to pin 19B, the S-TRIG jack (an S-trigger, a switch to ground, pulls `rst`
  down as Q20 does). Idle, `rst` sits at 2.96 V (RA: "+2.5 V"), loaded by three junctions.
- **Q12**'s collector is the V-TRIG line `vtrig`, pins 21B and 22B (joined on the board), to the LHC
  (pins 11 and 12) and up through **R23 3.3k** to node `t1`, which **R32 10k** pulls to +9.3 V. Idle,
  Q12 saturates: `vtrig` 0.05 V, `t1` 2.33 V (RA: `t1` "+2.5 V", Q12's collector "+0.2 V"). Key down: `vtrig` rises
  to 9.27 V, `t1` to 9.3 V; the 7 V step on `t1` goes through **R26 10k + C1 0.01 uF** to Q1's base
  and **R28 10k + C4 0.01 uF** to Q25's base, setting both flip-flops (RA: Q1's base sees a spike).
- **The trigger's delay.** Q20 needs C7 above its V_BE. Between notes C7 does not sit at 0 V: with
  the bus at -10 V, CR10 is reversed, and a germanium diode leaks (microamps at 10 V) while Q20's
  base-emitter junction holds C7 up only once it breaks down (V(BR)EBO, 5 V minimum for a 2N3392).
  So C7 idles near -7 V, and a key's trigger reaches Q12 after C7 has charged from there to +0.6 V
  through R60: **6.2 ms** in the model (7.7 ms if C7 reached -10 V). After a release C7 sits near
  +0.5 V and the leak pulls it down over a few hundred milliseconds, so a key pressed again soon
  triggers sooner: 1.2 ms 30 ms after the key-up, 3.7 ms 100 ms after, 6.2 ms from 300 ms on (the
  2 Mohm leak's figures). Neither the leakage nor the breakdown is drawn; the netlist has both as
  stand-ins (§11).
- **The release's delay.** Key up: CR10 blocks; C7 (at 3.6 V while the key was down) drains through
  R55 into Q20's base, which stays on until C7 is near its V_BE: Q20 lets go of `rst` **10.0 ms**
  after the key, and `vtrig` falls at 9.2 ms. A key pressed again within that time does not
  retrigger (the model: none at 5 ms), and legato playing (one key down before the last one is up)
  keeps the bus at +10 V: single triggering.

## 2. +9.3 V decoupling: Q26 (SM 0 0.72 0.56 1)

**Q26** (2N3415, alternate 2N3904) is an emitter follower: base from +10 V (pin 1B) through **R62
330**, collector from the raw "+15 V" (pin 4B: board 5's unfused + rail, about +20 V light, see
[power.md](power.md)) through **R63 15**, emitter the +9.3 V rail of both generators. "Since the
timing capacitors can generate 10 milliampere charging spikes, the decoupling circuit keeps these
spikes off the regulated +10V" (TXT). No capacitor is drawn on it (SM); **C8 100 pF** from the +9.3
V line to ground is drawn in the filter section. With the ATTACK pot at 0 the charging current is
up to (9.3 - 0.4) / 100 ohm = 89 mA (R7 limits it), not 10 mA; the model's +9.3 V (9.27 V idle)
dips to 9.02 V then (Q26's base current through R62, R63's drop). RA draws R847 100 (not 330) in the base, C807 100 pF base to
ground and C810 100 pF collector to base; the SM's section 8.3 adds "a 10 pF capacitor between pin
4B and pin 5B" (+15 V to ground) on boards below serial 2000 "to reduce thumping".

## 3. The filter contour generator (SM 0 0 0.56 0.42)

**R-S flip-flop.** **Q1** and **Q4** (2N3392, emitters grounded). Q1's collector load is **R5 3.3k**
then **R6 560** to +9.3 V; **R4 10k** is Q4's. Cross-coupling: **R3 10k** from Q4's collector to Q1's
base, **R14 33k** from Q1's collector to Q4's base. Set (Q1 on) by the trigger through C1; reset (Q4
on) by CR1 from `rst` (no key: held reset) or by **CR3** (1N34A) from the peak comparator. Q1 on is
the attack; Q1 off (Q4 on) is decay, sustain and release.

**Attack.** **Q5** (TIS93, PNP, emitter on +9.3 V) has its base on the R6/R5 junction: Q1 on puts
1.1 mA through R6, Q5 saturates, and its collector, through **R7 100**, drives pin 14B ("to attack")
and the panel's **ATTACK TIME R12** (1 Mohm audio, a rheostat: lug 1 on 14B, wiper on 10B, lug 3
open: wiring.md §1) into pin 10B ("from attack and decay wipers") and **C5 10 uF** (electrolytic,
+50/-10 %) to ground. C5 charges toward +9.3 V with tau = (R12 + R7) C5: 1 ms to 10 s.

**Decay.** **Q6** (2N3392) follows Q1's collector (its emitter on **R8 10k** to -10 V); through **R9
4.7k** it drives **Q7** (2N3392). Q7's collector is pin 13B ("to decay"), the panel's **DECAY TIME
R15** (1 Mohm audio, rheostat, lug 1 on 13B, wiper on 10B); its emitter is the sustain node `fsus`.
While Q1 is on, Q6's emitter is at -0.5 V and Q7 is off; once Q4 has reset the flip-flop, Q7
saturates (its base current, 0.5-1.3 mA through R9, also forward-biases its base-collector junction)
and joins C5 through R15 to `fsus`: C5 decays with tau = R15 C5 toward the sustain level.

**Sustain.** `fsus` is pulled up by **R10 27k** from +9.3 V and held by **Q8** (TIS93, PNP emitter
follower; collector to ground through **R11 100**), whose base network is **R13 4.7k** from pin 12B
(the panel's **SUSTAIN LEVEL R18**, 5k linear, +10 V on its CW end, ground on CCW, wiper on 12B),
**R12 3k** to ground (drawn "R1 3K": see §7) and **R17 150k** to -10 V. Q8's base is 0.385 V_wiper -
0.12 V (from the source impedances, less with the pot's own up to 1.25 kohm), its emitter a V_BE
above that, and C5 settles there.

**Follower and peak comparator.** C5 through **R48 10k** into **Q22** (2N3392), whose collector drives
**Q21** (TIS93): a complementary feedback pair, Q21's emitter on **R50 560** to +9.3 V, its collector
and Q22's emitter together the output, pin 11B ("filter contour output"): C5 less one V_BE. **C11 47
pF** (Q21 base to emitter) or **C12 500 pF** (across R50), both drawn dashed: "use C11 or C12 as
required to prevent parasitic oscillation" (SM note 6); the netlist has C11. The output through
**R33 5.6k** against **R29 16.9k 1%** to -10 V is node `fx`, which **CR3** (1N34A) joins to Q4's
base: as the output rises past about 4.5 V, `fx` passes Q4's V_BE plus CR3's drop (0.82 V at the
trip in the model), Q4 turns on and the flip-flop resets: the peak. The output at the trip is 3.31 V
+ 1.33 (V_BE(Q4) + V_F(CR3)) + 5.6k x I(CR3): **4.53 V** in the model (TXT: "approximately 5
volts"; RA annotates the output "+4.0 V" over "+0.1 V").

**Output.** Pin 11B goes to the panel's **AMOUNT OF CONTOUR R17** (5k linear: lug 3 on 11B, lug 1
ground, the wiper to board 4 pin 16, into the filter's R74 47k: filter.md), which loads the follower
with 5k.

## 4. The loudness contour generator (SM 0 0.40 0.56 0.78)

The same circuit with these designators: flip-flop **Q25** (as Q1) and **Q15** (as Q4), **R40 3.3k**
and **R41 560** (as R5, R6), **R39 10k** (R4), **R38 10k** (R3), **R56 33k** (R14), **R28/C4** (the set),
**R36 + CR8** (the reset from `rst`), **CR6** (the peak); attack switch **Q16** (TIS93) through **R42
100** to pin 18B and the panel's **ATTACK R13** (1 Mohm audio) to pin 9B and **C2 10 uF**; **Q17**
(as Q6) with **R43 10k** to -10 V and **R44 4.7k** to **Q18** (as Q7), collector pin 17B and the
panel's **DECAY R16** (1 Mohm audio); sustain node `lsus` with **R45 27k** and **Q19** (TIS93,
collector through **R46 100**). Differences:

- **Sustain network:** **R57 4.7k** from pin 16B (the panel's **SUSTAIN R19**, 5k linear, +10 V to
  ground) and **R47 4.7k** to ground (drawn as a second "R41 4.7K": §7). No resistor to -10 V. Q19's
  base is V_wiper/2.
- **Follower:** **Q3** and **Q2** (both 2N3392), a Darlington: C2 through **R16 10k** into Q3, Q3's
  emitter into Q2's base, both collectors through **R15 560** to +9.3 V, Q2's emitter the output, pin
  7B ("loudness contour out", to the VCA's pin 9 on board 4). The output is C2 less two V_BE.
- **Comparator divider:** **R24 6.8k** (not 5.6k) and **R27 16.9k 1%**: the trip at 4.02 V + 1.40
  (V_BE + V_F) + 6.8k x I: **5.32 V** at the output, 6.47 V on C2 (RA annotates "+4.5 V" over
  "-0.3 V").

So the two generators differ by design: with the same ATTACK setting the loudness attack charges C2
to 6.47 V where the filter's charges C5 to 5.06 V, both toward 9.3 V: the loudness attack takes 1.55
times as long (§12), and its output idles below 0 V (two V_BE below the capacitor) where the filter's
idles near 0 V. RA draws the same difference (Q818 NPN + Q819 PNP against Q810 + Q811 both NPN,
R818 5.6k against R838 6.8k, R815 3k and R850 150k against R835 4.7k).

## 5. Release, V-TRIG and the DECAY switch (LHC, ERR)

- **CR2** (1N4004) from `fsus` to pin 6B ("to pin 22 (trigger) thru LHC") and **CR9** from `lsus`
  to pin 15B: in the LHC, pins 8 and 9 (from 6B and 15B) are joined to pin 12, which comes back to
  pin 22B, Q12's collector (fig 9-12, RA). While a key is down `vtrig` is at 9.3 V and both diodes are
  reversed. Key up: Q12 saturates and pulls both sustain nodes to a diode drop (0.67 V): "the
  emitter of Q8 is shorted to ground and C5 is discharged through R15 resulting in a final decay
  constant [equal] to the initial decay" (TXT) -- DECAY ON.
- **CR7** (1N4004) from C5 to pin 2B and **CR4** from C2 to pin 8B, both "to decay switch": joined
  to LHC pin 10 "contour gen. dump". **SW1401** (the LHC's DECAY switch; PL's figure 7-1 swaps the
  GLIDE and DECAY switch numbers) with **R1401 1.5k**: per ERR, pin 10 is on the switch's lug 3
  ("ON") and R1401 runs from lug 3 to the common lug 2; lug 1 ("OFF") goes through J1401's normally
  closed contact to LHC pin 11, i.e. pin 21B, Q12's collector. DECAY OFF: C5 and C2 dump through their
  diodes and R1401 1.5k into Q12. DECAY ON: lug 3 to lug 2 only, R1401 shorted and nothing beyond:
  open. A plug in J1401 opens its closed contact: the same as ON (TXT 5.22: "insert a plug in the
  DECAY jack receptacle. The operation should be the same as having the DECAY switch on").
- The two drawings of the switch (fig 9-12 and RA 1449) put pin 10 on the common lug and R1401 between
  the common and lug 3, which shorts R1401 out in the OFF position (a 0-ohm dump) and leaves it
  dangling in ON. RA's contour drawing 1437 puts R1401 in series in OFF, as do TXT ("CR7 is coupled
  through a 1.5K resistor to the collector of Q12") and ERR. The netlist takes the 1.5k in series
  (`.param rdump=1.5k`; `rdump=0.1` is the drawings' version).
- **The shared dump.** C5 and C2 dump through one resistor, each through its own diode: whichever
  capacitor is higher discharges alone until the other's voltage is reached (the loudness capacitor,
  6.5 V at its peak, before the filter's 5 V), then both together into 1.5k: tau = 1.5k x 20 uF =
  30 ms, and the tail slows as the diodes' drops grow relatively. Idle, with DECAY OFF the capacitors
  sit at 0.37 V (a diode above Q12), with DECAY ON at 0.67 V (the sustain nodes'); the outputs idle
  at -0.13 / -0.75 V (OFF) or +0.18 / -0.44 V (ON).
- **Retrigger.** A new trigger during the release sets the flip-flops with the capacitors wherever
  they are: the attack climbs from there (no restart from zero).

## 6. Parts

Board 2, B row (circuit no. 8). Nets as `contour.cir` names them. Panel parts are "panel R12" etc.

| Part | Value / type | Nets | Notes |
|---|---|---|---|
| R62 | 330 | p10 - q26b | RA R847 100 |
| R63 | 15 | p15 - q26c | PL "15 Ohm"; drawn "15 ohm" (the 1 looks like an S) |
| Q26 | 2N3415 (alt 2N3904) | C q26c, B q26b, E p93 | RA Q801 2N3415 |
| C8 | 100 pF ceramic | p93 - 0 | |
| CR10 | 1N34A | gate (20B) - cr10k | RA D809 |
| R60 | 100k | cr10k - c7 | PL lists R60 under both 100 ohm and 100k; drawing and RA R846: 100k |
| C7 | 0.1 uF polyester | c7 - 0 | RA C809 |
| R55 | 47k | c7 - q20b | RA R845 |
| Q20 | 2N3392 | C rst, B q20b, E 0 | RA Q802 |
| R37 | 10k | p93 - rst | RA R843 |
| R49 | 220 | strig (19B) - rst | RA R84 |
| R19 | 10k | rst - q12b | RA R842 |
| Q12 | 2N3415 (PL, RA); drawn 2N3392 | C vtrig (21B, 22B), B q12b, E 0 | RA Q803 |
| R32 | 10k | p93 - t1 | RA R801 |
| R23 | 3.3k | t1 - vtrig | RA R821 |
| R26, C1 | 10k, 0.01 uF | t1 - c1a - q1b | RA R802, C801 |
| R28, C4 | 10k, 0.01 uF | t1 - c4a - q25b | RA R820, C804 |
| Q1, Q4 | 2N3392 | Q1: C q1c, B q1b; Q4: C q4c, B q4b; E 0 | RA Q812, Q813 |
| R6, R5 | 560, 3.3k | p93 - q5b - q1c | RA R804, R805 |
| R4 | 10k | p93 - q4c | RA R806 |
| R3 | 10k | q4c - q1b | RA R803 |
| R14 | 33k | q1c - q4b | RA R807 |
| CR3 | 1N34A | fx - q4b | RA D801 |
| R35, CR1 | 10k, 1N34A | rst - cr1a - q4b | RA R808, D810 |
| Q5 | TIS93 | C q5c, B q5b, E p93 | RA Q814 |
| R7 | 100 | q5c - f14 (14B) | RA R809 |
| panel R12 | 1M audio, rheostat | f14 (14B) - f10 (10B) | FILTER ATTACK TIME; `P12 ... fattack` |
| C5 | 10 uF electrolytic +50/-10 % 50 V | f10 - 0 | RA C803 "timing cap" |
| panel R15 | 1M audio, rheostat | f10 (10B) - f13 (13B) | FILTER DECAY TIME; `P15 ... fdecay` |
| Q6 | 2N3392 | C p93, B q1c, E q6e | RA Q815 |
| R8, R9 | 10k, 4.7k | q6e - n10; q6e - q7b | RA R810, R811 |
| Q7 | 2N3392 | C f13, B q7b, E fsus | RA Q816 |
| R10 | 27k | p93 - fsus | RA R812 |
| Q8 | TIS93 | C q8c, B q8b, E fsus | RA Q817 |
| R11 | 100 | q8c - 0 | RA R813 |
| panel R18 | 5k linear | p10 - f12 (12B) - 0 | FILTER SUSTAIN LEVEL; `P18 ... fsustain` |
| R13 | 4.7k | f12 - q8b | RA R814 |
| R12 | 3k (drawn "R1 3K") | q8b - 0 | RA R815 3k |
| R17 | 150k | q8b - n10 | RA R850 150k |
| CR2 | 1N4004 | fsus - vtrig (6B, through the LHC) | RA D803 CL-1 |
| CR7 | 1N4004 | f10 - dump (2B) | RA D804 CL-1 |
| R48 | 10k | f10 - q22b | RA R816 |
| Q22 | 2N3392 | C q21b, B q22b, E fout | RA Q818 |
| Q21 | TIS93 | C fout, B q21b, E q21e | RA Q819 |
| R50 | 560 | p93 - q21e | RA R817 |
| C11 | 47 pF ceramic (dashed) | q21e - q21b | or C12 500 pF across R50; not on RA |
| R33 | 5.6k | fx - fout (11B) | RA R818 |
| R29 | 16.9k 1% | n10 - fx | RA R819 |
| panel R17 | 5k linear | fout (11B) - famt - 0 | AMOUNT OF CONTOUR; `P17 ... amount` |
| Q25, Q15 | 2N3392 | Q25: C q25c, B q25b; Q15: C q15c, B q15b; E 0 | RA Q804, Q805 |
| R41, R40 | 560, 3.3k | p93 - q16b - q25c | RA R824, R825 |
| R39 | 10k | p93 - q15c | RA R826 |
| R38 | 10k | q15c - q25b | RA R822 |
| R56 | 33k | q25c - q15b | RA R827 |
| CR6 | 1N34A | lx - q15b | RA D805 |
| R36, CR8 | 10k, 1N34A | rst - cr8a - q15b | RA R828, D811 |
| Q16 | TIS93 | C q16c, B q16b, E p93 | RA Q806 |
| R42 | 100 | q16c - l18 (18B) | RA R829 |
| panel R13 | 1M audio, rheostat | l18 (18B) - l9 (9B) | LOUDNESS ATTACK TIME; `P13 ... lattack` |
| C2 | 10 uF electrolytic +50/-10 % 50 V | l9 - 0 | RA C806 |
| panel R16 | 1M audio, rheostat | l9 (9B) - l17 (17B) | LOUDNESS DECAY TIME; `P16 ... ldecay` |
| Q17 | 2N3392 | C p93, B q25c, E q17e | RA Q807 |
| R43, R44 | 10k, 4.7k | q17e - n10; q17e - q18b | RA R830, R831 |
| Q18 | 2N3392 | C l17, B q18b, E lsus | RA Q808 |
| R45 | 27k | p93 - lsus | RA R832 |
| Q19 | TIS93 | C q19c, B q19b, E lsus | RA Q809 |
| R46 | 100 | q19c - 0 | RA R833 |
| panel R19 | 5k linear | p10 - l16 (16B) - 0 | LOUDNESS SUSTAIN LEVEL; `P19 ... lsustain` |
| R57 | 4.7k | l16 - q19b | RA R834 |
| R47 | 4.7k (drawn as a second "R41 4.7K") | q19b - 0 | RA R835 4.7k |
| CR9 | 1N4004 | lsus - vtrig (15B, through the LHC) | RA D807 CL-1 |
| CR4 | 1N4004 | l9 - dump (8B) | RA D808 CL-1 |
| R16 | 10k | l9 - q3b | RA R836 |
| Q3, Q2 | 2N3392 | Q3: C q3c, B q3b, E q3e; Q2: C q3c, B q3e, E lout | RA Q810, Q811 |
| R15 | 560 | p93 - q3c | RA R837 |
| R24 | 6.8k | lx - lout (7B) | RA R838 |
| R27 | 16.9k 1% | n10 - lx | RA R839 |
| R1401 (LHC) | 1.5k | dump - d1401 | `rdump` |
| SW1401 (LHC) | DPDT rocker | d1401 - vtrig, closed while OFF | `S1401 d1401 vtrig !decaysw` |
| SO1 | S-TRIG jack | 19B - 0 when shorted | `SSTRIG strig 0 strig` |

Board 2's own R12, R13, R15, R16, R17, R19 (3k, 4.7k, 560, 10k, 150k, 10k) share their numbers with
the panel's contour pots (R12, R13, R15, R16, R17, R19); the netlist names the panel pots P12 ...
P19 and the board's resistors R12 ..., so both read as on their drawings.

## 7. Where the drawing was hard, and how it was settled

- **Two R1s and two R41s.** SM draws "R1 3K" (Q8's base to ground) and "R1 590 1%" (the keyboard's
  current source), "R41 560 ohm" (Q16's base) and "R41 4.7K" (Q19's base to ground). PL (table 7-6)
  has R1 = 590 1%, R12 = 3k, R41 among the 560-ohm parts and R47 among the 4.7k parts, and no other
  3k or second 4.7k without a place: the 3k is R12 and the second R41 is R47. RA has a 3k (R815) and a
  4.7k (R835) in the same places.
- **R60.** PL lists it under both 852-512101 (100 ohm) and 852-512104 (100k). The drawing says 100K,
  RA R846 100K; with 100 ohm the trigger delay would be a few microseconds and C7 pointless: 100k.
- **Q12's type.** The drawing writes 2N3392 at Q12, PL and RA 2N3415 (alternate 2N3392). The netlist
  has 2N3415 (provisional model, β 300); in a saturated switch the two behave alike.
- **Crossings.** Q4's collector line (R4 down to Q4) crosses the Q1-collector line (to Q6, R14) with
  no dot; the loudness flip-flop's Q15 collector line crosses Q25's collector line (to R56) with no
  dot; pin 19B's line crosses the R23/Q12 vertical with no dot (R23's lower end is Q12's collector,
  not S-TRIG). The +9.3 V line in the loudness section is routed round Q16 (from R41's top through
  R39's top to the right-hand +9.3 V): one net.
- **Diode directions.** CR3, CR6: bars toward Q4's and Q15's bases (cathodes there). CR1, CR8:
  cathodes on the bases. CR2, CR9, CR7, CR4: cathodes on the LHC pins. CR10: bar on the R60 side
  (cathode), anode on 20B. Each is the only direction in which the circuit works as TXT describes.
- **Q21 and Q8** are PNP (TIS93, the arrow on the emitter pointing in); Q21's emitter is on R50 (its
  upper lead), Q8's on `fsus` (its upper lead).
- **The DECAY switch**: §5.

## 8. SM against RA (dwg 1437)

| | SM fig 9-7 | RA dwg 1437 |
|---|---|---|
| decoupling | R62 330 into Q26's base; no capacitors | R847 100; C807 100 pF base to ground, C810 100 pF collector to base |
| Q12 | 2N3392 (drawn) | 2N3415 (Q803) |
| follower compensation | C11 47 pF or C12 500 pF (dashed) | none |
| release diodes | 1N4004 | CL-1 (D803, D804, D807, D808) |
| DECAY switch | (fig 9-12: R1401 bypassed in OFF) | R1401 in series in OFF (§5) |
| annotations | none | outputs +4.0 V / +0.1 V (filter), +4.5 V / -0.3 V (loudness); `t1` +9.3 / +2.5 V; Q12's collector +9.3 / +0.2 V; `rst` +2.5 / +0.2 V; trigger +10 / -10 V |

Every other part and connection agrees one for one (the RA column of §6).

## 9. Trimmers and calibration

Board 2's contour section has no trimmers. The calibration procedure only checks it: 5.20 and 5.22
(attack rising with ATTACK, decay with DECAY, SUSTAIN "fully clockwise: the pitch should rise and
hold and with release of the key, sound should diminish instantly"; "set DECAY control to 1 second
and turn DECAY switch on: the note should decay gradually after key is released"), 5.21 (double
triggering, a keyboard contact matter). The two contours' peaks and levels are set by the parts
alone; the VCA's balance trimmers (board 4) null the loudness contour's feedthrough.

## 10. Semiconductors

`models.cir` has 2N3392, TIS93, TIS97. PROVISIONAL models at the top of `contour.cir`: **1N34A**
(germanium point contact: IS 0.2 uA, N 1.45, RS 8 ohm: 0.17 V at 20 uA), **1N4004** (IS 2.5 nA, N
1.8: 0.6 V at 1 mA), **2N3415** (as models.cir's NPNs, β 300). The peak voltage hangs on Q4's V_BE
and CR3's drop (§3): 1.33 V of output per volt of V_BE + V_F; a real 1N34A's forward drop at 20 uA
(0.1-0.25 V) and leakage (a few uA at 10 V) vary a lot.

## 11. The netlist

**Interface.** Input `gate`, pin 20B in volts (-10 idle, +10 key down). Outputs `fout` (11B), `famt`
(AMOUNT's wiper), `lout` (7B); probes `c5`, `c2`, `fsus`, `lsus`, `vtrig`, `rst`. Controls `fattack`,
`fdecay`, `fsustain`, `lattack`, `ldecay`, `lsustain`, `amount`, `decaysw` (1 = ON), `strig` (1 =
S-TRIG shorted). Rails: +10, -10 and the raw +15 V (Q26's collector only) as constants. Params
`rdump` (§5), `rlk10`, `vbv20`, `cob` (below).

**Pots.** ATTACK and DECAY are 1 Mohm "audio" rheostats (PL: "rotary pot, audio, 1 Megohm"),
resistance growing from lug 1 (CCW): `P12 f14 f14 f10 1meg fattack j0.098/0.61/0.068` is 0 ohm to
0.098 of the rotation, 6.8 % of the track at 0.61, then straight to 1 Mohm at 1: the type J law the
panel's printed TIME scale gives (`docs/model.md`, "Pots"; until 159ea56 the placeholder `a0.15`). Zero ohm at 0 matches REID's 625 us
attack; a pot's end resistance would add to R7's 100 ohm. SUSTAIN and AMOUNT are 5k linear.

**Stand-ins** (not drawn; each documented in the netlist):

| Element | Why | Value |
|---|---|---|
| RLK10 across CR10 | a germanium diode's reverse leakage, which sets where C7 idles (§1) | 2 Mohm (5 uA at 10 V) |
| VBV20 + DBV20 into Q20's base | Q20's emitter-base breakdown, the other end of C7's idle voltage | breakdown at 7 V |
| CQ1_be, CQ4_be, CQ25_be, CQ15_be | the flip-flop transistors' collector-base capacitance: without charge storage a slowly driven bistable has no solution past its switching point, and the solver stalls there (at ATTACK 0.5 it stopped at the peak). 4 pF still failed one sample; 10 pF passes every case. Integrated by backward Euler (the `_be` names, since 2026-11-24): with 0.1 us against a 22 us step the trapezoidal rule rang on them, a flip-flop switching back and forth a sample at a time after the other's switch (`docs/solver.md`, "A converged sample on the wrong side") | 10 pF |
| loads: P17 + R4_74 47k; R4_59 68k + Q4_18 (TIS97) + R4_37 6.8k + R4_43 270k | the filter board's inputs on 11B (through AMOUNT) and 7B (board 4 pin 9), as fig 9-11 draws them; R74's far end on ground (the control node is about 2 kohm to ground), Q18's collector on +10 V (its real one is the VCA's tail through R35 1k) | |

Without RLK10 and DBV20 (`rlk10=1e12 vbv20=-100`) C7 idles at -10 V and the trigger delay is 7.7 ms.

**Diodes** are D elements named DCR1 ... DCR10 after the drawing's CR numbers (a name beginning with C
is a capacitor in the netlist syntax).

## 12. Measurements (96 kHz; the solver against ngspice 47 on the same deck)

Cases in `$SCRATCH/ctl/measure_contour.py` (scratch, not in the repo), gate on at 0.2 s. Times are
from Q12's release (`vtrig` up through 4.6 V), which comes **6.19 ms** after the gate (ngspice
6.19); the release starts **10.0 ms** after the gate falls (`rst` back up; ngspice 10.0). Peaks:
filter **4.53-4.55 V**, loudness **5.32-5.35 V** (ngspice within 0.03 V: the fast attack's peak
falls between samples).

**Attack** (SUSTAIN at 10, so the decay doesn't cut the peak short):

| ATTACK | R | filter: to peak / 10-90 % | loudness: to peak / 10-90 % | ngspice |
|---|---|---|---|---|
| 0 | 0 | 0.78 ms / 0.62 ms | 1.22 ms / 0.93 ms | 0.79 / 0.62; 1.22 / 0.93 |
| 0.5 | 150k | 1.125 s / 0.885 s | 1.739 s / 1.335 s | identical |
| 1 | 1M | 7.16 s / 5.65 s | 11.24 s / 8.66 s | identical (7.160, 11.24) |

At 0 the time constant is R7 100 ohm plus Q5's and Q26's resistance on 10 uF; REID measured "about
30 samples (625 us)" on a real one, which includes the VCA. The loudness attack is 1.55 times the
filter's at every setting (the higher trip on C2, §4).

**Decay** (SUSTAIN at 0; tau = the time from the peak to 1/e of the way down):

| DECAY | R | filter tau | loudness tau | ngspice |
|---|---|---|---|---|
| 0 | 0 | 0.85 ms | 0.86 ms | 0.84, 0.86 ms |
| 0.5 | 150k | 1.487 s | 1.492 s | identical |
| 1 | 1M | 9.60 s | 9.67 s | identical |

(1 Mohm x 10 uF = 10 s: the 40 s gate leaves 2 % of that decay unfinished, which shortens this
measure by 3 %; at 0 the time constant is Q7's and Q8's resistance on 10 uF.)

**Sustain** (output while held, after the decay; DECAY 0):

| SUSTAIN | filter | % of peak | loudness | % of peak |
|---|---|---|---|---|
| 0 | 0.074 V | 2 | -0.425 V | (below zero) |
| 0.5 | 1.690 V | 37 | 1.753 V | 33 |
| 1 | 3.861 V | 85 | 4.498 V | 85 |

ngspice: identical to the last digit. Full SUSTAIN is 85 % of the peak, not 100 % (the spec's "0 to
100% of contour peak"): the filter's output sits at Q8's base voltage (Q8's V_BE up, Q22's down), the
loudness output a V_BE below Q19's (Q19's up, Q3's and Q2's down), and the base dividers top out at
0.385 x 10 V - 0.12 V and 0.5 x 10 V, less the pots' source resistance.

**Release** (from the key up, so including the 10 ms hold; tau = to 1/e of the way to the end):

| DECAY switch | DECAY pot | filter | loudness | ngspice |
|---|---|---|---|---|
| ON | 0 | 11.4 ms | 11.2 ms | identical |
| ON | 0.5 | 1.494 s | 1.498 s | identical |
| OFF | 0.5 | 45.9 ms | 37.0 ms | 45.8, 37.0 ms |

ON: the final decay equals the initial (TXT). OFF: the 1.5k dump, after the 10 ms hold; the loudness
capacitor (higher) goes first, then both share R1401 (§5), so the release is 27-36 ms past the
hold, not R1401 x C = 15 ms.

**Whole runs** (`compare_circuit.py`): a 1 s note at ATTACK 0, DECAY and SUSTAIN 0.5, DECAY switch
OFF: `fout`, `lout`, `c5`, `c2` within 0.04 % of their range at worst (RMS 1 mV); a 1.9 s note at
ATTACK 0.4, DECAY 0.3, SUSTAIN 0.7, DECAY ON: within 0.003 %. The probes that switch in a few
microseconds (`vtrig`, the sustain nodes at the trigger) differ by up to 7 % of their range for one
sample (the edge's place within it); their RMS is under 1 mV.

## 13. Open questions

**Against real units** (2026-10-26; recordings/index.md). On G2 with the filter open, levels from
the output's envelope:

| | model | real |
|---|---|---|
| loudness attack at the scale's 5 s | 10-90 % 1.72 s, peak at 2.82 s; shape (t90-t10)/(t50-t10) 2.55; an RC aimed at 1.34x the peak | Roy's 1974 (synthpro, "only at five"): 2.42 s, 3.56 s; 2.64; 1.21x |
| loudness decay, SUSTAIN 0 | an exponential aimed below zero, c 0.13 (DECAY 0.68: tau 2.35 s, -20 dB at 3.8 s) | Roy's and Doty's units, 11 notes: c 0.07-0.11 (Roy's DECAY "two": tau 2.38 s, -20 dB at 5.3 s) |
| full SUSTAIN after the attack | -0.1 dB re the peak | Roy's: -1.3 dB (SUSTAIN not stated) |

The VCA's tail Q18 runs out of room as drawn. The first pair's emitters sit at about 4.35 V (n2 at
5.0 V off the load string), so Q18's collector meets its emitter once the loudness contour passes
about 4.3-4.4 V. The level is flat from there to the 5.32 V peak. So the model's full SUSTAIN (85 %
of the peak) sounds as loud as the peak, the attack's top flattens, and a decay holds level for its
first 0.45 s. The real decay's c, about 0.11 without that plateau, fits a VCA that doesn't
saturate. The real attack's 1.21 fits one that saturates earlier. One YouTube note at an uncertain
knob setting doesn't settle which, so the circuit stays as drawn.

**More units** (2026-11-24; recordings/measurements-2026-11-24-*.md, eleven more units, nine of
them synthpro's freshly restored ones). Fitted the same way on both sides (in dB, from the peak to
-30 dB, times from the onset), the model's decay at DECAY 0.68-0.72 aims at c 0.175 and runs -3,
-10, -20 dB at 0.49, 1, 1.48 times its -10 dB time; Roy's note fitted so gives c 0.125 and 0.52, 1,
1.49; SN 4558's "about two" c 0.17-0.25 and 0.51, 1, 1.31; seven more units 0.06-0.17 (to -40 dB).
October's 0.07-0.11 came from a different fit: the model's decay sits among the units'. The attack's
shape (t90-t10)/(t50-t10): the model 2.5 at every setting, the units 1.98 (SN 5322, a straight
ramp), 2.0-3.06 (five units), 3.40 (SN 4558). SN 5322's attack overshoots its sustain by 0.55 dB,
as a 1970s service note says the attack often over- or undershoots it: the plateau's place spreads
from unit to unit.

- **The peaks.** As drawn the outputs peak at 4.53 V (filter) and 5.32 V (loudness), above RA's
  annotations (4.0 V, 4.5 V) and near TXT's "approximately 5 volts". The trip is V_BE(Q4) + V_F(CR3)
  through a divider with a gain of 1.33-1.40, so the provisional 2N3392 and 1N34A models move it; a
  real unit's peak (one scope trace of 11B and 7B) would settle it.
- **The trigger delay** (6.2 ms from idle, 1.2-3.7 ms on a re-press 30-100 ms after a release)
  rests on two undrawn junction effects (CR10's leakage, Q20's emitter-base breakdown) whose values
  are guesses. A measurement of key-down to the VCA opening on a real one would settle it.
- **The pots' audio law**: read off the printed TIME scale (type J, `docs/model.md`, "Pots"), not a
  maker's curve; the scale reads about 1.4 times the nominal parts.
- **Sustain at 85 % of the peak** at full SUSTAIN: as drawn; whether real units reach 100 %
  (component spread, the 1N34A) is unknown.
- **C11 or C12**: which one a given board has.
