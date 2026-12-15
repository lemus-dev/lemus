#!/usr/bin/env python3
"""Fits Koren's triode and pentode equations (core/circuit.h) to data-sheet points, one tube at a time.

    fit_tubes.py

Every point names its sheet (private/docs/datasheets/, sources.md). Plate currents are fitted in log
(a 50 uA point counts as much as a 10 mA one); transconductance and plate resistance where the sheet
gives them. The results go into core/netlists/models.cir by hand, with this script's output quoted.
"""
import numpy as np
from scipy.optimize import least_squares


def koren_triode(p, vp, vg):
    mu, ex, kg1, kp, kvb = p
    s = np.sqrt(kvb + vp * vp)
    a = kp * (1 / mu + vg / s)
    sp = np.maximum(a, 0) + np.log1p(np.exp(-np.abs(a)))
    e1 = vp / kp * sp
    return np.where(e1 > 0, 2 / kg1 * np.abs(e1) ** ex, 0.0)


def koren_pentode(p, vp, vg2, vg1):
    mu, ex, kg1, kg2, kp, kvb = p
    a = kp * (1 / mu + vg1 / vg2)
    sp = np.maximum(a, 0) + np.log1p(np.exp(-np.abs(a)))
    e1 = vg2 / kp * sp
    ip = np.where(e1 > 0, 2 / kg1 * np.abs(e1) ** ex, 0.0) * np.arctan(vp / kvb)
    b = vg1 + vg2 / mu
    ig2 = np.where(b > 0, np.abs(b) ** ex / kg2, 0.0)
    return ip, ig2


def fit_triode(name, points, small, x0, kvb_min=1.0):
    """points: (vp, vg, ip mA); small: (vp, vg, gm mA/V, rp kohm) at an operating point."""
    def res(lp):
        p = np.exp(lp)
        r = []
        for vp, vg, ip in points:
            r.append(np.log(koren_triode(p, vp, vg) * 1e3 + 1e-9) - np.log(ip))
        for vp, vg, gm, rp in small:
            h = 1e-3
            g = (koren_triode(p, vp, vg + h) - koren_triode(p, vp, vg - h)) / (2 * h) * 1e3
            d = (koren_triode(p, vp + h, vg) - koren_triode(p, vp - h, vg)) / (2 * h) * 1e3
            r.append(np.log(g / gm))
            r.append(np.log(1 / d / rp))
        return np.array(r)
    # KVB keeps sqrt(KVB + Vp^2) away from zero where the plate falls to the cathode (a cathode follower
    # slammed into its plate): a fit that drives it to zero makes Ip singular there, which Newton can't
    # cross (a hard overload of the output stage failed every sample)
    lo = np.full(5, -np.inf)
    lo[4] = np.log(kvb_min)
    sol = least_squares(res, np.maximum(np.log(x0), lo + 1e-9), bounds=(lo, np.full(5, np.inf)), max_nfev=20000)
    p = np.exp(sol.x)
    print(f"{name}: mu={p[0]:.4g} ex={p[1]:.4g} kg1={p[2]:.4g} kp={p[3]:.4g} kvb={p[4]:.4g}  (rms log error {np.sqrt(np.mean(sol.fun**2)):.3f})")
    for vp, vg, ip in points:
        print(f"   {vp:6.0f} V {vg:6.1f} V: {koren_triode(p, vp, vg) * 1e3:8.3f} mA  sheet {ip:.3f}")
    for vp, vg, gm, rp in small:
        h = 1e-3
        g = (koren_triode(p, vp, vg + h) - koren_triode(p, vp, vg - h)) / (2 * h) * 1e3
        d = (koren_triode(p, vp + h, vg) - koren_triode(p, vp - h, vg)) / (2 * h) * 1e3
        print(f"   {vp:6.0f} V {vg:6.1f} V: gm {g:.3f} mA/V (sheet {gm}), rp {1 / d:.1f} k (sheet {rp})")
    return p


# 12AX7A. Class A1 characteristics, the same in RCA (10-60), GE (ET-T3030 12-61), Tung-Sol, Sylvania and
# Philips: 100 V / -1 V: 0.5 mA, gm 1.25 mA/V, rp 80 k; 250 V / -2 V: 1.2 mA, 1.6 mA/V, 62.5 k. The
# curves sit about 0.5 V of bias away from these (tube-models.txt 1.1); real tubes measured by Cohen and
# Helie (AES 129, 2010, fit 1 on a new tube) lie near the table, so the table is the target. Plus one
# real 12AX7A measured by Tom Mitchell, the points in Koren's fitting files (private/docs/models/
# koren-tuparam-12AX7AMitch.m): Vp 100 250 200 300 300 360, Vg 0 0 -1.5 -1.5 -3 -3, Ip 1.94 6.52 .91 3.18
# .40 1.28 mA. The voltages printed on S-1014-1J are checks, not fit points (tools/service/check.py):
# its three 12AX7A sections disagree with each other by more than the sheet's spread (V3 draws less at
# -0.75 V than V1b at -1.1 V), so they are one unit's tubes.
p12ax7 = fit_triode("12AX7A",
                    [(100, -1, 0.5), (250, -2, 1.2),
                     (100, 0, 1.94), (250, 0, 6.52), (200, -1.5, 0.91), (300, -1.5, 3.18), (300, -3, 0.40), (360, -3, 1.28)],
                    [(100, -1, 1.25, 80), (250, -2, 1.6, 62.5)],
                    [100, 1.4, 1060, 600, 300])

# 12BH7A. GE ET-T985 (8-55) class A1: 250 V / -10.5 V: 11.5 mA, gm 3.1 mA/V, rp 5.3 k; 250 V / -14 V:
# 4.0 mA; 250 V / -23 V: 50 uA. Plus the average plate characteristics (page 3), read at 200 dpi around
# the LA-2A's operating region (100-115 V, -5.5 V, about 4 mA): Ec 0: 38 V 8.3 mA, 64 V 15.9 mA,
# 100 V 24.6 mA; Ec -5: 100 V 2.6 mA, 115 V 4.8 mA, 133 V 7.7 mA, 171 V 14.3 mA; Ec -10: 200 V 5.1 mA,
# 228 V 10.2 mA.
p12bh7 = fit_triode("12BH7A",
                    [(250, -10.5, 11.5), (250, -14, 4.0), (250, -23, 0.05),
                     (38, 0, 8.3), (64, 0, 15.9), (100, 0, 24.6),
                     (100, -5, 2.6), (115, -5, 4.8), (133, -5, 7.7), (171, -5, 14.3),
                     (200, -10, 5.1), (228, -10, 10.2)],
                    [(250, -10.5, 3.1, 5.3)],
                    [16.5, 1.4, 600, 300, 300], kvb_min=300)


# 6AQ5A. GE ET-T1288A (12-61). Pentode class A1: 250/250 V, -12.5 V: Ib 45 mA, Ic2 4.5 mA, gm 4.1 mA/V,
# rp 52 k; 180/180 V, -8.5 V: 29 mA, 3.0 mA, gm 3.7 mA/V, rp 58 k. Triode connection (screen to plate):
# 250 V / -12.5 V: 49.5 mA (plate + screen); 250 V / -37 V: 0.5 mA.
def fit_pentode():
    pent = [(250, 250, -12.5, 45, 4.5, 4.1, 52), (180, 180, -8.5, 29, 3.0, 3.7, 58)]
    tri = [(250, -12.5, 49.5), (250, -37, 0.5)]

    def res(lp):
        p = np.exp(lp)
        r = []
        h = 1e-3
        for vp, vs, vg, ib, ic2, gm, rp in pent:
            ip, ig2 = koren_pentode(p, vp, vs, vg)
            r.append(np.log(ip * 1e3 / ib))
            r.append(np.log(ig2 * 1e3 / ic2))
            g = (koren_pentode(p, vp, vs, vg + h)[0] - koren_pentode(p, vp, vs, vg - h)[0]) / (2 * h) * 1e3
            d = (koren_pentode(p, vp + h, vs, vg)[0] - koren_pentode(p, vp - h, vs, vg)[0]) / (2 * h) * 1e3
            r.append(np.log(g / gm))
            r.append(0.5 * np.log(1 / d / rp))
        for v, vg, i in tri:
            ip, ig2 = koren_pentode(p, v, v, vg)
            r.append(np.log((ip + ig2) * 1e3 / i))
        return np.array(r)
    sol = least_squares(res, np.log([9.5, 1.35, 1500, 5000, 40, 15]), method="lm", max_nfev=20000)
    p = np.exp(sol.x)
    print(f"6AQ5A: mu={p[0]:.4g} ex={p[1]:.4g} kg1={p[2]:.4g} kg2={p[3]:.4g} kp={p[4]:.4g} kvb={p[5]:.4g}  (rms log error {np.sqrt(np.mean(sol.fun**2)):.3f})")
    h = 1e-3
    for vp, vs, vg, ib, ic2, gm, rp in pent:
        ip, ig2 = koren_pentode(p, vp, vs, vg)
        g = (koren_pentode(p, vp, vs, vg + h)[0] - koren_pentode(p, vp, vs, vg - h)[0]) / (2 * h) * 1e3
        d = (koren_pentode(p, vp + h, vs, vg)[0] - koren_pentode(p, vp - h, vs, vg)[0]) / (2 * h) * 1e3
        print(f"   {vp}/{vs} V {vg} V: Ib {ip*1e3:.2f} mA (sheet {ib}), Ic2 {ig2*1e3:.2f} (sheet {ic2}), gm {g:.2f} (sheet {gm}), rp {1/d:.0f} k (sheet {rp})")
    for v, vg, i in tri:
        ip, ig2 = koren_pentode(p, v, v, vg)
        print(f"   triode {v} V {vg} V: {(ip+ig2)*1e3:.2f} mA (sheet {i})")
    return p


p6aq5 = fit_pentode()
