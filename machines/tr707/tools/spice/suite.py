"""The voicing board's nonlinear blocks against ngspice, each as docs/circuit/ draws it and
core/voices.cpp solves it (tr707spicerun runs the model's own code at the slot rate):

- the BD, SD and LT input networks with their diode branches (mix.md), a decaying 150 Hz / 1 kHz
  burst at 0.5 V and 4 V on the S/H's DC level: the current into the level stage;
- the hat's envelope (hihat.md), closed and open, a 1.3 ms trigger: Q32's base current;
- the crash's and ride's envelopes (cymbals.md) from 3.6 V: Q14's / Q15's base current.

The junctions are the model's (1N4148-like diodes, Is 2.52n N 1.752 without Rs; the transistors'
base-emitter as Is 2e-15). SPICE steps at 0.5 us. Fails if the RMS error over the run exceeds 1 %
of the reference's peak.

    python tools/spice/suite.py BUILD_DIR
"""
import os
import subprocess
import sys
import tempfile

import numpy as np

RATE = 200000
DIODE = '.model DN D(Is=2.52n N=1.752)'
JUNCTION = '.model DQ D(Is=2e-15 N=1)'

NETS = {  # channel: R1, Rd, C1, C2, R2
    0: ('BD', 22e3, 10e3, 0.01e-6, 1e-6, 33e3),
    1: ('SD', 22e3, 2.2e3, 470e-12, 1e-6, 33e3),
    2: ('LT', 22e3, 4.7e3, 0.01e-6, 1e-6, 47e3),
}


def ngspice(deck, seconds, probe):
    with tempfile.TemporaryDirectory() as d:
        out = os.path.join(d, 'out.txt')
        cir = os.path.join(d, 'f.cir')
        open(cir, 'w').write(deck + f"""
.options reltol=1e-6 abstol=1e-14 vntol=1e-7
.control
tran 0.5u {seconds} 0 0.5u uic
linearize
wrdata {out} {probe}
.endc
.end
""")
        r = subprocess.run(['ngspice', '-b', cir], capture_output=True, text=True)
        if r.returncode != 0 or not os.path.exists(out):
            raise RuntimeError(r.stdout[-2000:] + r.stderr[-2000:])
        data = np.loadtxt(out)
        return data[:, 0], data[:, 1]


def model(build, *args):
    exe = os.path.join(build, 'tr707spicerun')
    r = subprocess.run([exe, *map(str, args)], capture_output=True, text=True, check=True)
    data = np.loadtxt(r.stdout.splitlines())
    return data[:, 0], data[:, 1]


def compare(name, ts, ys, tm, ym):
    ref = np.interp(tm, ts, ys)
    err = np.sqrt(np.mean((ym - ref) ** 2)) / np.max(np.abs(ref))
    ok = err < 0.01
    print(f"{'ok  ' if ok else 'FAIL'} {name:34s} rms error {100 * err:6.3f} % of peak")
    return ok


def net_case(build, ch, amp, f):
    name, r1, rd, c1, c2, r2 = NETS[ch]
    seconds = 0.3
    deck = f"""* {name} input network
B1 in 0 V = -2.1 + {amp} * sin(2 * pi * {f} * time) * exp(-time / 0.1)
R1 in n {r1}
Rd in p {rd}
D1 p n DN
D2 n p DN
C1 n 0 {c1} ic=-2.1
C2 n m {c2} ic=-2.1
R2 m 0 {r2}
{DIODE}
"""
    ts, vs = ngspice(deck, seconds, 'v(m)')
    tm, im = model(build, 'net', ch, amp, f, RATE, seconds)
    return compare(f'{name} network {amp} V {f} Hz', ts, vs / r2, tm, im)


def hat_case(build, closed):
    seconds = 0.4 if not closed else 0.12
    deck = f"""* hat envelope ({'closed' if closed else 'open'})
Vs vs 0 4.9
Vc ctl 0 PWL(0 1 1.3m 1 1.3001m 0)
S1 vs q ctl 0 SW
.model SW sw(vt=0.5 vh=0.01 ron=1e-6 roff=1e15)
R128 q n1 100
C70 n1 0 1u ic=0
R127 n1 n2 4.7k
C71 n2 0 1u ic=0
R126 n2 0 1Meg
R124 n2 b 220k
DQ32 b 0 DQ
{'R123 n2 d 10k' if closed else ''}
{'D12 d e DN' if closed else ''}
{'Vce e 0 0.05' if closed else ''}
{DIODE}
{JUNCTION}
"""
    ts, ib = ngspice(deck, seconds, 'i(Vb)' if False else '(v(n2)-v(b))/220k')
    tm, im = model(build, 'hat', 1 if closed else 0, 0.0013, RATE, seconds)
    return compare(f"hat envelope {'closed' if closed else 'open'}", ts, ib, tm, im)


def cym_case(build, which):
    rb = 470e3
    seconds = 1.5
    deck = f"""* {'ride' if which else 'crash'} envelope
C1 e 0 1u ic=3.6
Rb e b {rb}
DQ b 0 DQ
{'R73 e 0 2.2Meg' if which else ''}
{JUNCTION}
"""
    ts, ib = ngspice(deck, seconds, f'(v(e)-v(b))/{rb}')
    tm, im = model(build, 'cym', which, 3.6, RATE, seconds)
    return compare(f"{'ride' if which else 'crash'} envelope from 3.6 V", ts, ib, tm, im)


def main():
    build = sys.argv[1] if len(sys.argv) > 1 else 'build/tr707'
    ok = True
    for ch in NETS:
        for amp in (0.5, 4.0):
            for f in (150, 1000):
                ok &= net_case(build, ch, amp, f)
    for closed in (True, False):
        ok &= hat_case(build, closed)
    for which in (0, 1):
        ok &= cym_case(build, which)
    print('all pass' if ok else 'FAILURES')
    sys.exit(0 if ok else 1)


main()
