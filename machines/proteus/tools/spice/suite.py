#!/usr/bin/env python3
"""The output stage against ngspice: the filter after each DAC, and the MAIN summer after it.

    python3 tools/spice/suite.py BUILD_DIR

Runs output.cir (the same parts as core/dacout.cpp) in ngspice and proteusrun --filter-table (the
model's own nodal solve), and prints the largest difference in dB up to 20 kHz and up to 100 kHz.
"""
import math
import os
import subprocess
import sys
import tempfile

here = os.path.dirname(os.path.abspath(__file__))
build = sys.argv[1] if len(sys.argv) > 1 else os.path.join(here, '..', '..', '..', '..', '..', 'build', 'proteus')

with tempfile.TemporaryDirectory() as tmp:
    subprocess.run(['ngspice', '-b', os.path.join(here, 'output.cir')], cwd=tmp, check=True,
                   stdout=subprocess.DEVNULL, stderr=subprocess.DEVNULL)
    spice = []
    for line in open(os.path.join(tmp, 'ac.txt')):
        r = line.split()
        if len(r) >= 4:
            # vdb(out) is re the 1 V input: the filter's DC gain is 0.5 (-6.02 dB); the summer inverts
            spice.append((float(r[0]), float(r[1]) + 20 * math.log10(2), float(r[3]) + 20 * math.log10(2)))

model = []
out = subprocess.run([os.path.join(build, 'proteusrun'), '--filter-table'], check=True, capture_output=True, text=True).stdout
for line in out.splitlines():
    f, a, b = map(float, line.split())
    model.append((f, a, b))


def at(rows, f, col):
    for i in range(1, len(rows)):
        if rows[i][0] >= f:
            f0, f1 = rows[i - 1][0], rows[i][0]
            t = (math.log(f) - math.log(f0)) / (math.log(f1) - math.log(f0))
            return rows[i - 1][col] + t * (rows[i][col] - rows[i - 1][col])
    return rows[-1][col]


for name, col in (('filter', 1), ('main (filter + summer)', 2)):
    worst20 = max(abs(at(spice, f, col) - at(model, f, col)) for f, _, _ in model if 20 <= f <= 20000)
    worst100 = max(abs(at(spice, f, col) - at(model, f, col)) for f, _, _ in model if 20 <= f <= 90000)
    print('%-24s largest difference %.3f dB to 20 kHz, %.3f dB to 90 kHz' % (name, worst20, worst100))
for f in (1000, 10000, 15000, 18000, 19500, 39062.5):
    print('  %7.0f Hz  ngspice %6.2f / %6.2f dB   model %6.2f / %6.2f dB' % (f, at(spice, f, 1), at(spice, f, 2), at(model, f, 1), at(model, f, 2)))
