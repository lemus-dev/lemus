#!/usr/bin/env python3
"""The trigger sweep through minimoogrender: the board from its warm reset with the settings as
doubles, which `minimoogcorners`' own trigger sweep (through the processor, from a power-on, float
settings) doesn't reach. Each contour's ATTACK through its rotation, its DECAY and SUSTAIN at 0,
against the other contour's DECAY, SUSTAIN and AMOUNT at a few settings, a key pressed early (while
the contours still settle from the reset) and held; both contours must fire: peak more than 0.5 V
above where they were (a fast attack), or still be rising at the end, 5 mV in its last 50 ms (a slow
one). A Newton solve that converges on a flip-flop's other state leaves a contour at rest: the key
is silent (docs/improvements.md, Done, 2026-11-24).

    triggers.py [--render PATH] [--rates 22050,24000,...] [--step 0.01] [--keys 0.05,0.07] [--jobs N]
"""
import argparse
import os
import re
import subprocess
import sys
import tempfile
from multiprocessing import Pool

import numpy as np
import scipy.io.wavfile as wavfile

HERE = os.path.dirname(os.path.abspath(__file__))
REPO = os.path.normpath(os.path.join(HERE, "../../../.."))
RENDER = os.path.join(REPO, "build/minimoog/minimoogrender")
OTHERS = [(0, 0, 0), (0.5, 0, 0), (0, 0, 0.5), (0.5, 0.5, 0.5)]  # the other's DECAY, SUSTAIN; AMOUNT


def full_scale():
    """HIGH OUTPUT's volts at 0 dBFS: Board::kVoltsFullScale, read from core/board.h."""
    with open(os.path.join(HERE, "..", "..", "core", "board.h")) as f:
        return float(re.search(r"kVoltsFullScale = ([0-9.]+);", f.read()).group(1))


FULL_SCALE = full_scale()  # minimoogrender's probes: volts / Board::kVoltsFullScale


def render(job, render_path):
    rate, which, attack, (decay, sustain, amount), key = job
    mine, other = ("l", "f") if which == "loudness" else ("f", "l")
    args = [render_path, "", "--rate", str(rate), "--seconds", f"{key + 0.15}", "--note", f"19,{key},{key + 0.15}",
            "--set", "on1=0", "--set", f"{mine}attack={attack}", "--set", f"{mine}decay=0", "--set", f"{mine}sustain=0",
            "--set", f"{other}decay={decay}", "--set", f"{other}sustain={sustain}", "--set", f"amount={amount}"]
    fired = []
    with tempfile.TemporaryDirectory() as tmp:
        args[1] = os.path.join(tmp, "out.wav")
        for probe in ("lout", "fout"):
            subprocess.run(args + ["--probe", probe], check=True, capture_output=True)
            _, x = wavfile.read(args[1])
            x = x.astype(np.float64) * FULL_SCALE
            k = int(key * rate)
            rise = x[k:].max() - x[k - 1]
            slope = x[-1] - x[-1 - int(0.05 * rate)]
            fired.append((rise > 0.5 or slope > 0.005, rise, slope))
    return job, fired


def main():
    ap = argparse.ArgumentParser(description=__doc__.split("\n\n")[0])
    ap.add_argument("--render", default=RENDER)
    ap.add_argument("--rates", default="22050,24000,32000,44100,48000,88200,96000")
    ap.add_argument("--step", type=float, default=0.01, help="ATTACK's step, a share of its rotation")
    ap.add_argument("--keys", default="0.05,0.07", help="seconds from the reset to the key")
    ap.add_argument("--jobs", type=int, default=max(1, (os.cpu_count() or 2) - 2))
    a = ap.parse_args()
    attacks = [round(v, 4) for v in np.arange(0, 1 + 1e-9, a.step)]
    jobs = [(int(r), w, at, o, float(k)) for r in a.rates.split(",") for w in ("loudness", "filter") for at in attacks
            for o in OTHERS for k in a.keys.split(",")]
    bad = []
    with Pool(a.jobs) as pool:
        for job, fired in pool.imap_unordered(lambda_render, [(j, a.render) for j in jobs], chunksize=4):
            if not all(f[0] for f in fired):
                bad.append((job, fired))
    for (rate, which, attack, (decay, sustain, amount), key), fired in sorted(bad):
        print(f"FAIL {rate} Hz, {which.upper()} ATTACK {attack}, the other's DECAY {decay} SUSTAIN {sustain}, AMOUNT {amount},"
              f" key at {key} s: loudness {'fired' if fired[0][0] else 'at rest'} ({fired[0][1]:.3f} V, {1000 * fired[0][2]:.1f} mV),"
              f" filter {'fired' if fired[1][0] else 'at rest'} ({fired[1][1]:.3f} V, {1000 * fired[1][2]:.1f} mV)")
    print(f"{len(jobs)} keys, {len(bad)} with a contour at rest")
    return 1 if bad else 0


def lambda_render(arg):
    return render(*arg)


if __name__ == "__main__":
    sys.exit(main())
