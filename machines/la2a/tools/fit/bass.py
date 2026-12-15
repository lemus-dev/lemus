#!/usr/bin/env python3
"""What a passage does to the gain, by how bass-heavy it is: the A/B scenes' renders (lemus-render),
the plugin against the real unit in 50 ms frames, split by the input's share of energy under 150 Hz.
For each scene: the 10 ms envelope error (dB rms, after a 100 Hz high-pass, frames over -45 dBFS, the
whole file's level difference out), then ours minus real (dB, the scene's median difference out) in
the bass-light quarter of the frames, the middle half, and the bass-heavy quarter (frames above the
input's 30th percentile of level). A side chain that hears bass too well shows as the bass-heavy
quarter under the bass-light one; a hit after a bass line then starts from too low a gain, which
onsets.py's median over hits (mostly kicks) doesn't see.

    bass.py RENDERS [--scenes DIR]

RENDERS holds <scene>-lemus.wav and <scene>-signaltrain.wav for each scene in DIR
(private/reference/scenes/signaltrain by default).
"""
import argparse
import glob
import json
import os

import numpy as np
import soundfile as sf
from scipy.signal import butter, sosfilt

HERE = os.path.dirname(os.path.abspath(__file__))


def mono(x):
    return x[:, 0] if x.ndim > 1 else x


def power(v, w):
    m = len(v) // w
    return (v[:m * w].reshape(m, w) ** 2).mean(1) + 1e-20


def main():
    ap = argparse.ArgumentParser()
    ap.add_argument("renders")
    ap.add_argument("--scenes", default=os.path.join(HERE, "../../private/reference/scenes/signaltrain"))
    a = ap.parse_args()
    print("scene                       envelopes   ours - real:  bass-light  middle  bass-heavy  (dB)")
    errors = []
    for path in sorted(glob.glob(os.path.join(a.scenes, "*.json"))):
        sc = json.load(open(path))
        name = sc["name"]
        ours, real = (os.path.join(a.renders, f"{name}-{k}.wav") for k in ("lemus", "signaltrain"))
        if not (os.path.exists(ours) and os.path.exists(real)):
            continue
        x, sr = sf.read(os.path.join(a.scenes, sc["input"]))
        u, _ = sf.read(ours)
        r, _ = sf.read(real)
        x, u, r = mono(x), mono(u), mono(r)
        n = min(len(x), len(u), len(r))
        x, u, r = x[:n], u[:n], r[:n]
        hp = butter(2, 100, "high", fs=sr, output="sos")
        e10 = int(0.010 * sr)
        fu, fr = (10 * np.log10(power(sosfilt(hp, v), e10)) for v in (u, r))
        ok = fr > -45
        d = fu[ok] - fr[ok]
        d -= np.median(d)
        env = float(np.sqrt(np.mean(d ** 2)))
        errors.append(env)
        w = int(0.050 * sr)
        lo = butter(4, 150, "low", fs=sr, output="sos")
        px = power(x, w)
        share = power(sosfilt(lo, x), w) / px
        g = 10 * np.log10(power(u, w)) - 10 * np.log10(power(r, w))
        g -= np.median(g)
        loud = 10 * np.log10(px) > np.percentile(10 * np.log10(px), 30)
        q1, q3 = np.quantile(share[loud], [0.25, 0.75])
        part = lambda m: np.median(g[loud & m])
        print(f"{name:28s} {env:6.2f}        {part(share <= q1):+10.1f} {part((share > q1) & (share < q3)):+7.1f} {part(share >= q3):+11.1f}")
    if errors:
        print(f"mean envelope error {np.mean(errors):.2f} dB rms over {len(errors)} scenes")


if __name__ == "__main__":
    main()
