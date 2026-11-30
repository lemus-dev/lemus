"""The fixed filters against ngspice: for each of the four channels, a deck written from the parts
(docs/circuit.md: the RC into two unity-gain Sallen-Key stages, the followers ideal), its AC
response from 20 Hz to 20 kHz, against the model's discretised network (drumulatorcircuitrun's
state space at the slot rate, exact for a held input: H(z) = c (zI - phi)^-1 gamma z). The
sample/hold's staircase is the filter's input on the unit too, so SPICE's response is taken times
the hold's own (sinc(f / rate)) to compare like with like. Fails over 0.05 dB.

    python tools/spice/suite.py BUILD_DIR
"""
import json
import os
import subprocess
import sys
import tempfile

import numpy as np


def deck(p):
    return f"""* drumulator fixed filter
V1 in 0 AC 1
Ra in a {p['ra']}
Ca a 0 {p['ca']}
R1 a b {p['r1']}
C1 b o1 {p['c1']}
R2 b c {p['r2']}
C2 c 0 {p['c2']}
E1 o1 0 c 0 1
R3 o1 d {p['r3']}
C3 d o2 {p['c3']}
R4 d e {p['r4']}
C4 e 0 {p['c4']}
E2 o2 0 e 0 1
.control
ac dec 60 20 20k
wrdata {{out}} vdb(o2)
.endc
.end
"""


def spice(p):
    with tempfile.TemporaryDirectory() as d:
        out = os.path.join(d, 'out.txt')
        cir = os.path.join(d, 'f.cir')
        open(cir, 'w').write(deck(p).replace('{out}', out))
        subprocess.run(['ngspice', '-b', cir], capture_output=True, check=True)
        data = np.loadtxt(out)
        return data[:, 0], data[:, 1]


def model(f, rate, a, b, c):
    a = np.array(a).reshape(5, 5)
    b = np.array(b)
    c = np.array(c)
    out = []
    for fr in f:
        z = np.exp(2j * np.pi * fr / rate)
        x = np.linalg.solve(z * np.eye(5) - a, b * z)
        out.append(20 * np.log10(abs(c @ x)))
    return np.array(out)


def main():
    build = sys.argv[1] if len(sys.argv) > 1 else 'build/drumulator'
    j = json.loads(subprocess.run([os.path.join(build, 'drumulatorcircuitrun')], capture_output=True, text=True, check=True).stdout)
    worst = 0
    for flt in j['filters']:
        f, sdb = spice(flt['parts'])
        mdb = model(f, j['rate'], flt['a'], flt['b'], flt['c'])
        sdb = sdb + 20 * np.log10(np.abs(np.sinc(f / j['rate'])))
        d = np.abs(mdb - sdb)
        # where each response is down 3 dB and 40 dB, from SPICE
        f3 = f[np.argmax(sdb < sdb[0] - 3)]
        f40 = f[np.argmax(sdb < sdb[0] - 40)] if np.any(sdb < sdb[0] - 40) else float('nan')
        worst = max(worst, d.max())
        print(f"{flt['name']:14s} -3 dB at {f3:7.0f} Hz, -40 dB at {f40:7.0f} Hz; model vs ngspice: max {d.max():.4f} dB (at {f[np.argmax(d)]:.0f} Hz)")
    print('PASS' if worst < 0.05 else 'FAIL', f'(largest {worst:.4f} dB)')
    return 0 if worst < 0.05 else 1


if __name__ == '__main__':
    sys.exit(main())
