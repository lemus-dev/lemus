#!/usr/bin/env python3
"""Fit the XR-1071's unknown internal values to its data sheet curves.

The topology is the data sheet's (Figure 1, "System description"): the buffered input X; a
low-pass L = X/(1+s Rlp Clp) with Clp the external 0.47 uF on pin 9; a high-pass
H = X s Rhp Chp/(1+s Rhp Chp) with Chp the external 4.7 nF from All Pass (pin 8) to High Pass
(pin 10); the band-pass made as L + H - X; and an output summer (taken as an inverting stage whose
feedback is Rf internally, with the external 220 pF from Sum Node to the output across it) adding

    kL*L + kH*H - kX*X                 (the fixed bands: the "phase compensation")
    + g * H * sCv/(1 + s Rv Cv) * Rv'  (the VCA's high band through the external 47 nF, pin 11->14)
    + beta * L                          (the bass boost: G1/G2 through the 100k pot into Sum Node)

all through Zf = 1/(1 + s Rf Cf). The unknowns: Rlp, Rhp, Rf, Rv, kL, kH, kX, and per data sheet
curve its bass gain beta_i and VCA gain g_i.

Targets: Figure 3's five gain curves (dense, digitised by digitize_xr1071.py), Figure 2's phase
bundle (each model curve kept inside the bundle's edges), and the electrical-characteristics table
(A_LB1 0.5 dB, A_HB 0.7 dB, A_HBmax 9.7 dB, A_LB4 9.9 dB).

Writes the fit to private/docs/digitized/xr1071_fit.json and prints it.

    .venv/bin/python -I machines/bbe362/tools/research/fit_xr1071.py
"""
import csv
import json
import os

import numpy as np
from scipy.optimize import least_squares

HERE = os.path.dirname(os.path.abspath(__file__))
DIG = os.path.join(HERE, '..', '..', 'private', 'docs', 'digitized')

CLP = 0.47e-6   # pin 9 (data sheet Figure 7; 362 schematic C17)
CHP = 4.7e-9    # pins 8-10 (C15)
CV = 47e-9      # pin 11 -> 14 (C13)
CF = 220e-12    # pin 14 -> 15 (C11)


def load_gain():
    curves = []
    with open(os.path.join(DIG, 'xr1071_fig3_gain.csv')) as fh:
        r = csv.reader(fh)
        next(r)
        for row in r:
            f, n = float(row[0]), int(row[1])
            if n == 5 and 15 < f < 19000:
                curves.append([f] + [float(v) for v in row[4:9]])
    a = np.array(curves)
    return a[:, 0], a[:, 1:]          # top to bottom: max ... min


def load_phase():
    rows = []
    with open(os.path.join(DIG, 'xr1071_fig2_phase.csv')) as fh:
        r = csv.reader(fh)
        next(r)
        for row in r:
            f = float(row[0])
            if 20 < f < 21000:
                rows.append((f, float(row[2]), float(row[3])))
    a = np.array(rows)
    return a[:, 0], a[:, 1], a[:, 2]  # top edge (least lag), bottom edge (most lag)


def response(f, p, beta, g):
    Rlp, Rhp, Rf, Rv, kL, kH, kX = p
    s = 2j * np.pi * f
    L = 1 / (1 + s * Rlp * CLP)
    H = s * Rhp * CHP / (1 + s * Rhp * CHP)
    vca = g * H * (s * Rv * CV) / (1 + s * Rv * CV)
    zf = 1 / (1 + s * Rf * CF)
    return zf * (kL * L + kH * H - kX + vca + beta * L)


NAMES = ['Rlp', 'Rhp', 'Rf', 'Rv', 'kL', 'kH', 'kX']


def unpack(x):
    p = list(np.exp(x[:4])) + list(x[4:7])
    betas = x[7:12]
    gs = x[12:17]
    return p, betas, gs


def main():
    fg, G = load_gain()
    fp, ptop, pbot = load_phase()
    def resid(x):
        p, betas, gs = unpack(x)
        out = []
        for i in range(5):
            h = response(fg, p, betas[i], gs[i])
            out.append(20 * np.log10(abs(h)) - G[:, i])
        # Phase: every curve inside the bundle (unwrapped, 0 at low frequencies).
        for i in range(5):
            h = response(fp, p, betas[i], gs[i])
            ph = np.degrees(np.unwrap(np.angle(h)))
            ph -= 360 * np.round(ph[0] / 360)
            over = np.maximum(ph - ptop, 0) + np.maximum(pbot - ph, 0)
            out.append(0.05 * over)
        # The table's path gains: at 20 Hz with no boost and the VCA at minimum (0.5 dB); at
        # 10 kHz unboosted (0.7) and at maximum boost (9.7).
        h0 = response(np.array([20.0, 10000.0]), p, 0.0, 0.0)
        out.append(np.array([20 * np.log10(abs(h0[0])) - 0.5, 20 * np.log10(abs(h0[1])) - 0.7]))
        return np.concatenate(out)
    x0 = np.concatenate([np.log([4200.0, 4200.0, 20000.0, 20000.0]), [2.0, 2.0, 1.0],
                         [2.0, 1.4, 0.8, 0.3, 0.0], [2.0, 1.4, 0.9, 0.4, 0.0]])
    lo = np.concatenate([np.log([300.0, 300.0, 1000.0, 300.0]), [0, 0, 0], [0] * 5, [0] * 5])
    hi = np.concatenate([np.log([1e6, 1e6, 1e6, 1e6]), [10, 10, 10], [5] * 5, [6] * 5])
    sol = least_squares(resid, x0, bounds=(lo, hi), x_scale='jac')
    p, betas, gs = unpack(sol.x)
    r = resid(sol.x)
    ng = len(fg)
    gain_err = r[:5 * ng].reshape(5, ng)
    fit = {n: float(v) for n, v in zip(NAMES, p)}
    fit['betas_max_to_min'] = [float(b) for b in betas]
    fit['vca_gains_max_to_min'] = [float(g) for g in gs]
    fit['gain_rms_db_per_curve'] = [float(np.sqrt(np.mean(e ** 2))) for e in gain_err]
    fit['gain_max_abs_db_per_curve'] = [float(np.max(abs(e))) for e in gain_err]
    fit['corner_lp_hz'] = 1 / (2 * np.pi * p[0] * CLP)
    fit['corner_hp_hz'] = 1 / (2 * np.pi * p[1] * CHP)
    fit['pole_out_hz'] = 1 / (2 * np.pi * p[2] * CF)
    fit['vca_coupling_hz'] = 1 / (2 * np.pi * p[3] * CV)
    for f in (50, 500, 2500, 5000, 10000):
        h = response(np.array([float(f)]), p, 0, 0)[0]
        fit[f'min_gain_db_{f}'] = float(20 * np.log10(abs(h)))
    with open(os.path.join(DIG, 'xr1071_fit.json'), 'w') as fh:
        json.dump(fit, fh, indent=1)
    print(json.dumps(fit, indent=1))


if __name__ == '__main__':
    main()
