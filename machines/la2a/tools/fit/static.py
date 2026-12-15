#!/usr/bin/env python3
"""The static curve, model against the real unit: the median gain change in 100 ms windows (after a
100 Hz high-pass) against the input's level, over the first minutes of SignalTrain's stimulus, at
any PEAK REDUCTION SignalTrain recorded (Limit: 0-100 in steps of 5). The gain change is against each one's own quiet windows (under
-45 dBFS). Prints both curves and the rms difference over the bins with data.

    static.py T4FILE [--seconds 300] [--peaks 65,100] [--build DIR]
"""
import argparse
import os
import re
import subprocess
import tempfile
from concurrent.futures import ThreadPoolExecutor

import numpy as np
from scipy.io import wavfile
from scipy.signal import butter, sosfilt

HERE = os.path.dirname(os.path.abspath(__file__))
DATA = os.path.join(HERE, "../../private/reference/signaltrain/extracted/SignalTrain_LA2A_Dataset_1.1")


def pair(pk, mode=1):
    """The input and the recording at PEAK REDUCTION pk (mode 1 Limit, 0 Compress), from whichever of
    Train, Val, Test has it."""
    for d in ("Train", "Val", "Test"):
        for f in sorted(os.listdir(os.path.join(DATA, d))):
            m = re.match(r"target_(\d+)_LA2A_3c__%d__(\d+)\.wav" % mode, f)
            if m and int(m.group(2)) == pk:
                n = m.group(1)
                for e in ("Train", "Val", "Test"):
                    i = os.path.join(DATA, e, f"input_{n}_.wav")
                    if os.path.exists(i):
                        return i, os.path.join(DATA, d, f)
    raise SystemExit(f"no mode {mode} recording at PEAK REDUCTION {pk}")
SOS = butter(2, 100, "hp", fs=44100, output="sos")
BINS = np.arange(-50, -10, 2)


def frames(x, n=4410):
    x = sosfilt(SOS, np.asarray(x, float))
    m = len(x) // n
    return 10 * np.log10(np.mean(x[:m * n].reshape(m, n) ** 2, axis=1) + 1e-14)


def curve(ex, g):
    g = g - np.median(g[ex < -45])
    out = []
    for b in BINS:
        sel = (ex >= b) & (ex < b + 2)
        out.append(np.median(g[sel]) if sel.sum() > 20 else np.nan)
    return np.array(out)


def main():
    ap = argparse.ArgumentParser()
    ap.add_argument("t4")
    ap.add_argument("--seconds", type=float, default=300)
    ap.add_argument("--peaks", default="65,100")
    ap.add_argument("--build", default=os.path.join(HERE, "../../../../../build/la2a"))
    a = ap.parse_args()
    render = os.path.join(a.build, "la2arender")
    work = tempfile.mkdtemp(prefix="la2astatic")
    n = int(a.seconds * 44100)
    peaks = [int(p) for p in a.peaks.split(",")]
    gain = "0.3193"

    def one(pk):
        ip, tp = pair(pk)
        _, x = wavfile.read(ip, mmap=True)
        _, t = wavfile.read(tp, mmap=True)
        xin = os.path.join(work, f"in{pk}.wav")
        yout = os.path.join(work, f"out{pk}.wav")
        wavfile.write(xin, 44100, np.asarray(x[:n], np.float32))
        subprocess.run([render, "wav", xin, yout, "--gain", gain, "--peak", str(pk / 100), "--os", "1", "--t4", a.t4], capture_output=True)
        _, y = wavfile.read(yout)
        ex, et, ey = frames(x[:n]), frames(t[:n]), frames(y)
        L = min(len(ex), len(et), len(ey))
        return pk, curve(ex[:L], et[:L] - ex[:L]), curve(ex[:L], ey[:L] - ex[:L])

    with ThreadPoolExecutor(len(peaks)) as pool:
        res = list(pool.map(one, peaks))
    total = []
    for pk, real, model in res:
        ok = ~np.isnan(real) & ~np.isnan(model)
        d = np.sqrt(np.mean((real[ok] - model[ok]) ** 2))
        total.append(d)
        print(f"PEAK REDUCTION {pk}: rms difference {d:.2f} dB")
        print("   in dBFS " + " ".join(f"{b + 1:5.0f}" for b in BINS))
        print("   real    " + " ".join(f"{v:5.1f}" for v in real))
        print("   model   " + " ".join(f"{v:5.1f}" for v in model))
    print(f"overall {np.sqrt(np.mean(np.square(total))):.2f} dB")


if __name__ == "__main__":
    main()
