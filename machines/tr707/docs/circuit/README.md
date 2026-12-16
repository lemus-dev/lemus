# TR-707 circuit: transcription from the service notes

The target is the TR-707 (Voicing board 7313604000, pcb 2291098102), as Roland's service notes
draw it (first edition, Jul. 1985). Where the TR-727 differs, the schematic prints it in red. In
this scan, red shows as broken or dash-dot print, and it is marked "broken" in these pages. The
TR-727 values are noted where they could be read; they are not the target.

## Sources (private: `private/tr707/docs/`)

| Key | File | What |
|---|---|---|
| p0-p16 | `service/Roland_TR707_00NN.png` (4961×7016; 1600-px previews in `service/small/`) | The 17 scanned pages |
| p0 | | specifications, panel parts |
| p2, p3 | | exclusive and common parts lists |
| p4 | | block diagram |
| p5-p6 | | circuit description, multiplex Table 1, timing chart |
| p7-p8 | | hi-hat and single-sound text; test program and adjustments |
| p9 | | general circuit diagram: Volume, Switch and LCD boards (read rotated 90° clockwise) |
| p12, p13 | | main (Voicing board) schematic, left and right halves on one grid: columns 1-16 on p12, 12-28 on p13 (25 is not printed), rows A-S |
| p15 | | IC data: HD6303X ports, RD63H114, µPC624C |
| OCR | `Roland_TR707_djvu.txt` | poor; used only to cross-check the printed text |
| MAME | `reference/mame/roland_tr707.cpp` (BSD-3) | a second reader, never the truth |

Values were read from the full-resolution PNGs and from the jp2 originals (`service-jp2/`),
zoomed 2-8×. A value marked "?" or "illegible" is exactly that. A value backed only by MAME says
so.

## Files

| File | Block |
|---|---|
| [eg.md](eg.md) | accent CV (IC31, RA5, Q19) and the ten EG cells |
| [dac.md](dac.md) | RD63H114 (with its IC-data pin table), ROMs, voice select, latch, µPC624C DAC and buffer, MUX/DMUX, JFET sample-and-holds |
| [hihat.md](hihat.md) | the hat's HPF, Q32 VCA and open/closed EG |
| [cymbals.md](cymbals.md) | crash and ride: counters, ROMs, 6-bit DACs, HPF, VCAs |
| [mix.md](mix.md) | Volume board level stages, pan, master, output mute and jacks |
| [control.md](control.md) | CPU decoding, tempo clock, accent ADC, reset, sync and MIDI (brief) |
| [power.md](power.md) | 12 V in, 7805, the −10 V DC-DC converter, the ±B sub-rails |
| [../service.md](../service.md) | test program and the three trim adjustments, as automated checks |

## Open questions (every Flag, combined)

### Drawing errors or doubts with an effect on sound

1. **Crash R58 reads 47K** (p13 B 26). That gives τ = 47 ms, which cannot be right for a 1.31 s
   crash. MAME uses 470K. It is probably a misprint, but the value is unproven: fit it to
   recordings. (cymbals.md 1)
2. **Q20 (hat EG switch) has its base drawn on the accent bus** (p13 P-Q 15-23). As a PNP from
   +5 V it would always be on. The HH trigger is the likely intended line, which agrees with MAME.
   (hihat.md 1)
3. **Hat EG C70 + R127 + C71.** MAME drops C71. The drawing looks deliberate to me: a ~2.4 ms
   two-pole attack and about half the peak. The HH trigger pulse width, which the firmware sets,
   decides the level. (hihat.md 2)
4. **R156 adds an EG-independent reference current.** About 18 % of the wave would remain with the
   EG at 0. MAME's sound path drops this. Is it real on a TR-707? (dac.md 1)
5. **Broken-print resistor from Q44's emitter to −B4** (p13 N 19). Its value is illegible. Is it
   TR-727 only? It would cancel item 4. (dac.md 2)
6. **RA3/RA4/RA5 (RKM7LW502).** The network inside (R-2R ladder or bussed) and the bit-to-pin
   order are not shown. MAME assumes linear R-2R with D7 as the MSB. (eg.md 3, cymbals.md 3)
7. **Ride D17 (Ge) and R73**, ride only: not modelled by MAME. (cymbals.md 2)
8. **D12 floor in the closed-hat decay**: not modelled by MAME. (hihat.md 3)
9. **Diode branches in the BD/SD/tom band-pass inputs**: amplitude-dependent and not modelled by
   MAME. (mix.md 5)
10. **R153 (MAME 2.2K) and the Q41/Q42 emitter resistors** are illegible. (dac.md 3-4)

### Reading uncertainties (no expected effect, or small)

11. BD discharge resistor: R96 (p12, JP text) against R59 (EN text, wrong) against R95 (MAME).
    Value 4.7M in all three. (eg.md 1)
12. MT EG cap: C52 or C57. C52 by elimination. (eg.md 2)
13. HH S/H JFET: Q35 (p4) against a box print that looks like Q38; BD/HH hold caps C85?/C86? are
    0.001µ?. (dac.md §4)
14. p15 inconsistencies: ADR8 printed twice (pin 13 is ADRB) and the GATE2-GATE5 pin numbers.
    (dac.md 5-6)
15. Clashing designators: Q30 base R109 against the phones R109; mute R118/R119 against the ±B3
    filter; C7 twice; C81 twice. (mix.md 3, power.md 2)
16. Two printed values (solid and broken) on C1, C5, C8, C45, C46, C78, C83 and C233-C236. Solid
    is taken as the TR-707 value. (mix.md 4, power.md)
17. VR301 tempo pot taper: MAME's comment says B, its code applies C. (control.md 1)
18. Ride clock gating through IC29d and both cymbals' stop flip-flops: only partly traced; MAME's
    B/2 timing is taken. (cymbals.md 4)
19. The L/R mix buses were not traced to IC206a/b; MAME's assignment is taken. (mix.md 2)
20. ROM pin-to-address order was not transcribed bit by bit; the dumps are assumed to be in
    logical order. (dac.md 8)
21. MAME's TR-707 ROM file names carry TR-727 part numbers (15179694-697). The notes give
    15179661-664. Cosmetic. (dac.md 7)
22. The tempo range of 38-250 comes from the OCR only. (service.md)

### Checked and in agreement with MAME

- XCK strapping B/B/D/D/D/C/B/B (p13 I 19-21).
- All IC40/IC41 channel assignments.
- Every TR-707 mixer value: BPFs, pan, faders, master.
- The EG caps and discharge resistors other than R58.
- The cymbal HPF and VCA values.
- The hat HPF, R120 4.7K, R123-R128.
- Accent through R79 100 Ω.
- The DAC data bit order (straight).
- R147 + R148 2.2K each and R156 12K.
