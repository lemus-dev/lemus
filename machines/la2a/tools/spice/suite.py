#!/usr/bin/env python3
"""Every LA-2A netlist against ngspice (compare_circuit.py): the solver's own devices on small cases
(a 12AX7A stage, a gyrator inductor), then the whole unit with a tone burst at three settings and the
photocell at three conductances, at 384 kHz: the netlist against ngspice, not the step size (at the
plugin's 96 kHz a 5 kHz burst into full PEAK REDUCTION is off by 2.4 % of its range, falling 4 times
for each doubling: docs/improvements.md). Fails if any output's largest difference passes 1 % of its
range.

    suite.py [--circuitrun PATH]
"""
import math
import os
import re
import subprocess
import sys

HERE = os.path.dirname(os.path.abspath(__file__))
PY = sys.executable
LIMIT = 1.0  # % of the output's range


def burst(hz, amp, seconds, rate=384000, start=0.002):
    pts = ["0,0"]
    for k in range(1, int(seconds * rate)):
        t = k / rate
        v = 0 if t < start else amp * math.sin(2 * math.pi * hz * (t - start))
        if k % 4 == 0:
            pts.append(f"{t:.7f},{v:.6f}")
    return ",".join(pts)


CASES = [
    ("12AX7A stage", "cases/triode_stage.cir", ["--rate", "96000", "--input", "in=0,0,0.002,0,0.0021,2,0.01,2,0.0101,-2,0.02,-2"]),
    ("gyrator inductor", "cases/gyrator_l.cir", ["--rate", "96000", "--input", "in=0,0,0.001,0,0.00101,1,0.02,1"]),
]
for gain, peak, g, hz, amp in [(0.5, 0.6, 30, 1000, 0.5), (1.0, 0.0, 0.05, 100, 0.2), (0.3, 1.0, 600, 5000, 1.5)]:
    CASES.append((f"LA-2A gain {gain} peak {peak} cell {g} uS, {hz} Hz", "../../core/netlists/la2a.cir",
                  ["--rate", "384000", "--control", f"gain={gain}", "--control", f"peak={peak}", "--input", f"g=0,{g}", "--input", "raw=0,341", "--input", f"in={burst(hz, amp, 0.02)}"]))


def main():
    bad = 0
    for name, net, args in CASES:
        r = subprocess.run([PY, os.path.join(HERE, "compare_circuit.py"), os.path.join(HERE, net), "--seconds", "0.02", *args,
                            *sys.argv[1:]], capture_output=True, text=True)
        worst = 0.0
        for line in r.stdout.splitlines():
            m = re.search(r"\(\s*([0-9.]+) %\)", line)
            if m:
                worst = max(worst, float(m.group(1)))
        ok = r.returncode == 0 and worst < LIMIT
        bad += not ok
        print(f"{'ok  ' if ok else 'FAIL'}  {name}: largest difference {worst:.3f} % of range")
        if not ok:
            sys.stdout.write(r.stdout[-2000:] + r.stderr[-2000:])
    print("all match ngspice" if bad == 0 else f"{bad} failed")
    sys.exit(1 if bad else 0)


if __name__ == "__main__":
    main()
