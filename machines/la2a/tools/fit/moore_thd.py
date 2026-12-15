#!/usr/bin/env python3
"""The photocell's own distortion against Moore 2025's Table 2: +4 dBu in, PEAK REDUCTION set for
6 dB of gain reduction, the 2nd and 3rd harmonics in dBc at 63 Hz-1 kHz. Units 2, 4 and 6 are the
vintage Teletronix ones (1, 3, 5 UA reissues). Fits la2a.cir's wcubic (the cell's 1 + a V^2) for unit
4's 3rd harmonic at 1 kHz, the middle of the three Teletronix, and prints the table against all six.

    moore_thd.py [--build DIR] [--wcubic A] [--t4 FILE] [--freqs 63,1000]
    (with --wcubic: no fit, just the table; --t4: the cell's constants, as la2arender takes them)
"""
import argparse
import os
import subprocess
import tempfile

import numpy as np
from scipy.io import wavfile

HERE = os.path.dirname(os.path.abspath(__file__))
FREQS = [63, 125, 250, 500, 1000]
# Moore 2025, Table 2: (2nd, 3rd) in dBc
MOORE = {
    "LA-2A1": [(-47.25, -31.68), (-50.22, -32.24), (-50.86, -32.50), (-51.51, -32.53), (-51.47, -32.46)],
    "LA-2A3": [(-59.44, -32.07), (-71.05, -33.72), (-67.54, -35.16), (-72.09, -34.60), (-74.82, -33.83)],
    "LA-2A5": [(-71.29, -33.95), (-65.40, -35.06), (-64.04, -34.98), (-64.01, -34.09), (-64.15, -33.22)],
    "LA-2A2": [(-63.59, -30.63), (-66.20, -29.84), (-69.14, -29.23), (-76.03, -28.59), (-71.79, -27.89)],
    "LA-2A4": [(-81.24, -61.86), (-56.67, -37.48), (-57.32, -37.53), (-58.00, -37.45), (-57.98, -37.42)],
    "LA-2A6": [(-55.42, -39.61), (-67.42, -41.84), (-61.97, -42.65), (-58.19, -41.79), (-56.79, -40.77)],
}
TARGET_UNIT, TARGET_H3 = "LA-2A4", -37.42
DBFS = 4 - 18  # +4 dBu, a sine's peak at 0 dBFS = +18 dBu
SECONDS = 3.0


T4 = []


def render(build, hz, peak, wcubic, tmp):
    out = os.path.join(tmp, "thd.wav")
    subprocess.run([os.path.join(build, "la2arender"), "sine", str(hz), str(DBFS), str(SECONDS), "--gain", "0.2855",
                    "--peak", f"{peak:.5f}", "--net", f"wcubic={wcubic}", "--out", out, "--every", str(SECONDS)] + T4,
                   check=True, capture_output=True)
    rate, y = wavfile.read(out)
    y = y.astype(float)
    # the last second, a whole number of cycles, Hann-windowed
    n = int(rate * 1.0)
    seg = y[-n:] * np.hanning(n)
    spec = np.abs(np.fft.rfft(seg))
    f = np.fft.rfftfreq(n, 1 / rate)

    def amp(fr):
        i = int(round(fr / (f[1] - f[0])))
        return np.sqrt(np.sum(spec[max(i - 3, 0):i + 4] ** 2))

    a1 = amp(hz)
    h = [20 * np.log10(amp(k * hz) / a1 + 1e-12) for k in range(2, 7)]
    thd = 100 * np.sqrt(sum(10 ** (x / 10) for x in h))
    level = 20 * np.log10(np.sqrt(np.mean(y[-n:] ** 2)) + 1e-12)
    return level, h[0], h[1], thd


def peak_for_6db(build, hz, wcubic, tmp):
    ref = render(build, hz, 0.0, wcubic, tmp)[0]
    lo, hi = 0.1, 0.95
    for _ in range(9):
        mid = 0.5 * (lo + hi)
        if ref - render(build, hz, mid, wcubic, tmp)[0] < 6:
            lo = mid
        else:
            hi = mid
    return 0.5 * (lo + hi), ref


def h3_at(build, hz, wcubic, tmp):
    pk, _ = peak_for_6db(build, hz, wcubic, tmp)
    return render(build, hz, pk, wcubic, tmp), pk


def main():
    ap = argparse.ArgumentParser()
    ap.add_argument("--build", default=os.path.join(HERE, "../../../../../build/la2a"))
    ap.add_argument("--wcubic", type=float)
    ap.add_argument("--t4")
    ap.add_argument("--freqs", default=",".join(map(str, FREQS)))
    a = ap.parse_args()
    if a.t4:
        T4.extend(["--t4", a.t4])
    freqs = [int(x) for x in a.freqs.split(",")]
    with tempfile.TemporaryDirectory() as tmp:
        if a.wcubic is None:
            # H3 grows as wcubic: bisect on its log
            lo, hi = np.log(1e-4), np.log(0.2)
            for _ in range(10):
                mid = 0.5 * (lo + hi)
                (_, _, h3, _), _ = h3_at(a.build, 1000, np.exp(mid), tmp)
                if h3 < TARGET_H3:
                    lo = mid
                else:
                    hi = mid
            w = float(f"{np.exp(0.5 * (lo + hi)):.4g}")
            print(f"wcubic = {w} ({TARGET_UNIT}'s 3rd harmonic at 1 kHz, {TARGET_H3} dBc)")
        else:
            w = a.wcubic
        print(f"{'Hz':>6} {'PR':>6} {'2nd':>8} {'3rd':>8} {'THD %':>7}   " + "   ".join(f"{u} 2nd/3rd/THD" for u in MOORE))
        for hz in freqs:
            k = FREQS.index(hz)
            (level, h2, h3, thd), pk = h3_at(a.build, hz, w, tmp)
            ref = "   ".join(
                f"{MOORE[u][k][0]:7.1f} {MOORE[u][k][1]:6.1f} {100 * np.sqrt(10 ** (MOORE[u][k][0] / 10) + 10 ** (MOORE[u][k][1] / 10)):5.2f}"
                for u in MOORE)
            print(f"{hz:6d} {100 * pk:6.1f} {h2:8.1f} {h3:8.1f} {thd:7.2f}   {ref}")


if __name__ == "__main__":
    main()
