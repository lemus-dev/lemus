#!/usr/bin/env python3
"""The Pro-One's service checks: TM100A's functional tests (section 1) and calibration (section 5),
each run on the model through proonerender and measured from its probes and audio.

    lemus/.venv/bin/python machines/proone/tools/service/check.py [BUILD_DIR]

BUILD_DIR defaults to ../build/proone (the checkout's build directory). Exit status 1 if any fails.
"""
import csv
import os
import subprocess
import sys
import tempfile

import numpy as np

ROOT = os.path.dirname(os.path.dirname(os.path.dirname(os.path.dirname(os.path.dirname(os.path.abspath(__file__))))))
BUILD = sys.argv[1] if len(sys.argv) > 1 else os.path.join(os.path.dirname(ROOT), "build", "proone")
RENDER = os.path.join(BUILD, "proonerender")
RATE = 48000
failures = 0


def check(ok, what):
    global failures
    print(("ok    " if ok else "FAIL  ") + what)
    if not ok:
        failures += 1


def render(seconds, settings=(), keys=(), ats=(), wheels=(), probe=True):
    """Runs proonerender; returns (audio, probe columns)."""
    with tempfile.TemporaryDirectory() as d:
        wav, csvp = os.path.join(d, "o.wav"), os.path.join(d, "p.csv")
        cmd = [RENDER, wav, "--seconds", str(seconds), "--rate", str(RATE)]
        for k, v in settings:
            cmd += ["--set", f"{k}={v}"]
        for k, on, off in keys:
            cmd += ["--key", f"{k}:{on}:{off}"]
        for t, k, v in ats:
            cmd += ["--at", f"{t}:{k}={v}"]
        for t, p, m in wheels:
            cmd += ["--wheel", f"{t}:{p}:{m}"]
        if probe:
            cmd += ["--probe", csvp]
        subprocess.run(cmd, check=True)
        audio = np.frombuffer(open(wav, "rb").read()[44:], dtype=np.float32).astype(float)
        cols = {}
        if probe:
            with open(csvp) as f:
                r = csv.reader(f)
                head = next(r)
                data = np.array([[float(x) for x in row] for row in r])
            cols = {h: data[:, i] for i, h in enumerate(head)}
        return audio, cols


def at(cols, name, t):
    return cols[name][min(int(t * RATE), len(cols[name]) - 1)]


def oscillation_hz(x):
    """Frequency of a steady oscillation from its zero crossings (0 if none)."""
    x = x - np.mean(x)
    if np.max(np.abs(x)) < 1e-4:
        return 0.0
    s = np.signbit(x)
    up = np.where(s[:-1] & ~s[1:])[0]
    if len(up) < 3:
        return 0.0
    return (len(up) - 1) * RATE / (up[-1] - up[0])


def rms_db(x):
    return 20 * np.log10(np.sqrt(np.mean(x * x)) + 1e-30)


QUIET = [("mix_a", 0), ("mix_b", 0), ("mix_noise", 0)]

print("DAC and CV (TM100A 5-1)")
_, p = render(1.0, keys=[(0, 0.05, 0.45), (36, 0.5, 0.95)])
c0, c3 = at(p, "cv", 0.4), at(p, "cv", 0.9)
check(abs(c0 - 0.0833) < 0.002, f"C0 at CV OUT: {c0:.4f} V (0.083 V)")
check(abs((c3 - c0) - 3.0) < 0.005, f"C3 - C0 = {c3 - c0:.4f} V (exactly 3 V)")

print("\nTuning (TM100A 5-2)")
_, p = render(0.6, keys=[(33, 0.05, 0.55)], settings=[("oscb_freq", 0)])
fa, fb = at(p, "oscAHz", 0.5), at(p, "oscBHz", 0.5)
check(abs(1200 * np.log2(fa / 440)) < 1, f"OSC A, A2 at OCTAVE 1, FREQUENCY 0: {fa:.2f} Hz (440)")
check(abs(1200 * np.log2(fb / fa)) < 1, f"OSC B against OSC A, both FREQUENCY 0: {1200 * np.log2(fb / fa):+.2f} cents")
_, p = render(1.2, keys=[(0, 0.05, 0.55), (36, 0.6, 1.15)])
octs = np.log2(at(p, "oscAHz", 1.1) / at(p, "oscAHz", 0.5))
check(abs(octs - 3) * 1200 < 2, f"three octaves of keys: {octs * 1200:.1f} cents (3600)")
_, p = render(1.2, keys=[(0, 0.05, 0.55), (36, 0.6, 1.15)], settings=[("osca_octave", 3)])
octs = np.log2(at(p, "oscAHz", 1.1) / at(p, "oscAHz", 0.5))
check(abs(octs - 3) * 1200 < 5, f"... at OCTAVE 3, up to {at(p, 'oscAHz', 1.1):.0f} Hz (HI TRIM): {octs * 1200:.1f} cents")

print("\nOscillators (TM100A 1-3, 1-4)")
ats = [(0.1 * i, "osca_freq", i) for i in range(11)]
_, p = render(1.15, keys=[(12, 0.0, 1.15)], ats=ats)
f = [at(p, "oscAHz", 0.1 * i + 0.09) for i in range(11)]
r = [np.log2(x / f[0]) for x in f]
check(r[7] < 1 < r[8] or (0.97 < r[7] < 1.03) or (0.97 < r[8] < 1.03), f"FREQUENCY reaches the octave at 7-8 (7: {r[7]:.3f}, 8: {r[8]:.3f} oct)")
check(r[10] >= 1 + 2 / 12, f"and at least a whole step past it at 10: {r[10]:.3f} oct")
ats = [(0.1 * i, "osca_pw", i) for i in range(11)]
_, p = render(1.15, keys=[(12, 0.0, 1.15)], ats=ats, settings=[("osca_pulse", 1)])
pw = [at(p, "pwA", 0.1 * i + 0.09) for i in range(11)]
check(pw[5] <= 0.5 <= pw[6], f"PULSE WIDTH: 50 % between 5 and 6 ({pw[5]:.3f}, {pw[6]:.3f})")
check(pw[0] <= 0.01 and pw[10] >= 0.99, f"near 0 % and 100 % at the ends ({pw[0]:.3f}, {pw[10]:.3f})")

print("\nFilter (TM100A 1-7)")
def ring(resonance):
    """OUT D's oscillation after 3 s at a RESONANCE setting (TM's: CUTOFF 3, KYBD 8, ENV 2, C2)."""
    a, p = render(3.0, settings=QUIET + [("cutoff", 3), ("filt_kbd", 8), ("filt_env", 2), ("resonance", resonance), ("drone", 1),
                                         ("volume", 10), ("amp_s", 10)], keys=[(24, 0.0, 3.0)])
    v = p["vcaIn"]
    return np.ptp(v[int(2.8 * RATE):]), np.ptp(v[int(1.0 * RATE):int(1.2 * RATE)])


a5, _ = ring(5.0)
a6, a6early = ring(6.0)
check(a5 < 0.01 and a6 > 1.0, f"RESONANCE: oscillation stops between 5 and 6 ({a5:.4f} V p-p at 5, {a6:.2f} at 6)")
a, p = render(0.6, settings=QUIET + [("cutoff", 6), ("resonance", 10), ("drone", 1), ("volume", 10), ("amp_s", 10)])
hz6 = oscillation_hz(p["vcaIn"][int(0.3 * RATE):])
ats = [(0.05 * i, "cutoff", 5 + 0.1 * i) for i in range(31)]
_, p = render(1.6, settings=QUIET + [("resonance", 10)], ats=ats)
poles = [at(p, "cutoffHz", 0.05 * i + 0.04) for i in range(31)]
cross = next((5 + 0.1 * i for i, f in enumerate(poles) if f > 20000), 99)
check(1000 < hz6 < 20000 and 6.5 <= cross <= 7.5, f"RES 10: self-oscillates ({hz6:.0f} Hz at CUTOFF 6), super-audio from {cross:.1f} (about 7)")
f1 = []
for key in (12, 24, 36):
    a, p = render(0.6, settings=QUIET + [("cutoff", 2), ("resonance", 10), ("filt_kbd", 8), ("volume", 10), ("amp_s", 10)], keys=[(key, 0.0, 0.6)])
    f1.append(oscillation_hz(p["vcaIn"][int(0.3 * RATE):]))
oct1, oct2 = np.log2(f1[1] / f1[0]), np.log2(f1[2] / f1[1])
check(abs(oct1 - 1) < 0.1 and abs(oct2 - 1) < 0.1, f"KEYBOARD AMOUNT 8 tracks the keyboard: {oct1:.3f}, {oct2:.3f} oct per octave")

print("\nEnvelopes (TM100A 1-8)")
_, p = render(3.0, settings=[("amp_a", 6), ("amp_s", 10)], keys=[(12, 0.1, 2.9)])
e = p["ampEnv"]
t_att = (np.argmax(e >= 4.999) - int(0.1 * RATE)) / RATE
check(0.4 < t_att < 2.0, f"ATTACK at 6: {t_att:.2f} s to the peak (about 1 s)")
_, p = render(4.0, settings=[("amp_d", 6), ("amp_s", 0)], keys=[(12, 0.1, 3.9)])
e = p["ampEnv"]
pk = np.argmax(e)
t_dec = (np.argmax(e[pk:] < 5 * np.exp(-3)) ) / RATE
check(0.4 < t_dec < 2.0, f"DECAY at 6: {t_dec:.2f} s to 5 % (about 1 s)")
_, p = render(3.0, settings=[("amp_r", 6), ("amp_s", 10)], keys=[(12, 0.1, 0.5)])
e = p["ampEnv"]
t_rel = (np.argmax(e[int(0.5 * RATE):] < 5 * np.exp(-3))) / RATE
check(0.4 < t_rel < 2.0, f"RELEASE at 6: {t_rel:.2f} s to 5 % (about 1 s)")
_, p = render(20.0, settings=[("amp_r", 10), ("amp_s", 10)], keys=[(12, 0.05, 0.5)])
e = p["ampEnv"]
check(e[int(15.5 * RATE)] > 5 * np.exp(-3), f"RELEASE at 10: still {e[int(15.5 * RATE)]:.2f} V after 15 s (more than 15 s)")

print("\nModulation (TM100A 1-9)")
for amt, want in ((4.5, 1.0), (8.0, 2.0)):
    st = [("lfo_square", 1), ("lfo_tri", 0), ("lfo_freq", 3), ("mod_lfo", amt), ("route_lfo", 1), ("dest_osca_freq", 2)]
    _, p = render(3.0, settings=st, keys=[(12, 0.0, 3.0)])
    f = p["oscAHz"][int(0.5 * RATE):]
    span = np.log2(f.max() / f.min())
    check(abs(span - want) < 0.35 * want, f"LFO square DIRECT to OSC A FREQ at AMOUNT {amt}: {span:.2f} octaves (about {want:.0f})")
_, p = render(1.5, settings=[("lfo_freq", 0)])
lo = at(p, "lfoHz", 1.0)
_, p = render(0.5, settings=[("lfo_freq", 10)])
hi = at(p, "lfoHz", 0.4)
check(0.08 < lo < 0.35 and 20 < hi < 45, f"LFO range {lo:.2f} to {hi:.1f} Hz (TM 1/4-25 Hz, owner's manual 0.1-30 Hz)")

print("\nWheels and glide (TM100A 1-6)")
_, p = render(1.0, keys=[(12, 0.0, 1.0)], wheels=[(0.3, 1.0, 0.0), (0.6, -1.0, 0.0)])
up = 12 * np.log2(at(p, "oscAHz", 0.55) / at(p, "oscAHz", 0.25))
dn = 12 * np.log2(at(p, "oscAHz", 0.25) / at(p, "oscAHz", 0.9))
check(up >= 5 and dn >= 5, f"PITCH wheel: +{up:.2f} / -{dn:.2f} semitones (at least a fourth)")
_, p = render(14.0, settings=[("glide", 10)], keys=[(0, 0.05, 0.5), (36, 0.5, 14.0)])
g = p["glide"]
t = (np.argmax(g > 4.0 - 0.01) - int(0.5 * RATE)) / RATE
check(t >= 3.0, f"GLIDE 10: {t:.1f} s for three octaves (at least 3 s)")

print("\nVCA (TM100A 5-3)")
a, _ = render(1.0, settings=[("volume", 0), ("amp_s", 10)], keys=[(12, 0.05, 0.95)], probe=False)
check(rms_db(a[int(0.2 * RATE):]) < -110, f"VOLUME 0: {rms_db(a[int(0.2 * RATE):]):.0f} dBFS (shut)")

print("\n" + ("All checks passed." if failures == 0 else f"{failures} check(s) FAILED."))
sys.exit(1 if failures else 0)
