# Circuit: Teletronix LA-2A, drawing S-1014-1J

Transcribed part by part from the schematic in the Teletronix instruction manual LA-2A (3-66),
page 11: "SCHEMATIC-LEVELING AMPLIFIER, MODEL LA-2A", Teletronix Engineering Co., South Pasadena,
dated 12-21-65, revised 3-18-66, drawing S-1014-1J (`private/docs/teletronix-la2a-instruction-manual-1966.pdf`,
crops in `private/docs/schematic/c*.png`, cut from the page image `p11-000.jpg`, 4972 x 3300).
Voltages in brackets are the ones printed on the drawing.

The scan carries handwritten notes from an earlier owner: "Another unit" with an arrow at the
R7/T4A node, and "Break" and "A" beside R27 in the meter bridge. They are not part of the
drawing and are ignored here.

## Input (crop c1-input.png)

| Part | Value | Between | Notes |
|---|---|---|---|
| TB1 | terminal strip | 1 = 600 Ω, 2 = 250 Ω, 3 = C.T., 4 = 250 Ω, 5 = 600 Ω | balanced input |
| J1 | octal socket | in the 600 Ω legs | "JUMPER PLUG, PAD OR PRE-EMPHASIS NETWORK"; the jumper plug links it straight through |
| T1 | UTC HA-100X | primary 1-2-(4,3 = C.T.)-5-6; secondary 7, (9-8 strapped), 10 | 10 is grounded with the core |
| R5 | 68K | T1-7 to T1-10 (ground) | secondary load |

## Attenuator and gain stage (crop c2-v1.png)

| Part | Value | Between | Notes |
|---|---|---|---|
| R6 | 68K | T1-7 to node A | |
| R7 | 2.7K | node A to node B | always in circuit on this drawing (no Compress/Limit switch, research.md) |
| T4A (gain) | photocell, pins 7-8 | node B to ground (pin 8) | the gain-reduction shunt |
| R1 GAIN | 100K pot | node B (top) to ground; wiper to V1a grid (pin 2) | front panel |
| V1a | ½ 12AX7A | plate 1 [115 V], grid 2, cathode 3 [1.2 V] | |
| R9 | 220K | V1a plate to node N205 | |
| R10 | 1.5K | V1a cathode to ground | unbypassed |
| R11 | 68K | V1a cathode to node F | overall feedback in (below) |
| C1 | .02 µF | V1a plate to V1b grid (pin 7) | |
| R12 | 470K | V1b grid to ground | |
| V1b | ½ 12AX7A | plate 6 [120 V], grid 7, cathode 8 [1.1 V] | |
| R13 | 220K | V1b plate to node N205 | |
| R14 | 2.7K | V1b cathode to ground | unbypassed |
| C7C | 10 µF 450 V | node N205 [205 V] to ground | |
| R16 | 68K | B+ to node N205 | |

## Output stage and feedback (crops c3-out.png, c11-v2b.png)

The manual (page 4): "a totem pole or double cathode follower", "overall amplifier feedback of
approximately 20 DB".

| Part | Value | Between | Notes |
|---|---|---|---|
| C2 | .1 µF | V1b plate to V2a grid (pin 7) | |
| R15 | 470K | V2a grid to node X | grid returned to the totem pole's middle |
| V2a | ½ 12BH7A | plate 6 [220 V], grid 7, cathode 8 | upper tube |
| R17 | 10K | B+ to V2a plate | |
| R18 | 1K | V2a cathode to node X | |
| C3 | .1 µF | V2a plate to V2b grid (pin 2) | |
| V2b | ½ 12BH7A | plate 1 = node X [100 V], grid 2, cathode 3 | lower tube |
| R19 | 470K | V2b grid to ground | |
| R20 | 1K | V2b cathode to ground | unbypassed |
| C5 | 10 µF 450 V | node X (+) to T2-7 | |
| T2 | UTC A-24 | primary 7, (9-8 strapped), 10 (ground); secondary 1, 2, (4-3 strapped = C.T.), 5, 6 | |
| TB2 | terminal strip | 10 = T2-1 (600 Ω), 9 = C.T., 8 = T2-6 (600 Ω), 7 = ground, 6 = STEREO PARALLEL | |
| R21 | 100K | node X to node F | feedback divider |
| R22 | 33K | node F to ground | |
| C4 | 50-380 pF trimmer | node F to ground | sets the top of the response |

Node F also runs left along the top of the drawing to R11, so the feedback is taken from the
totem pole before C5 and the output transformer, and it is DC-coupled into V1a's cathode.

## Side chain (crops c4-side.png, c7-r37.png)

| Part | Value | Between | Notes |
|---|---|---|---|
| R37 LIM. RESP. ADJ. | 1 MEG rheostat (wiper to its top) | node A to node S | rear; the manual's "gain reduction frequency response control" |
| C12 | .001 µF | across R37 | "the high frequency components are not affected because of the low reactance of C12" (page 7) |
| R2 PEAK REDUCTION | 100K pot | node S (top) to ground; wiper to V3b grid (pin 7) | front panel |
| R32 | 1K | V3b grid (7) to V3a grid (2) | the two halves run in parallel |
| V3 | 12AX7A, both halves | plates 1 and 6 tied, cathodes 3 and 8 tied [.75 V] | |
| R33 | 220K | B+ to the V3 plates | |
| R31 | 1K | V3 cathodes to ground | |
| C8 | .03 µF | V3 cathodes to ground | |
| C9 | .02 µF | V3 plates to node Q | |
| C6, R30 | .01 µF, 47K in series | node Q to ground | |
| R3 STEREO ADJ. | 1M pot (screwdriver) | node Q (top) to ground; wiper to V4 grid (pins 1, 7) | rear; Q is also the stereo link (page 5: the V3 output "is applied to the stereo balance control and is also brought out to a terminal") |
| V4 | 6AQ5A | plate 5, screen 6, grid 1/7, cathode 2 | |
| R34 | 22K 2 W | B+ to V4 plate | |
| R35 | 220K | B+ to V4 screen | |
| C7D | 30 µF 450 V | V4 screen to ground | |
| R36 | 1K | V4 cathode to ground | |
| C10 | 50 µF 25 V | V4 cathode to ground | |
| C11 | .01 µF | V4 plate to node E | |
| T4A (gain) | EL panel, pins 3-2 | node E to ground (pin 2) | drawn as a capacitor |
| R8 | 2.2M | across the EL panel (pin 3 to pins 1, 4, grounded) | |

The meter's T4A is driven from node E too (its EL panel beside the gain cell's).

## Gain-reduction meter (crops c5-meter.png, c9-sel.png, c10-bridge.png)

| Part | Value | Between | Notes |
|---|---|---|---|
| R28 | 470K | B+ [275 V] to node M65 | |
| NE-2 | neon lamp | node M65 [65 V] to ground | regulator |
| R26 | 330K | bridge node to ground | |
| R27 | 50K | bridge node to the meter cell | |
| T4A (meter) | photocell, to pin 6 (ground) | | |
| R4 ZERO ADJ. | 1M rheostat | bridge top to node M | front panel, left end, screwdriver |
| R25 | 18-68K | node M to ground | note 3: "value selected to match T4A for correct 'DB gain reduction' reading" |
| R23 | 6.8K | T2-6 to switch pole 1, position 1 | output +10 range |
| R24 | 3.9K | switch pole 1 wiper to meter (-) | |
| VU meter | | | |
| METER SELECTOR | 2 poles, 3 positions | 1 OUTPUT +10, 2 GAIN REDUCTION, 3 OUTPUT +4 | front panel |

Open: which two nodes the meter sits across in GAIN REDUCTION. As read, position 2 joins the
65 V node and node M, which leaves the meter cell out of it, so either a line on the scan is
misread or the drawing differs from the units. research.md, open questions.

## Power supply (crop c6-psu.png)

| Part | Value | Notes |
|---|---|---|
| SW-1 | power switch | |
| F1 | 3/8 A slow blow | 115 V; 15/100 A for 230 V |
| T3 | 500 V C.T. 40 mA; 6.3 V 2 A | primary strapped for 115 or 230 V |
| CR-1, CR-2 | 1N3196 | full wave |
| C7A | 40 µF 450 V | first filter |
| R29 | 4.7K 2 W | |
| C7B | 40 µF 450 V | B+ [275 V] |

Heaters and the meter lamp run from the 6.3 V winding.
