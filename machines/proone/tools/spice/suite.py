#!/usr/bin/env python3
"""The Pro-One's model against ngspice, block by block.

    lemus/.venv/bin/python machines/proone/tools/spice/suite.py [BUILD_DIR]

- VCF: the CEM3320 wired as the Pro-One wires it (docs/circuit/vcf.md), each stage built from the
  data sheet's equations as behavioural sources (the cell current, the input diode, the reflected
  1 MOhm, the resonance OTA), the external loop as parts. Against core/cem3320.cpp through
  proonecircuitrun: the low-pass's response, the resonance's onset and its oscillation.
- U108-1, the NOISE/EXT preamp (docs/circuit/mixer-noise.md 4): the network with an ideal op-amp
  against the transfer function core/voice.cpp discretises.

The CEM chips have no transistor-level model, so this checks the solver and the wiring, not the
chip. Exit status 1 if anything is out of tolerance.
"""
import math
import os
import re
import subprocess
import sys
import tempfile

import numpy as np

ROOT = os.path.dirname(os.path.dirname(os.path.dirname(os.path.dirname(os.path.dirname(os.path.abspath(__file__))))))
BUILD = sys.argv[1] if len(sys.argv) > 1 else os.path.join(os.path.dirname(ROOT), "build", "proone")
RUN = os.path.join(BUILD, "proonecircuitrun")
VT = 0.025852
failures = 0


def check(ok, what):
    global failures
    print(("ok    " if ok else "FAIL  ") + what)
    if not ok:
        failures += 1


def cell_gain(vc):
    g = 0.9 * math.exp(-vc / VT)
    return g / (1 + (g / 3.0) ** 4) ** 0.25


def vcf_deck(vc, icr, analysis, source):
    g = cell_gain(vc)
    lines = [
        "* Pro-One CEM3320 low-pass, behavioural (data sheet equations)",
        f".param G={g:.9g} IREF=63u VT={VT} VD=0.65 VQ=6.9 ICR={icr:.9g} VLIN=0.0874",
        source,
        "R1147 src ina 150k", "R1148 0 ina 120k", "R1152 0 ina 220k", "Vee vee 0 -15",
    ]
    for k in "abcd":
        lines += [
            f"Bdin{k} in{k} 0 I={{IREF}}*exp((V(in{k})-{{VD}})/{{VT}})",
            f"Bcell{k} 0 cap{k} I={{G}}*({{IREF}}-{{IREF}}*exp((V(in{k})-{{VD}})/{{VT}}))",
            f"C{k} cap{k} 0 150p", f"E{k} out{k} 0 cap{k} 0 1", f"Rf{k} out{k} in{k} 100k",
            f"Brout{k} 0 in{k} I=(V(out{k})-{{VQ}})/1e6",
        ]
    for prev, k in (("a", "b"), ("b", "c"), ("c", "d")):
        lines += [f"Rc{k} out{prev} in{k} 91k", f"Rb{k} in{k} vee 240k"]
    lines += [
        "C143 outd n5 2.2u", "R1145 n5 0 68k", "Eu u110 0 n5 0 3.4", "R1162 u110 pin8 51k", "R1163 pin8 0 3k", "Rpin8 pin8 0 3.6k",
        "Bres ina 0 I={ICR}*tanh(V(pin8)/{VLIN})",
        ".options reltol=1e-5 abstol=1e-13",
        analysis, ".end",
    ]
    return "\n".join(lines) + "\n"


def ngspice(deck, out_vectors):
    with tempfile.TemporaryDirectory() as d:
        cir, dat = os.path.join(d, "x.cir"), os.path.join(d, "x.dat")
        ctrl = f".control\nrun\nwrdata {dat} {' '.join(out_vectors)}\n.endc\n"
        open(cir, "w").write(deck.replace(".end\n", ctrl + ".end\n"))
        subprocess.run(["ngspice", "-b", cir], check=True, capture_output=True)
        return np.loadtxt(dat)


def model(*args):
    return subprocess.run([RUN, *map(str, args)], check=True, capture_output=True, text=True).stdout.split()


print("VCF: low-pass response, no resonance (dB re 20 Hz)")
for vc in (0.06, 0.02, -0.03):
    freqs = [500, 2000, 5000, 10000, 20000]
    m = model("vcf-ac", vc, *freqs)
    mdb = {float(m[i]): float(m[i + 1]) for i in range(0, len(m), 2)}
    data = ngspice(vcf_deck(vc, 0, ".ac dec 200 10 100k", "Vin src 0 DC 0 AC 1"), ["v(outd)"])
    f, re_, im = data[:, 0], data[:, 1], data[:, 2]
    mag = np.hypot(re_, im)
    ref = np.interp(20, f, mag)
    worst = 0
    for fr in freqs:
        s = 20 * math.log10(np.interp(fr, f, mag) / ref)
        if s > -60:
            worst = max(worst, abs(s - mdb[fr]))
    check(worst < 0.3, f"pin 12 at {vc * 1e3:+.0f} mV: largest difference {worst:.2f} dB (to -60 dB)")

print("\nVCF: resonance")
vc = 0.02
lo, hi = 20e-6, 60e-6
for _ in range(10):
    mid = (lo + hi) / 2
    data = ngspice(vcf_deck(vc, mid, ".tran 1u 0.4 0 1u", "Vin src 0 PULSE(0 0.3 0 1n 1n 50u 1)"), ["v(outd)"])
    t, v = data[:, 0], data[:, 1]
    late = v[t > 0.3]
    if np.ptp(late) > 0.2:
        hi = mid
    else:
        lo = mid
spice_onset = (lo + hi) / 2 * 1e6
model_onset = float(model("vcf-onset", vc, 0.4)[0])
check(abs(spice_onset - model_onset) / spice_onset < 0.03, f"onset: I_CR {model_onset:.2f} uA (ngspice {spice_onset:.2f})")
data = ngspice(vcf_deck(vc, 60e-6, ".tran 0.5u 0.3 0 0.5u", "Vin src 0 PULSE(0 0.3 0 1n 1n 50u 1)"), ["v(outd)"])
t, v = data[:, 0], data[:, 1]
sel = t > 0.225
tt, vv = t[sel], v[sel] - np.mean(v[sel])
ups = np.where((vv[:-1] < 0) & (vv[1:] >= 0))[0]
spice_hz = (len(ups) - 1) / (tt[ups[-1]] - tt[ups[0]])
spice_pp = np.ptp(v[sel])
mhz, mpp = map(float, model("vcf-osc", vc, 60))
check(abs(1200 * math.log2(mhz / spice_hz)) < 10, f"oscillation at I_CR 60 uA: {mhz:.1f} Hz (ngspice {spice_hz:.1f}, {1200 * math.log2(mhz / spice_hz):+.1f} cents)")
check(abs(mpp / spice_pp - 1) < 0.1, f"its level: {mpp:.3f} V p-p at OUT D (ngspice {spice_pp:.3f})")

print("\nU108-1 NOISE/EXT preamp")
deck = """* U108-1, ideal op-amp
Vin in 0 DC 0 AC 1
E1 out 0 inp neg 1e7
Rin in inp 1
R1121 neg nc 4.7k
C132 nc 0 1.1u
R1123 out neg 1MEG
R1124 out x 2.7k
C136 x neg 10p
.ac dec 100 1 1MEG
.end
"""
data = ngspice(deck, ["v(out)"])
f, mag = data[:, 0], np.hypot(data[:, 1], data[:, 2])
worst = 0
for fr in (5, 30, 100, 1000, 10000, 16000, 20000, 40000):
    s = 2j * math.pi * fr
    R1, C1, R2, C = 1e6, 10e-12, 4.7e3, 1.1e-6
    h = 1 + R1 * C * s / ((1 + R1 * C1 * s) * (1 + R2 * C * s))
    worst = max(worst, abs(20 * math.log10(abs(h)) - 20 * math.log10(np.interp(fr, f, mag))))
check(worst < 0.2, f"the model's transfer function against the network: largest difference {worst:.3f} dB, 5 Hz-40 kHz")

print("\n" + ("All checks passed." if failures == 0 else f"{failures} check(s) FAILED."))
sys.exit(1 if failures else 0)
