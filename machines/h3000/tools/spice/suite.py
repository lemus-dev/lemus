#!/usr/bin/env python3
# The analog stages the model runs (core/unit.cpp) against ngspice on the schematic's parts
# (drawing 132072 rev M, sheets 14-15; docs/circuit/analog.md). Each deck is the stage as drawn; the
# model's response comes from its own coefficients (h3000render --stages). The model takes the
# op-amps as ideal, so the decks run twice: with ideal op-amps (200k open-loop, no pole), which must
# agree within 0.15 dB and 2.5 degrees from 10 Hz to 20 kHz (what is left: the bilinear transform's
# warping at 176.4 kHz, 0.10 dB at 12-15 kHz on sin x/x's 29 kHz resonance, and the receiver's poles
# above 500 kHz, C5 and C2, left out: 2 degrees at 20 kHz), and with single-pole op-amps at their
# data sheets' typical gain-bandwidth (TL072/TL074 3 MHz, NE5532 10 MHz), printed as what the ideal
# op-amps leave out. The Murata filters (AFL811WF and the input's) have no published circuit.
#
#   suite.py [H3000RENDER]      (default: build/h3000/h3000render from the repo root)
import math, os, re, subprocess, sys, tempfile

HERE = os.path.dirname(os.path.abspath(__file__))
ROOT = os.path.abspath(os.path.join(HERE, '..', '..', '..', '..'))
RENDER = sys.argv[1] if len(sys.argv) > 1 else os.path.join(ROOT, 'build', 'h3000', 'h3000render')
FREQS = [10, 20, 50, 100, 200, 500, 1000, 2000, 3000, 5000, 7000, 10000, 12000, 15000, 18000, 20000]
TOL_DB, TOL_DEG = 0.15, 2.5

OPAMPS = """
.subckt OPA inp inn out gbw=3e6
E1 n1 0 inp inn 200k
R1 n1 n2 1k
C1 n2 0 {200k/(6.283185307*gbw*1k)}
E2 out 0 n2 0 1
.ends
"""

# name: (deck body, input node, output node or "a b" for a difference)
DECKS = {
    'receiver': ("""
* the balanced receiver, left: XLR pin 3 driven, pin 2 at ground, +4 dBm jumpers fitted
R1  XINP 0 1M
C1  XINP A1 10u
R2  A1 BUFP 10k
R3  BUFP 0 100k
C2  BUFP 0 10p
XU1A BUFP BUFPO BUFPO OPA gbw=3e6
R7  XINN 0 1M
C6  XINN A2 10u
R8  A2 BUFN 10k
R9  BUFN 0 100k
C7  BUFN 0 10p
XU1B BUFN BUFNO BUFNO OPA gbw=3e6
R4  BUFPO DN 10k
R5  DN RXO 47.5k
C5  DN RXO 22p
R6  DN J1 11k
RJ1 J1 RXO 1m
R11 BUFNO DP 10k
R12 DP 0 47.5k
R13 DP J2 11k
RJ2 J2 0 1m
XU2A DP DN RXO OPA gbw=3e6
VIN XINP 0 AC 1
VN XINN 0 0
""", 'RXO'),
    'pre': ("""
* pre-emphasis U4A
VIN U2BO 0 AC 1
R14 U2BO PN 15k
R15 U2BO P15 4.75k
C12 P15 PN 3.3n
R16 PN PRE 12k
C13 PN PRE 100p
XU4A 0 PN PRE OPA gbw=3e6
""", 'PRE'),
    'track': ("""
* the deglitcher U27B tracking (U26's switch closed)
VIN DAC 0 AC 1
R90 DAC S 2.2k
R91 S SHO 2.2k
C96 S SHO 1200p
C95 S NP 100p
R92 NP 0 1k
XU27B NP S SHO OPA gbw=3e6
""", 'SHO'),
    'sinx': ("""
* C102/R95 and the sin x/x corrector U29A
VIN MO 0 AC 1
C102 MO SXP 10u
R95 SXP 0 10k
XU29A SXP SXN WET OPA gbw=3e6
R97 SXN 0 4.3k
R96 SXN WET 13.7k
C104 SXN T 1n
R98 T 0 2.2k
C105 T WET 1n
""", 'WET'),
    'feedback': ("""
* the feedback MDAC U31 at full code into U29C: its ladder (about Rfb) into the virtual ground,
* Rfb about 10K (the AD7524's typical), C109 across
VIN WET 0 AC 1
RLAD WET FN 10k
RFB FN FBO 10k
C109 FN FBO 1000p
XU29C 0 FN FBO OPA gbw=3e6
""", 'FBO'),
    'output': ("""
* de-emphasis and the NE5532 drivers, unloaded: hot - cold
VIN MIXO 0 AC 1
R101 MIXO DE 10k
R102 DE D2 1.58k
C113 D2 0 10n
XU33A DE HN HOT OPA gbw=10e6
R104 HN 0 6.2k
R103 HN HOT 10k
C114 HN HOT 33p
R108 DE CN 11k
XU33B 0 CN COLD OPA gbw=10e6
R107 CN COLD 30k
C115 CN COLD 33p
""", 'HOT COLD'),
}


def spice(name, body, out, ideal):
    if ideal:
        body = re.sub(r'gbw=[0-9.e+-]+', 'gbw=1e15', body)
    nodes = out.split()
    expr = f'v({nodes[0]})' if len(nodes) == 1 else f'v({nodes[0]})-v({nodes[1]})'
    with tempfile.TemporaryDirectory() as d:
        data = os.path.join(d, 'out.txt')
        deck = f'* {name}\n{OPAMPS}\n{body}\n.control\nset wr_singlescale\nset wr_vecnames\n'
        lines = []
        for f in FREQS:
            lines.append(f'ac lin 1 {f} {f}\nlet h = {expr}\nprint real(h) imag(h)')
        deck += '\n'.join(lines) + '\n.endc\n.end\n'
        path = os.path.join(d, 'deck.cir')
        with open(path, 'w') as fh:
            fh.write(deck)
        r = subprocess.run(['ngspice', '-b', path], capture_output=True, text=True)
        vals, re_ = [], None
        for line in r.stdout.splitlines():
            parts = line.split('=')
            if len(parts) == 2 and parts[0].strip() == 'real(h)':
                re_ = float(parts[1])
            elif len(parts) == 2 and parts[0].strip() == 'imag(h)':
                vals.append(complex(re_, float(parts[1])))
        if len(vals) != len(FREQS):
            sys.exit(f'{name}: ngspice gave {len(vals)} points\n{r.stdout[-2000:]}\n{r.stderr[-2000:]}')
        return vals


def ours():
    r = subprocess.run([RENDER, '--stages'] + [str(f) for f in FREQS], capture_output=True, text=True, check=True)
    m = {}
    for line in r.stdout.split('\n'):
        if line.strip():
            hz, name, db, deg = line.split()
            m[(name, int(float(hz)))] = (float(db), float(deg))
    return m


def compare(ref, model, name):
    worst_db = worst_deg = 0.0
    rows = []
    for f, h in zip(FREQS, ref):
        sdb = 20 * math.log10(abs(h))
        sdeg = math.degrees(math.atan2(h.imag, h.real))
        mdb, mdeg = model[(name, f)]
        ddeg = (mdeg - sdeg + 180) % 360 - 180
        worst_db = max(worst_db, mdb - sdb, key=abs)
        worst_deg = max(worst_deg, ddeg, key=abs)
        rows.append(f'{f:>6} {sdb:8.3f} {mdb:8.3f} {mdb - sdb:+7.3f}  {sdeg:8.2f} {mdeg:8.2f} {ddeg:+6.2f}')
    return worst_db, worst_deg, rows


def main():
    model = ours()
    failed = 0
    for name, (body, out) in DECKS.items():
        wdb, wdeg, rows = compare(spice(name, body, out, True), model, name)
        gdb, gdeg, _ = compare(spice(name, body, out, False), model, name)
        ok = abs(wdb) <= TOL_DB and abs(wdeg) <= TOL_DEG
        failed += not ok
        print(f'{"ok  " if ok else "FAIL"}  {name:9s} ideal op-amps: worst {wdb:+.3f} dB {wdeg:+.2f} deg;'
              f'  real gain-bandwidth: {gdb:+.3f} dB {gdeg:+.2f} deg')
        if not ok or '-v' in sys.argv:
            print('        Hz  spice dB  ours dB    diff   spice deg  ours deg   diff')
            for r in rows:
                print('    ' + r)
    print(f'\n{"PASS" if not failed else "FAIL"} ({failed} failed)')
    return 1 if failed else 0


if __name__ == '__main__':
    sys.exit(main())
