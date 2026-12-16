# Power supply (p12 A-C 1-6, filters p13 O-R 18-22, p9 Volume board)

The unit takes 12 V DC (2.4 W, p0) and makes two regulated rails:

- **+5 V**, from a 7805
- **−10 V**, from a transformer DC-DC converter clocked by the gate array

p12 B 5 has the legend: an up arrow is +5 V and a down arrow is −10 V. The analogue sub-rails
±B1-±B5 are these two rails, filtered by RC.

**Sources**: p12, p13 (grid in eg.md); p9; p0 (specifications).

## Input and +5 V (p12 A 1-5)

```
J1  DC IN 12V (switched jack)
R49   j1 s1   2.2 (marked like a fusible part; "FRN"?)
SW1   s1 s2   POWER switch
L1    s2 s3   line filter in a dashed box (marking like "FL0816..."), C98 0.1µ in, C99 0.1µ out
D1    s3 vin  series diode (marking like "S5500G"; type unclear)
C1    vin 0   electrolytic (two values printed: 470µ/16 solid, 100µ/25 broken)
C2?   vin 0   0.1µ   (labelled C7 in the scan, which clashes with the converter's C7)
IC1   7805    IN=vin OUT=+5V COM=0
C3    +5V 0   0.1µ
C5    +5V 0   electrolytic (220µ/6.3 solid, 100µ/16 broken)
```

- **Production change** (p12 A-B 3): from serial 520400 on, L1, C98 and C99 are left out.
- **Memory backup** (p12 B-C 4-5): BU = +5 V through D10, or two 1.5 V UM-3 cells through D9.

## −10 V DC-DC converter (p12 B-C 1-4)

```
* drive: IC30 output A (100 kHz), grid I-20 "to IC30A"
C7   drv  0       0.001µ
R2   drv  bq1     4.7K
Q1   NPN  base=bq1, emitter -> Q2 base, collector = T1 primary
R1   Q2b  0       1K
Q2   NPN  emitter 0, collector = T1 primary (Q1/Q2 as a Darlington)
T1   transformer (marking like "S097744"), primary from the s3/vin side, secondary 2-1
D2   1S133   rectifier into C8
C8   -10V 0   47µ/16 (solid), 100µ/16 (broken)
D3   zener (marking like "RD12EB1") and D18 in series from -10V back to the drive node: regulation
```

The drive comes from the gate array's A output, so the −10 V rail ripples at 100 kHz and its
harmonics. That is far above audio, but it is a correlated clock.

## Sub-rails (p13 O-R 18-22 and p9)

| Rail | From | Series R | Cap | Feeds |
|---|---|---|---|---|
| +B1 | +5 V | R117 100 | C78 47µ/16 (100µ/16 broken) | S/H JFET drains Q33-Q40 |
| −B1 | −10 V | R135 100 | C81 470µ/16? | S/H source resistors |
| +B2 | +5 V | R131 22 | C66? 47µ/16 | IC38, IC39 (EG buffers) |
| −B2 | −10 V | R130 100 | C67 47µ/16 | IC38, IC39 |
| +B3 | +5 V | R115? 100 (reads R115/R118) | C74 47µ/16 | IC42 (hat VCA) |
| −B3 | −10 V | R116 100 | C73 47µ/16 | IC42 |
| +B4 | +5 V | R14? 22 | C95 220µ/10 | IC37 (DAC), Q41-Q44 |
| −B4 | −10 V | R149 100 | C83 47µ/16 (100µ/16 broken) | IC37, Q42, R152 |
| ±B5 | Volume board | R251 / R252 100 | C233 / C234 47µ/16 | IC201-IC206 (mix.md) |

## Flags

1. **The analogue section runs on +5 V / −10 V.** There is no ±15 V. MAME's VCC = 5 V is
   consistent with this. A TL06x on these rails swings roughly +3.5 V / −8.5 V (an estimate from
   typical headroom, not measured). That asymmetry matters for any overdrive modelling in the
   op-amp stages.
2. **Clashing designators.** C7 (near IC1 and in the converter), R118/R119 (the mute against the
   ±B3 filter) and C81 (−B1 against IC41's VEE) each read twice. At least one of each pair is
   misread. The values are not affected.
3. **Unclear part types.** L1, D1, T1 and D3's types are only partly legible.
