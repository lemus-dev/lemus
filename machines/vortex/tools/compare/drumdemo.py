#!/usr/bin/env python3
"""The drum demo (YouTube yjO6z8lzD8A: a Kawai R-50e through a Vortex, each preset for about 8 s,
read off the display in the video) against the model, per preset: its echo taps, then its level.

    drumdemo.py [--vortexrender PATH] [--keep DIR]

1. Echo taps. The power cepstrum of each segment (64K frames, both channels, averaged) shows a
   fixed delay as a peak at its time whatever the input; peaks from 25 to 900 ms are listed, the
   drum pattern's step (185.3 ms) and its multiples masked. The model's are from a drum loop on the
   same step, both banks; a segment's bank is the one whose taps from 35 ms up it shares (to 0.2
   ms; shorter ones are the drums' own pitch periods as much as echoes). Peaks the demo shows in
   most segments (122.8, 494.3, 871.0 ms) are its drum pattern's. Modulated
   delays (chorus, choir) move with their LFO and don't give stable peaks.
2. Level re preset 1, on the segments whose bank the taps settle: the loop's spectrum first matched
   to the demo's (third-octave bands, two passes through the model), so the gap is the effect's.
   Confounds left: the recorder's gain control (a Zoom Q4, unknown) and the drum pattern itself.
"""
import argparse
import os
import subprocess
import sys
import tempfile
from concurrent.futures import ThreadPoolExecutor

import numpy as np
import soundfile as sf

HERE = os.path.dirname(os.path.abspath(__file__))
MACHINE = os.path.abspath(os.path.join(HERE, "../.."))
REPO = os.path.abspath(os.path.join(MACHINE, "../.."))
ROM = os.path.join(REPO, "../private/roms/vortex/vortex_u5_v1.1.bin")
REC = os.path.join(MACHINE, "private/reference/recordings/yt-yjO6z8lzD8A/yjO6z8lzD8A.wav")
# the display's reading (the video's frames once a second), a second clear of each change
SEGMENTS = {1: (2, 8), 2: (10, 16), 3: (18, 23), 4: (25, 31), 5: (33, 40), 6: (42, 46), 7: (48, 53), 8: (55, 58),
            9: (61, 67), 10: (70, 74), 11: (76, 81), 12: (83, 86), 13: (88, 93), 14: (95, 101), 15: (103, 111),
            16: (113, 119)}
SR = 48000
STEP = 0.1853  # the demo's drum step (s)
N = 65536


def loop():
    """Kick, snare and hats on the demo's step, 8 s, fresh noise each hit."""
    n = int(8.0 * SR)
    y = np.zeros(n)
    rng = np.random.default_rng(1)
    t = np.arange(int(0.15 * SR)) / SR
    kick = np.sin(2 * np.pi * np.cumsum(50 + 70 * np.exp(-t / 0.03)) / SR) * np.exp(-t / 0.06)
    ts = np.arange(int(0.12 * SR)) / SR
    th = np.arange(int(0.03 * SR)) / SR
    k = 0
    while k * STEP < 7.8:
        i = int(round(k * STEP * SR))
        parts = [np.diff(np.r_[0, rng.standard_normal(len(th))]) * np.exp(-th / 0.008) * 0.3]
        if k % 4 == 0:
            parts.append(kick)
        if k % 4 == 2:
            parts.append((0.6 * rng.standard_normal(len(ts)) + 0.4 * np.sin(2 * np.pi * 200 * ts)) * np.exp(-ts / 0.04))
        for p in parts:
            y[i:i + len(p)] += p[:n - i]
        k += 1
    return y / np.abs(y).max() * 10 ** (-8 / 20)


def cepstrum(a):
    acc, cnt, w = np.zeros(N), 0, np.hanning(N)
    for ch in range(2):
        for i in range(0, len(a) - N + 1, N // 8):
            acc += np.fft.irfft(np.log(np.abs(np.fft.rfft(a[i:i + N, ch] * w)) ** 2 + 1e-12))
            cnt += 1
    return acc / max(cnt, 1)


def taps(c, lo=0.025, hi=0.9, k=6):
    q = np.arange(N) / SR
    m = (q > lo) & (q < hi)
    for j in range(1, 10):
        m &= np.abs(q - j * STEP) > 0.004
    idx = np.where(m)[0]
    v = c[idx]
    sd = np.std(v)
    loc = [i for i in range(1, len(v) - 1) if v[i] > v[i - 1] and v[i] > v[i + 1] and v[i] > 4.5 * sd]
    loc = sorted(loc, key=lambda i: -v[i])[:k]
    return sorted(round(float(q[idx[i]]) * 1000, 1) for i in loc)


def bands(a):
    f = np.fft.rfftfreq(16384, 1 / SR)
    m = a.mean(axis=1)
    P = sum(np.abs(np.fft.rfft(m[i:i + 16384] * np.hanning(16384))) ** 2 for i in range(0, len(m) - 16384, 8192))
    edges = 25 * 2 ** (np.arange(0, 30) / 3)
    return edges, np.array([P[(f >= lo) & (f < lo * 2 ** (1 / 3))].mean() for lo in edges])


def level(a):
    return 20 * np.log10(np.sqrt(np.mean(a ** 2)))


def main():
    ap = argparse.ArgumentParser()
    ap.add_argument("--vortexrender", default=os.path.join(REPO, "build/vortex/vortexrender"))
    ap.add_argument("--keep")
    args = ap.parse_args()
    if not os.path.exists(REC):
        sys.exit(f"no recording at {REC}")
    work = args.keep or tempfile.mkdtemp(prefix="vortexdrums")
    os.makedirs(work, exist_ok=True)

    def render(src, p, bank):
        out = os.path.join(work, f"{os.path.basename(src)[:-4]}-{p}{bank}.wav")
        cmd = [args.vortexrender, ROM, src, out, "--preset", str(p), "--tail", "0.5"] + (["--b"] if bank == "b" else [])
        subprocess.run(cmd, check=True, capture_output=True)
        return sf.read(out)[0][SR:8 * SR]

    def write(name, y):
        path = os.path.join(work, name)
        sf.write(path, np.stack([y, y], 1).astype(np.float32), SR, subtype="FLOAT")
        return path

    x, sr = sf.read(REC)
    real = {p: x[int(a * sr):int(b * sr)] for p, (a, b) in SEGMENTS.items()}
    src = write("loop.wav", loop())
    jobs = [(p, b) for p in range(1, 17) for b in "ab"]
    with ThreadPoolExecutor(max_workers=os.cpu_count()) as ex:
        model = dict(zip(jobs, ex.map(lambda j: render(src, *j), jobs)))

    print("1. Echo taps (ms)")
    bank = {}
    for p in range(1, 17):
        r = taps(cepstrum(real[p]))
        ta, tb = taps(cepstrum(model[(p, "a")])), taps(cepstrum(model[(p, "b")]))
        # taps under 35 ms are the drums' own pitch periods as much as echoes: they don't settle a bank
        shared = {b: [t for t in r if t >= 35 and any(abs(t - u) <= 0.2 for u in tt)] for b, tt in (("a", ta), ("b", tb))}
        if shared["a"] or shared["b"]:
            bank[p] = "a" if len(shared["a"]) >= len(shared["b"]) else "b"
        verdict = f"{bank[p].upper()}: shares {', '.join(map(str, shared[bank[p]]))}" if p in bank else "no shared tap"
        print(f"  {p:2d}  real {r}\n      A {ta}\n      B {tb}\n      {verdict}")

    print("\n2. Level re preset 1, the loop's spectrum matched to the demo's")
    if 1 not in bank:
        sys.exit("preset 1's bank unsettled")
    settled = sorted(bank)
    edges, R = bands(np.concatenate([real[p] for p in settled]))
    y = loop()
    for it in range(3):
        path = write(f"eq{it}.wav", y)
        with ThreadPoolExecutor(max_workers=os.cpu_count()) as ex:
            outs = dict(zip(settled, ex.map(lambda p: render(path, p, bank[p]), settled)))
        M = bands(np.concatenate([outs[p] for p in settled]))[1]
        ratio = np.sqrt(R / R.sum() / (M / M.sum()))
        if it == 2:
            break
        f = np.fft.rfftfreq(len(y), 1 / SR)
        g = np.interp(np.log(np.maximum(f, 1)), np.log(edges * 2 ** (1 / 6)), ratio)
        y = np.fft.irfft(np.fft.rfft(y) * g, len(y))
        y = y / np.abs(y).max() * 10 ** (-8 / 20)
    print(f"  the loop's bands against the demo's: {20 * np.log10(ratio.min()):+.1f} to {20 * np.log10(ratio.max()):+.1f} dB")
    r0, m0 = level(real[1]), level(outs[1])
    diffs = {p: (level(outs[p]) - m0) - (level(real[p]) - r0) for p in settled if p != 1}
    for p, d in diffs.items():
        print(f"  {p:2d}{bank[p].upper()}  real {level(real[p]) - r0:+5.1f}  model {level(outs[p]) - m0:+5.1f}  diff {d:+5.1f} dB")
    a = np.abs(list(diffs.values()))
    print(f"  mean {a.mean():.1f} dB, worst {a.max():.1f} dB")
    return 0


if __name__ == "__main__":
    sys.exit(main())
