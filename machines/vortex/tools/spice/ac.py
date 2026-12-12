#!/usr/bin/env python3
"""Each linear analog stage of the model (core/analog.h, through vortexanalog) against the same stage
as an ngspice deck from sheet 1 (the right channel's designators), by AC analysis, 20 Hz to 20 kHz.

    ac.py [--vortexanalog PATH] [--keep DIR]

U34 is a single-pole op-amp at the TLC2272's 2.18 MHz gain-bandwidth (10^6 at DC): at a gain of 66
above the pre-emphasis it leaves 33 kHz of loop bandwidth. U32 is ideal (a gain of 10^6): the
MC34072's 4.5 MHz at a noise gain of about 3 is past 1 MHz. Prints, per stage, the largest
magnitude difference (dB) and phase difference (degrees) to 14 kHz (the codec's passband edge, 0.45
Fs) and to 18 kHz, and fails a stage past 0.05 dB / 1.5 degrees to 14 kHz or 0.25 dB / 3 degrees to
18 kHz.
"""
import argparse
import os
import subprocess
import sys
import tempfile

import numpy as np

HERE = os.path.dirname(os.path.abspath(__file__))
REPO = os.path.abspath(os.path.join(HERE, "../../../.."))

OPAMP = "E{n} {out} 0 {plus} {minus} 1e6"
# 10^6 at DC, its pole at 2.18 Hz: a gain-bandwidth of 2.18 MHz
OPAMP_GBW = """G{n} 0 x{n} {plus} {minus} 1
R{n} x{n} 0 1meg
C{n} x{n} 0 {c}
E{n} {out} 0 x{n} 0 1"""

DECKS = {
    # C74 into the INPUT pot's whole track (R86, 50K) to VREF_R; out at the top of the track (the
    # wiper's share is a gain the model applies after)
    "coupling": """
C74 in out 10u
R86 out 0 50k
""",
    # U34, non-inverting: R89 || C77 feedback, R84 || (R83 + C71) to VREF_R
    "preemphasis": f"""
R89 out m 7.87k
C77 out m 100p
R84 m 0 392
R83 m n 174
C71 n 0 0.1u
{OPAMP_GBW.format(n=1, out='out', plus='in', minus='m', c=1 / (2 * 3.141592653589793 * 1e6 * 2.18))}
""",
    "antialias": """
R88 in out 150
C58 out 0 0.01u
""",
    # the codec's output into R70, C50 || (C49 + R66), C52, R75 into U32's - input; R79 || C60
    "output": f"""
R70 in a 820
C50 a 0 0.01u
C49 a b 0.047u
R66 b 0 316
C52 a c 10u
R75 c m 4.22k
R79 m out 10k
C60 m out 560p
{OPAMP.format(n=1, out='out', plus=0, minus='m')}
""",
    # U32's output through R78, R69, C48 to the jack: R64 47K and C46 150p to ground, the jack open
    "outcoupling": """
R78 in d 510
R69 d e 110
C48 e out 10u
R64 out 0 47k
C46 out 0 150p
""",
}

CASES = ["coupling", "preemphasis", "antialias", "output", "outcoupling"]


def run_spice(block, work):
    out = os.path.join(work, f"{block}.txt")
    deck = f"""* {block}
Vin in 0 dc 0 ac 1
{DECKS[block]}
.control
ac dec 40 20 20000
wrdata {out} v(out)
.endc
.end
"""
    path = os.path.join(work, f"{block}.cir")
    with open(path, "w") as f:
        f.write(deck)
    r = subprocess.run(["ngspice", "-b", path], capture_output=True, text=True)
    if r.returncode != 0 or not os.path.exists(out):
        sys.exit(f"ngspice failed on {block}:\n{r.stdout}\n{r.stderr}")
    d = np.loadtxt(out)
    return d[:, 0], d[:, 1] + 1j * d[:, 2]


def run_model(tool, block, freqs):
    r = subprocess.run([tool, block], input="\n".join(f"{f:.9g}" for f in freqs), capture_output=True, text=True)
    if r.returncode != 0:
        sys.exit(f"vortexanalog failed on {block}: {r.stderr}")
    d = np.loadtxt(r.stdout.splitlines())
    return d[:, 1] + 1j * d[:, 2]


def main():
    ap = argparse.ArgumentParser()
    ap.add_argument("--vortexanalog", default=os.path.join(REPO, "build/vortex/vortexanalog"))
    ap.add_argument("--keep")
    args = ap.parse_args()
    work = args.keep or tempfile.mkdtemp(prefix="vortexac")
    os.makedirs(work, exist_ok=True)
    failed = 0
    print(f"{'stage':<14} {'to 14 kHz':>20} {'to 18 kHz':>20}")
    for block in CASES:
        f, spice = run_spice(block, work)
        ours = run_model(args.vortexanalog, block, f)
        db = 20 * np.log10(np.abs(ours) / np.abs(spice))
        ph = np.degrees(np.angle(ours / spice))
        lo, hi = f <= 14e3, f <= 18e3
        m1, p1 = np.max(np.abs(db[lo])), np.max(np.abs(ph[lo]))
        m2, p2 = np.max(np.abs(db[hi])), np.max(np.abs(ph[hi]))
        ok = m1 <= 0.05 and p1 <= 1.5 and m2 <= 0.25 and p2 <= 3
        failed += not ok
        print(f"{block:<14} {m1:8.4f} dB {p1:5.2f} deg {m2:8.4f} dB {p2:5.2f} deg  {'ok' if ok else 'FAIL'}")
    print("\nall passed" if not failed else f"\n{failed} FAILED")
    return 1 if failed else 0


if __name__ == "__main__":
    sys.exit(main())
