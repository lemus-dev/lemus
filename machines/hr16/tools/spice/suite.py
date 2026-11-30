"""The output stage against ngspice: a deck written from the model's parts (hr16circuitrun: the
follower with its gain of 1.5, the unity-gain Sallen-Key, ideal op-amps), its AC response from 20 Hz to
20 kHz, against the model's discretised filter (core/analog.h: state space exact for a held input,
H(z) = k c (zI - phi)^-1 gamma). The hold capacitor's staircase is the filter's input on the unit
too, so SPICE's response is taken times the hold's own (sinc(f / rate)). Fails over 0.05 dB.

    python tools/spice/suite.py BUILD_DIR
"""
import json
import os
import subprocess
import sys
import tempfile

import numpy as np


def deck(p, out):
    return f"""* hr16 output stage
V1 in 0 AC 1
E0 f 0 in 0 {p['gain']}
R1 f a {p['r']}
R2 a b {p['r']}
C1 a o {p['c']}
C2 b 0 {p['c']}
Rg n 0 2k
Rf o n {2e3 * (p['filtergain'] - 1) + 1e-3}
E1 o 0 b n 1e7
.control
ac dec 60 20 20k
wrdata {out} vdb(o)
.endc
.end
"""


def spice(p):
    with tempfile.TemporaryDirectory() as d:
        out = os.path.join(d, 'out.txt')
        cir = os.path.join(d, 'f.cir')
        open(cir, 'w').write(deck(p, out))
        subprocess.run(['ngspice', '-b', cir], capture_output=True, check=True)
        data = np.loadtxt(out)
        return data[:, 0], data[:, 1]


def model(f, p):
    phi = np.array(p['phi']).reshape(2, 2)
    gamma = np.array(p['gamma'])
    out = []
    for fr in f:
        z = np.exp(2j * np.pi * fr / p['rate'])
        x = np.linalg.solve(z * np.eye(2) - phi, gamma)
        out.append(20 * np.log10(abs(p['k'] * x[0])))
    return np.array(out)


def main():
    build = sys.argv[1] if len(sys.argv) > 1 else '../build/hr16'
    p = json.loads(subprocess.run([os.path.join(build, 'hr16circuitrun')], capture_output=True, text=True, check=True).stdout)
    f, s = spice(p)
    hold = 20 * np.log10(np.abs(np.sinc(f / p['rate'])))
    m = model(f, p)
    err = np.abs(m - (s + hold))
    worst = int(np.argmax(err))
    print('output stage: cutoff %.0f Hz, Q %.3f, gain %.2f; SPICE vs model 20 Hz-20 kHz: max %.4f dB at %.0f Hz' %
          (p['cutoff'], p['q'], p['gain'], err[worst], f[worst]))
    for fr in [100, 1000, 5000, 10000, 15000, 20000]:
        i = int(np.argmin(np.abs(f - fr)))
        print('  %6.0f Hz  SPICE %7.3f dB  (with the hold %7.3f)  model %7.3f dB' % (f[i], s[i], s[i] + hold[i], m[i]))
    ok = err[worst] < 0.05
    print('PASS' if ok else 'FAIL')
    return 0 if ok else 1


if __name__ == '__main__':
    sys.exit(main())
