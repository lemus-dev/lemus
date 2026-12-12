#!/usr/bin/env python3
"""The SP-12's linear analog blocks against ngspice: each fixed output filter (ch3-ch6, docs/circuit/
analog.md 3.2) as drawn with the ceramic caps at the model's measured value, AC analysis from 100 Hz to 40 kHz, against the model's discretisation
(sp12circuitrun). Prints the largest difference per band in dB; fails above the tolerance.

    tools/spice/suite.py [path/to/sp12circuitrun]
"""
import math
import os
import subprocess
import sys
import tempfile

RUN = sys.argv[1] if len(sys.argv) > 1 else 'build/sp12/sp12circuitrun'

# Ra, Rb, Rc, Rd, Re per channel (analog.md 3.2); C1 4700p, C2 0.01u, C3 1000p, C4 0.01u, C5 1000p,
# the ceramics (C2-C5) at CERAMIC of that (core/analog.h, Calibration::ceramicScale).
CERAMIC = 0.90
FIXED = {3: (7.5e3, 3.6e3, 6.2e3, 6.2e3, 6.2e3), 4: (6.2e3, 3.0e3, 5.1e3, 5.1e3, 5.1e3),
         5: (5.1e3, 2.4e3, 4.3e3, 4.3e3, 4.3e3), 6: (4.3e3, 2.2e3, 3.9e3, 3.9e3, 3.9e3)}
FREQS = [100 * (400 ** (k / 199)) for k in range(200)]  # 100 Hz .. 40 kHz
BANDS = [(100, 5000), (5000, 10000), (10000, 15000), (15000, 20000)]
TOLERANCE_DB = 0.5  # to 20 kHz: the bilinear transform's warping at 208 kHz is within this


def deck(ra, rb, rc, rd, re):
    # ideal unity followers as VCVS
    return f"""* SP-12 fixed output filter
vin in 0 ac 1
ra in a {ra}
c1 a 0 4700p
rb a b {rb}
c2 b m {0.01e-6 * CERAMIC}
rc b c {rc}
c3 c 0 {1000e-12 * CERAMIC}
e1 m 0 c 0 1
rd m d {rd}
c4 d o {0.01e-6 * CERAMIC}
re d e {re}
c5 e 0 {1000e-12 * CERAMIC}
e2 o 0 e 0 1
.control
set filetype=ascii
ac dec 200 100 40k
wrdata {{OUT}} vdb(o)
.endc
.end
"""


def spice(values):
    with tempfile.TemporaryDirectory() as d:
        out = os.path.join(d, 'out.txt')
        path = os.path.join(d, 'f.cir')
        with open(path, 'w') as f:
            f.write(deck(*values).replace('{OUT}', out))
        subprocess.run(['ngspice', '-b', path], check=True, capture_output=True)
        pts = []
        for line in open(out):
            p = line.split()
            if len(p) >= 2:
                pts.append((float(p[0]), float(p[1])))
        return pts


def interp(pts, f):
    for (f0, d0), (f1, d1) in zip(pts, pts[1:]):
        if f0 <= f <= f1:
            t = (math.log(f) - math.log(f0)) / (math.log(f1) - math.log(f0))
            return d0 + t * (d1 - d0)
    return pts[-1][1]


def main():
    bad = 0
    for ch, values in FIXED.items():
        ref = spice(values)
        got = subprocess.run([RUN, 'fixed', str(ch)] + [f'{f:.3f}' for f in FREQS], check=True, capture_output=True, text=True).stdout
        model = [tuple(map(float, l.split())) for l in got.splitlines() if l.strip()]
        line = f'ch{ch}:'
        for lo, hi in BANDS:
            err = max(abs(db - interp(ref, f)) for f, db in model if lo <= f <= hi)
            line += f'  {lo/1000:g}-{hi/1000:g} kHz {err:.3f} dB'
            bad += err > TOLERANCE_DB
        f3 = next(f for f, db in ref if db < -3.0)
        print(line + f'  (-3 dB at {f3:.0f} Hz)')
    print('all within %.2f dB' % TOLERANCE_DB if not bad else f'{bad} bands out of tolerance')
    return 1 if bad else 0


if __name__ == '__main__':
    sys.exit(main())
