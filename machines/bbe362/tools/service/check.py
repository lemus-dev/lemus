#!/usr/bin/env python3
"""The 362's calibration procedure (its test points, -10 dBu in, docs/research.md "Calibration") and
the data sheet's noise figures, each run on the model through bbe362render. A check passes inside
the procedure's +-0.5 dB (the noise: +-1 dB of the data sheet's typical figure).

    check.py [--build DIR]
"""
import argparse
import os
import re
import subprocess
import sys

HERE = os.path.dirname(os.path.abspath(__file__))


def main():
    ap = argparse.ArgumentParser()
    ap.add_argument("--build", default=os.path.join(HERE, "../../../../../build/bbe362"))
    a = ap.parse_args()
    render = os.path.join(a.build, "bbe362render")
    results = []

    def run(*args):
        r = subprocess.run([render, *args], capture_output=True, text=True)
        return r.stdout + r.stderr

    def check(name, value, target, tol, unit):
        ok = abs(value - target) <= tol
        results.append(ok)
        print(f"{'ok  ' if ok else 'FAIL'}  {name}: {value:.2f} {unit} (procedure {target:+.1f}, +-{tol})")

    def level(hz, *controls):
        out = run("sine", str(hz), "-10", "3", "--nohiss", "--every", "1", *controls)
        rows = [l.split() for l in out.splitlines() if re.match(r"\s*\d+\.\d+\s", l)]
        return float(rows[-1][1])

    check("5 kHz, PROCESS MIN, LO CONTOUR MIN", level(5000, "--process", "0", "--lo", "0"), -10.5, 0.5, "dBu")
    check("5 kHz, PROCESS MAX, LO CONTOUR MIN", level(5000, "--process", "1", "--lo", "0"), -2.0, 0.5, "dBu")
    check("50 Hz, LO CONTOUR MIN, PROCESS MIN", level(50, "--lo", "0", "--process", "0"), -10.0, 0.5, "dBu")
    check("50 Hz, LO CONTOUR MAX, PROCESS MIN", level(50, "--lo", "1", "--process", "0"), -1.5, 0.5, "dBu")
    check("500 Hz, both MAX", level(500, "--lo", "1", "--process", "1"), -11.0, 0.5, "dBu")
    check("500 Hz, FUNCTION out", level(500, "--lo", "1", "--process", "1", "--out"), -10.5, 0.5, "dBu")

    def noise(*controls):
        m = re.search(r"IEC-A (-?\d+\.\d+) dBV", run("noise", *controls))
        return float(m.group(1))

    check("noise, LO CONTOUR MIN (IEC-A)", noise("--lo", "0"), -95.0, 1.0, "dBV")
    check("noise, LO CONTOUR MAX (IEC-A)", noise("--lo", "1"), -93.0, 1.0, "dBV")
    check("noise, FUNCTION out (IEC-A)", noise("--out"), -113.0, 1.0, "dBV")

    print(f"\n{sum(results)}/{len(results)} checks pass")
    return 0 if all(results) else 1


if __name__ == "__main__":
    sys.exit(main())
