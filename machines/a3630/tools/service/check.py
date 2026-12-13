#!/usr/bin/env python3
"""The service manual's QC procedure (sections 4.10-4.40) and the reference manual's specifications
(1.10), run on the model by a3630service (tools/service/main.cpp, which says how each step is read).
The two trims are the factory's: R24 (the VCA's symmetry) is set for the least second harmonic at
+4 dBu as 4.10 does it, when the unit is prepared (core/vca2150.h, trim()); R7 (the 2252's symmetry)
is the detector's matched rectifier halves (core/rms2252.h, symmetry 0). Nothing else on the unit is
adjustable.

    check.py [--build DIR] [--rate HZ]
"""
import argparse
import os
import subprocess
import sys

HERE = os.path.dirname(os.path.abspath(__file__))


def main():
    ap = argparse.ArgumentParser()
    ap.add_argument("--build", default=os.path.join(HERE, "../../../../build/a3630"))
    ap.add_argument("--rate", default="48000")
    a = ap.parse_args()
    r = subprocess.run([os.path.join(a.build, "a3630service"), "--rate", a.rate])
    sys.exit(r.returncode)


if __name__ == "__main__":
    main()
