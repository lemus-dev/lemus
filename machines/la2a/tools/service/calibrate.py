#!/usr/bin/env python3
"""The factory trim: C4 (50-380 pF, across R22 in the overall feedback) sets the top of the response
(circuit.md); the manual's response is +-0.1 dB from 30 Hz to 15 kHz (page 2). Finds by bisection the
C4 that puts 15 kHz level with 1 kHz at the plugin's own rate (48 kHz, 2x), GAIN 50, no reduction,
and prints it for core/netlists/la2a.cir's .param c4.

    calibrate.py [--build DIR]
"""
import argparse
import os
import re
import subprocess

HERE = os.path.dirname(os.path.abspath(__file__))


def at15k(render, c4_pf):
    out = subprocess.run([render, "response", "--gain", "0.2855", "--peak", "0", "--dbfs", "-30", "--net", f"c4={c4_pf}p"],
                         capture_output=True, text=True).stdout
    m = re.search(r"15000 Hz\s+[-0-9.]+ dB\s+\(([-+0-9.]+) against", out)
    return float(m.group(1))


def main():
    ap = argparse.ArgumentParser()
    ap.add_argument("--build", default=os.path.join(HERE, "../../../../../build/la2a"))
    a = ap.parse_args()
    render = os.path.join(a.build, "la2arender")
    lo, hi = 50.0, 380.0
    for _ in range(12):
        mid = 0.5 * (lo + hi)
        if at15k(render, mid) < 0:
            lo = mid
        else:
            hi = mid
    c4 = round(0.5 * (lo + hi), 1)
    print(f"C4 = {c4} pF (15 kHz {at15k(render, c4):+.3f} dB against 1 kHz)")


if __name__ == "__main__":
    main()
