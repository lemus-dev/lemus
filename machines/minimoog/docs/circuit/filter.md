# Filter board (PCB No. 4): VCF, VCA, A-440, external pre-amp

Netlist: `core/netlists/filter.cir` (Circuits 6, 7, 13 and the panel's control mixer; Circuit 12 is
not in it yet). Source: the service manual's **Figure 9-11 "Filter printed circuit board No. 4
schematic diagram"** (`private/docs/schematic/sm-fig9-11-filter-board4-schematic.png`, 4632 x 3132,
fantasyjackpalance scan, every value legible), cross-checked with the R.A. Moog Co. drawing **1446
rev C "Mini D Voltage Controlled Filter"** (6/14/71, SN 1130; `ram-04-board4-vcf-circuit6-dwg1446-revC.png`),
which also draws the front panel's audio and control mixers. Crop boxes below are fractions of
Fig. 9-11 (x0 y0 x1 y1).

The board's pins (Fig. 9-11's circles): 1 and 13 +10 V; 8 -10 V; 3 Q26's collector return
(-10 V on dwg 1446, "-10" at R605); 15 +15 V; 12 GND; 20 SW GND; 4 AUDIO INPUT; 5 CONTROL NODE;
16 AMT OF CONTOUR; 7 and 6 EMPHASIS; 9 CONTOUR INPUT; 10 EXT. LOUDNESS INPUT; 21 MAIN OUTPUT;
22 TO HEADPHONE AMP; 14 A-440 POWER SWITCH; 11 INPUT, 17 OUTPUT, 19 LAMP (Circuit 12).

Semiconductors: TIS97 (ladder, buffer, VCA pairs; the "M" marks matched sets on dwg 1446), TIS92
(Q28, alternate 2N3904), TIS93 (Q26, alternate 2N3906), 2N4058 (Q1, Q12, Q17, Q9, Q33), 2N3392
(Q4, Q25), 1N458A or CL1 (CR1, CR2), "SG3246" (CR3, CR4). Note 3: Q26 and Q28 matched to +-3 mV
at 20 mA.

## Circuit 6, the voltage-controlled filter (crop 0.40 0.44 0.86 0.92)

**How it works.** The control node (pin 5) is a resistor to ground, R70 1.8k plus the SCALE
rheostat R49 500 (with C18 100 pF): the panel's control sources push currents into it, so its
voltage is their sum times about 2 kOhm. Q26 (PNP) has its base on that node and its emitter on
Q28's base, so Q28's V_BE is the node's voltage plus Q26's V_EB; the RANGE trimmer R39 (10k, +10 V
to ground) through R46 68k sets the current Q26 carries, which makes Q28's collector current that
current times exp(V_node / V_T): the matched NPN/PNP pair cancels both junctions' temperature
drift at that current. Q28's collector, through R60 680, is the ladder's tail.

The ladder is Moog's: the input pair Q29/Q30, then three common-base pairs (Q23/Q24, Q19/Q20,
Q10/Q11) and the top pair Q2/Q3 whose collectors go to +10 V, with C16, C11, C7, C3 (0.068 uF)
across each pair's emitters. The bases sit on the string R4 220 (from +10 V), R16, R32, R41, R52
(150 each) and R67 200 to ground, C24 220 uF across R67: about 1.5 V a step, each pair's bases
tied. The audio comes in at pin 4 through C27 10 uF to Q29's base, which R54 470 ties to the
string's foot (an AC ground through C24); Q30's base takes the emphasis feedback from the wiper of
R73 REGEN CAL (1k), which with R76 330 divides pin 6's signal against the same foot.

The output is the top pair's emitters, AC-coupled (C5, C1 0.22 uF, R31, R38 47k to ground) into a
differential amplifier: Q8 driving Q7 as a Darlington, Q6 driving Q5, R24 220k and R20 100k the
followers' emitter loads, R26 1k the tail from -10 V. Q7's (and Q8's) collector is the output, node
`o`, loaded by R3 1k and R7 180 from a rail filtered by R6 47 and C9 100 uF; Q5 and Q6 collect to
+10 V. The emphasis feedback leaves from R3/R7's junction through C10 10 uF to pin 7: the panel's
EMPHASIS pot (dwg 1446: R14, 50k, "ccw audio", a rheostat) between pins 7 and 6, then R76/R73.

**Parts** (net names as in the netlist):

| Part | Value | Nets | Notes |
|---|---|---|---|
| R70 | 1.8k | s - r49a | |
| R49 | 500 trim SCALE | r49a - s (rheostat: wiper to s) | dwg 1446: R602 2.4k fixed |
| C18 | 100 pF | s - 0 | |
| R74 | 47k | pin 16 (amtw) - s | dwg 1446: R601 47k, from the AMOUNT OF CONTOUR pot's wiper (R17 5k) |
| R39 | 10k trim RANGE | p10 - rngw - 0 | dwg 1446: R603 10k |
| R46 | 68k | rngw - x | dwg 1446: R604 120k |
| Q26 | TIS93 | C q26c, B s, E x | read at 4x zoom: the bar is on top, the base lead goes up to s, the arrowed lead (emitter) down-right to x; dwg 1446 the same (Q601) |
| R45 | 330 | q26c - pin 3 (-10 V) | dwg 1446: R605 330 to -10 |
| Q28 | TIS92 | C m28, B x, E 0 | |
| R60 | 680 | m - m28 | |
| R4 | 220 | p10 - ba | |
| R16, R32, R41, R52 | 150 | ba-bb, bb-bc, bc-bd, bd-be | |
| R67 | 200 | be - 0 | |
| C24 | 220 uF | be - 0 | dwg 1446: C606 200 uF |
| Q2, Q3 | TIS97 | C p10, B ba, E t1 / t2 | |
| Q10, Q11 | TIS97 | C t1 / t2, B bb, E u1 / u2 | |
| Q19, Q20 | TIS97 | C u1 / u2, B bc, E v1 / v2 | |
| Q23, Q24 | TIS97 | C v1 / v2, B bd, E w1 / w2 | |
| Q29, Q30 | TIS97 | C w1 / w2, B b29 / b30, E m | |
| C3, C7, C11, C16 | 0.068 uF | t1-t2, u1-u2, v1-v2, w1-w2 | |
| C27 | 10 uF | b29 (+) - pin 4 | |
| R54 | 470 | b29 - be | dwg 1446: R610 470 |
| R76 | 330 | be - r73a | dwg 1446: R608 150 |
| R73 | 1k trim REGEN CAL | pin 6 - (wiper b30) - r73a | |
| C5, C1 | 0.22 uF | t1 - b8, t2 - b6 | |
| R31, R38 | 47k | b8 - 0, b6 - 0 | |
| Q8 | TIS97 | C o, B b8, E e8 | |
| R24 | 220k | e8 - n10 | |
| Q7 | TIS97 | C o, B e8, E tl | |
| Q6 | TIS97 | C p10, B b6, E e6 | its collector node is labelled "+10" |
| R20 | 100k | e6 - n10 | |
| Q5 | TIS97 | C p10, B e6, E tl | |
| R26 | 1k | tl - n10 | |
| R3 | 1k | o - pp | |
| R7 | 180 | pp - rr | |
| C9 | 100 uF | rr - 0 | dwg 1446: C610 80 uF |
| R6 | 47 | p10 - rr | |
| C10 | 10 uF | pp (+) - pin 7 | |

## Circuit 7, the voltage-controlled amplifier (crop 0.40 0.00 0.86 0.42)

**How it works.** Two differential stages in cascade, then a PNP output pair. The filter's output
`o` comes in through R2 82k and C6 0.33 uF to Q16's base, which R34 820 ties to the bias node n2
(R22 120 from the load string, R36 510 and C15 220 uF to ground; Q15's base sits on n2): the
input is divided by about 100 before the first pair. The first pair's tail is Q18, a
voltage-to-current converter from the loudness contour (pin 9, R59 68k into the base; R37 6.8k
and R43 270k to -10 V in the emitter): its collector current, through R35 1k, sets the stage's
gain. Its collectors (loads R19, R23 100 and the 1ST VCA BAL trimmer R14, 25) drive the second
pair Q14/Q13 directly; that pair's tail is Q21, from the rear's loudness input (pin 10, R51 33k;
R42 3.3k and R44 150k to -10 V), through R33 470. The second pair's loads (R18, R21 330, the 2ND
VCA BAL trimmer R12, 100) and the first's hang off a string from +10 V: R10 120 (C4 220 uF
across it), R11 150, R13 120; R22 off its foot. Q1 (2N4058) takes R10's drop on its base, R9 62
in its emitter: about 8 mA for the output pair Q12/Q17 (2N4058, R8 and R28 8.2 Ohm emitter
resistors), which take the second stage's collectors on their bases (Q14's to Q12, Q13's to Q17;
read at zoom, crop 0.47 0.10 0.64 0.22: Q16's collector goes to Q14's base, Q15's to Q13's). Q12
collects into R30 680, Q17 into R29 680: Q17's collector, clamped by CR2 (to ground) and CR1 (to
+10 V), is the output, AC-coupled by C2 10 uF to R75 1k (pin 21, main output) and R77 1k (pin 22,
the headphone amp).

So the VCA's gain is linear in the loudness contour's current (the first stage) times a gain the
loudness input sets (the second stage; the jack's normalling sets it with nothing plugged in:
docs/circuit/wiring.md). Both stages' common-mode currents move the load string: that is the
VCA's thump and its BAL trimmers' job.

| Part | Value | Nets | Notes |
|---|---|---|---|
| R2 | 82k | o - vi | read along the board: R2's foot runs under the VCA to x=0.70 and down to the buffer's collectors (crop 0.38 0.28 0.90 0.50) |
| C6 | 0.33 uF | vi - b16 | |
| R34 | 820 | b16 - n2 | the line under Q16/Q15 crosses their emitter line without a dot |
| R22 | 120 | vj - n2 | |
| R36 | 510 | n2 - 0 | |
| C15 | 220 uF | n2 (+) - 0 | |
| Q16, Q15 | TIS97 | C c16 / c15, B b16 / n2, E e16 | |
| R35 | 1k | e16 - c18 | |
| Q18 | TIS97 | C c18, B b18, E e18 | |
| R59 | 68k | pin 9 (vcont) - b18 | |
| R43 | 270k | e18 - n10 | |
| R37 | 6.8k | e18 - 0 | |
| R19, R23 | 100 | c16 - j1, c15 - j2 | |
| R14 | 25 trim 1ST VCA BAL | j1 - (wiper vj) - j2 | |
| Q14, Q13 | TIS97 | C c14 / c13, B c16 / c15, E e14 | |
| R33 | 470 | e14 - c21 | |
| Q21 | TIS97 | C c21, B b21, E e21 | |
| R51 | 33k | pin 10 (vloud) - b21 | |
| R42 | 3.3k | e21 - 0 | |
| R44 | 150k | e21 - n10 | |
| R18, R21 | 330 | c14 - h1, c13 - h2 | |
| R12 | 100 trim 2ND VCA BAL | h1 - (wiper vh) - h2 | |
| R13 | 120 | vj - vh | |
| R11 | 150 | vh - vg | |
| R10 | 120 | vg - p10 | |
| C4 | 220 uF | p10 (+) - vg | |
| Q1 | 2N4058 | C c1, B vg, E e1 | |
| R9 | 62 ("R9,62") | p10 - e1 | |
| R8, R28 | 8.2 Ohm | e12 - c1, e17 - c1 | |
| Q12 | 2N4058 | C c12, B c14, E e12 | |
| R30 | 680 | c12 - 0 | |
| Q17 | 2N4058 | C k, B c13, E e17 | |
| R29 | 680 | k - 0 | |
| CR2 | 1N458A | anode 0, cathode k | |
| CR1 | 1N458A | anode k, cathode p10 | |
| C2 | 10 uF | k (+) - vo | |
| R75, R77 | 1k | vo - pin 21, vo - pin 22 | |

The netlist loads pin 21 with `rload` (100k) and pin 22 with 100k until the jack and headphone
amp are in (board 3).

## Circuit 13, the A-440 reference oscillator (crop 0.03 0.00 0.38 0.42)

A Wien-bridge oscillator: Q22 (TIS97, R25 75k collector, R47 33.2k emitter) and Q9 (2N4058, R15
3.32k emitter, R17 4.75k collector) give a gain of about 3; the bridge is R71 4.75k plus the
A-440 ADJ rheostat R68 (1k wirewound) in series with C13 0.030 uF (C17, selected 600-1200 pF,
"TRIM AMPL. & FREQ.", across it) from Q9's collector to Q22's base, and R55 16.9k with C19 0.030 uF
(C25 likewise) from there to ground, R50 82k the base's bias from the supply. CR3/CR4 (SG3246,
back to back) with C12 0.1 uF and R27 470k load Q22's collector as the amplitude grows: the
oscillator's level control. Q4 (2N3392, R1 680k or 2.2M "SELECTED" in its collector, R5 22k
emitter) buffers it, and R40 2.2k with C8 0.1 uF put it on Q12's base (Q14's collector). The
supply is pin 14, switched by the panel's A-440 switch; R40 reads 2.2K at zoom (22K in the
reduced view; Table 7-8's 852-512222 is 2.2K). The netlist takes C17 and C25 at 900 pF. It puts
Q4's collector on the supply through 47 ohm, as dwg 1443 (1971) has it (R1307), not through R1:
through 680K-2.2M Q4 saturates and loads Q9's emitter, and the loop clips (docs/model.md, "The
A-440"). As a follower the drawn parts give 437.4 Hz with h2 -42.5 and h3 -33.8 dB, where Doty's
SN 5055 measures 437.7 Hz, -44 and -34 (recordings/index.md).

## Circuit 12, the external pre-amp and overload lamp driver (crop 0.03 0.43 0.38 0.94)

Not in a netlist yet. INPUT (pin 11) through R78 1k and C23 0.1 uF to Q27's base (R66 100k to
pin 12 GND); Q27/Q32 (TIS97) a pair with R58 150k to -10 V; Q27's collector (R65 27k to +10 V,
R64 100 + C22 100 pF across it) drives Q33 (2N4058, emitter +10 V, collector R57 10k to -10 V),
whose collector is the output; R61 200k back to R63 1k (Q32's base), R62 1k and C26 220 uF to
GND: a gain of about 200 (46 dB), C21 10 pF across R61 and R63. Output through C20 1.0 uF to pin
17 (the panel's EXTERNAL INPUT VOLUME pot, into the mixer). The lamp driver: R53 10k from the
output into Q25 (2N3392, collector +15 V) charging C14 0.47 uF; R36 100k and R48 680k (to -10 V)
into Q31's base (TIS93; its emitter on R69 10k from +15 V), which drives Q34 (TIS92) switching
the lamp through R72 47 (pins 19, 20).

## The panel's control mixer (dwg 1446, PROVISIONAL)

Dwg 1446 draws the panel side (crop of the drawing 0.00 0.46 0.70 1.00): EXT. FILT. CONTROL
INPUT (J2, normalled to ground) through R51 100k; MODULATION (from the left-hand controller) by
SW15 through R52 33k; KEYBOARD CONTROL by SW16 through R53 300k ("1/3") and SW17 through R54 150k
("2/3"); CUTOFF FREQUENCY, a pot from +10 to -10 V, its wiper through R55 200k; all into the
CONTROL INPUT NODE (pin 5); AMOUNT OF CONTOUR, R17 5k from the contour generator, wiper to pin
16 (R601 47k on the board). EMPHASIS: R14 50k "ccw audio", wired as a rheostat between pins 7 and
6. The netlist names these RP51-RP55, SP15-SP17, PCUT (value unknown: 10k), PAMT, PEMPH, until
the service manual's panel wiring (Fig. 9-16) replaces them.

Dwg 1446 also draws the audio mixer: OSC 1, OSC 2, OSC 3 and NOISE each into a 25k pot (R6, R7,
R8, R10), the external input amplifier's output direct; each wiper through 33k (noise 12k) and its
switch (SW9-SW13) to the AUDIO INPUT NODE (pin 4). The mixer resistors feed Q29's base, which R54
470 holds at an AC ground: the bus is a current summer into 470 Ohm, so the input pair sees each
source divided by about 70 (33k) or 26 (12k).

## Checked

- ngspice (`tools/spice/compare_circuit.py`, 192 kHz, 20 ms: a 200 Hz 50 mV sine into pin 4, the
  loudness contour stepping 0 to 5 V at 2 ms, pin 10 at 5 V, EMPHASIS at half): every output within
  0.13-0.18 % of its range; 1.2 Newton iterations a sample.
