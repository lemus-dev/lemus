#!/usr/bin/env python3
"""PEAK REDUCTION's taper, measured from the real unit's recordings: for each of SignalTrain's Limit
recordings that reduces (PEAK REDUCTION 40-100), the rotation at which the model's static curve (the
median gain change in 100 ms windows against the input's level, after a 100 Hz high-pass, as static.py)
matches it best, from the model on a grid of rotations. Everything after the pot depends only on its
share times the input, so the matched rotation's share on the model's law is the real pot's share at
that setting. Then fits the three-film law (core/circuit.h, the j law with five values) to the shares
in dB and prints the netlist's .param line.

    knob.py T4FILE [--seconds 600] [--build DIR] [--threads 16] [--compress]

--compress: the Compress recordings, the model with the rear switch closed (R7 shorted); the law is
not refitted then, and the rotations show whether the side chain's drive differs between the modes.

The model's law is the netlist's (core/netlists/la2a.cir, px0..ps2), or T4FILE's net. lines.
"""
import argparse
import os
import re
import subprocess
from concurrent.futures import ThreadPoolExecutor

import numpy as np
from scipy.io import wavfile
from scipy.optimize import minimize
from scipy.signal import butter, sosfilt

from static import pair

HERE = os.path.dirname(os.path.abspath(__file__))
NET = os.path.join(HERE, "../../core/netlists/la2a.cir")
KEYS = ("px0", "pa1", "ps1", "pa2", "ps2")
SOS = butter(2, 100, "hp", fs=44100, output="sos")
BINS = np.arange(-50, -8, 2.0)
GRID = np.round(np.arange(0.30, 1.0001, 0.025), 3)


def frames(x, n=4410):
    x = sosfilt(SOS, np.asarray(x, float))
    m = len(x) // n
    return 10 * np.log10(np.mean(x[:m * n].reshape(m, n) ** 2, axis=1) + 1e-14)


def curve(ex, g):
    out = []
    for b in BINS:
        s = (ex >= b) & (ex < b + 2)
        out.append(np.median(g[s]) if s.sum() > 15 else np.nan)
    return np.array(out)


def share(t, x0, a1, s1, a2, s2):
    t = np.clip(t, 0, 1)
    return np.where(t <= x0, 0.0, np.where(t <= a1, s1 * (t - x0) / (a1 - x0),
                    np.where(t <= a2, s1 + (s2 - s1) * (t - a1) / (a2 - a1), s2 + (1 - s2) * (t - a2) / (1 - a2))))


def lag_of(ref, x, at=30, seconds=10):
    """The offset L with x[n + L] = ref[n] (SignalTrain's inputs for the two modes are the same 20
    minutes, some shifted by up to a fifth of a second)."""
    a = np.asarray(ref[44100 * at:44100 * (at + seconds)], float)
    b = np.asarray(x[44100 * at:44100 * (at + seconds)], float)
    cc = np.fft.irfft(np.fft.rfft(b, 2 * len(b)) * np.conj(np.fft.rfft(a, 2 * len(a))))
    lag = int(np.argmax(cc))
    return lag if lag < len(a) else lag - 2 * len(a)


def law(t4):
    v = {}
    for line in open(NET):
        if line.lower().startswith(".param"):
            for kv in line.split()[1:]:
                k, _, x = kv.partition("=")
                if k.lower() in KEYS:
                    v[k.lower()] = float(x)
    for line in open(t4):
        k, _, x = line.strip().partition("=")
        if k.startswith("net.") and k[4:] in KEYS:
            v[k[4:]] = float(x)
    return [v[k] for k in KEYS]


def main():
    ap = argparse.ArgumentParser()
    ap.add_argument("t4")
    ap.add_argument("--seconds", type=float, default=600)
    ap.add_argument("--build", default=os.path.join(HERE, "../../../../../build/la2a"))
    ap.add_argument("--threads", type=int, default=16)
    ap.add_argument("--compress", action="store_true")
    a = ap.parse_args()
    render = os.path.join(a.build, "la2arender")
    work = os.path.join(a.build, "la2a-knob")
    os.makedirs(work, exist_ok=True)
    n = int(a.seconds * 44100)
    _, x = wavfile.read(pair(100)[0], mmap=True)
    xin = os.path.join(work, f"in_{int(a.seconds)}.wav")
    if not os.path.exists(xin):
        wavfile.write(xin, 44100, np.asarray(x[:n], np.float32))
    ex = frames(x[:n])
    mode = 0 if a.compress else 1
    tag = re.sub(r"\W", "_", os.path.abspath(a.t4))[-60:] + ("_c" if a.compress else "")

    def gain(q):
        yo = os.path.join(work, f"{tag}_{q:.3f}.wav")
        if not os.path.exists(yo) or os.path.getmtime(yo) < max(os.path.getmtime(a.t4), os.path.getmtime(render)):
            subprocess.run([render, "wav", xin, yo, "--gain", "0.3193", "--peak", str(q), "--os", "1", "--t4", a.t4] + (["--compress"] if a.compress else []),
                           capture_output=True, check=True)
        _, y = wavfile.read(yo)
        ey = frames(y)
        return ey - ex[:len(ey)]

    with ThreadPoolExecutor(a.threads) as pool:
        G = list(pool.map(gain, [0.0] + list(GRID)))
    g0, G = G[0], G[1:]
    off = np.median(g0[ex[:len(g0)] > -50])
    model = [curve(ex[:len(g)], g - off) for g in G]
    _, t0 = wavfile.read(pair(0, mode)[1], mmap=True)
    et0 = frames(t0[:n])
    roff = np.median((et0 - ex[:len(et0)])[ex[:len(et0)] > -50])
    cur = law(a.t4)
    print("PEAK  rotation  share (dB)  rms at it   the law at PEAK (dB)")
    ps, dbs = [], []
    for p in range(40, 105, 5):
        ip, tp = pair(p, mode)
        _, xp = wavfile.read(ip, mmap=True)
        _, t = wavfile.read(tp, mmap=True)
        lag = lag_of(x, xp)  # its target, t[n + lag], goes with the reference input's x[n]
        t = np.concatenate([np.zeros(max(0, -lag), np.float32), np.asarray(t[max(0, lag):], np.float32)])
        et = frames(t[:n])
        L = min(len(et), len(ex))
        real = curve(ex[:L], et[:L] - ex[:L] - roff)
        errs = []
        for mc in model:
            ok = ~np.isnan(real) & ~np.isnan(mc) & ((real < -0.3) | (mc < -0.3))
            errs.append(np.sqrt(np.mean((real[ok] - mc[ok]) ** 2)) if ok.sum() > 3 else 99)
        errs = np.array(errs)
        i = int(np.argmin(errs))
        q = GRID[i]
        if 0 < i < len(GRID) - 1:
            e0, e1, e2 = errs[i - 1:i + 2]
            if e0 - 2 * e1 + e2 > 0:
                q += 0.5 * (e0 - e2) / (e0 - 2 * e1 + e2) * (GRID[1] - GRID[0])
        s = 20 * np.log10(share(q, *cur))
        print(f"{p:4d}  {q:8.3f}  {s:10.1f}  {errs[i]:9.2f}   {20 * np.log10(share(p / 100, *cur)):10.1f}")
        if p < 100:
            ps.append(p / 100)
            dbs.append(s)
    ps, dbs = np.array(ps), np.array(dbs)
    if a.compress:
        return

    def err(v):
        x0, a1, s1, a2, s2 = v
        if not (0 <= x0 < a1 < a2 < 1 and 0 < s1 < s2 < 1):
            return 99
        return np.sqrt(np.mean((20 * np.log10(np.maximum(share(ps, *v), 1e-6)) - dbs) ** 2))

    r = minimize(err, cur, method="Nelder-Mead", options={"maxiter": 20000, "xatol": 1e-6, "fatol": 1e-9})
    r = minimize(err, r.x, method="Nelder-Mead", options={"maxiter": 20000, "xatol": 1e-6, "fatol": 1e-9})
    print(f"the law now: {err(cur):.2f} dB rms; fitted: {r.fun:.2f} dB rms")
    print(".param " + " ".join(f"{k}={v:.4g}" for k, v in zip(KEYS, r.x)))


if __name__ == "__main__":
    main()
