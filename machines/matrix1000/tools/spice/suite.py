#!/usr/bin/env python3
"""The Matrix-1000's model against ngspice, block by block.

    lemus/.venv/bin/python machines/matrix1000/tools/spice/suite.py [BUILD_DIR]

The decks are the boards as research.md and circuit.md draw them, every external part a real part
with its schematic value: op-amps ideal (a high-gain VCVS), the CMOS switches their on-resistance,
Q701 a 2N3904; the CEM3396's filter as its data sheet's equations in behavioural sources (four tanh
cells into their capacitors, the resonance pair around the loop). The model runs through
matrix1000circuitrun.

1. The DAC chain: U707 (the DAC's current against R732, the offset trimmed out), U706:A with
   U710's RANGE1/RANGE2 resistors (R722, R723, R725 133K, R724 20K, R725 182K): ANG for codes in the
   four ranges.
2. The WAVE network: U705's two outputs through R715/R717 into Q701, R746, R701 to -5 V.
3. An S&H cell: the 4051 (R_on) into 33 nF, 1M into 6.8 nF; the charge in a 100 us window, then
   the smoothing.
4. The filter: the small-signal response at three resonances against the deck; the oscillation's
   pitch and level from a kick at full resonance.
5. A waveform converter: the charge current into 3.3 nF, the discharge held by Q101 at each edge,
   the shaper and the pulse comparator: the ramp's peak and the pulse's duty.

The CEM3396 has no transistor-level model, so 4 and 5 check the model's solver and wiring against
its own equations, not the chip. Exit status 1 if anything is out of tolerance.
"""
import math
import os
import subprocess
import sys
import tempfile

import numpy as np

ROOT = os.path.dirname(os.path.dirname(os.path.dirname(os.path.dirname(os.path.dirname(os.path.abspath(__file__))))))
BUILD = sys.argv[1] if len(sys.argv) > 1 else os.path.join(os.path.dirname(ROOT), "build", "matrix1000")
RUN = os.path.join(BUILD, "matrix1000circuitrun")
failures = 0

VT = 0.02585
VREF = 12.0 * 10 / 24


def check(ok, what):
    global failures
    print(("ok    " if ok else "FAIL  ") + what)
    if not ok:
        failures += 1


def run(*args):
    out = subprocess.run([RUN, *map(str, args)], capture_output=True, text=True, check=True).stdout
    return np.array([[float(v) for v in l.split()] for l in out.strip().splitlines()])


def spice(deck, vectors):
    """Runs a deck (its .control block writes `vectors` with wrdata) and returns the columns."""
    with tempfile.TemporaryDirectory() as d:
        out = os.path.join(d, "out.txt")
        path = os.path.join(d, "deck.cir")
        with open(path, "w") as f:
            f.write(deck.replace("@OUT@", out))
        subprocess.run(["ngspice", "-b", path], capture_output=True, text=True, check=True)
        data = np.loadtxt(out)
    return data


# --------------------------------------------------------------------------------------------- 1
def dac():
    model = run("dac")
    worst = 0
    for code, r1, r2, v in model:
        i = 4.0 * VREF / 10e3 * code / 4096
        deck = f"""DAC chain
Iin 0 n707 DC {i:.9e}
R732 n707 o707 2.49k
E707 o707 0 0 n707 1e7
R722 o707 n706 10k
R723 n706 ang 11.8k
{'R725b n706 ang 133k' if r2 == 0 else ''}
{'R724 vref n706 20k' if r2 == 1 else ''}
{'R725 vref n706 182k' if r1 == 1 else ''}
Vref vref 0 DC {VREF}
E706 ang 0 0 n706 1e7
.control
op
wrdata @OUT@ v(ang)
.endc
.end
"""
        s = spice(deck, ["ang"])
        ang = float(np.atleast_1d(s)[-1])
        worst = max(worst, abs(min(ang, 5.6) - v))
    check(worst < 1e-4, f"DAC: ANG over 68 codes in the four ranges within {worst * 1e3:.3f} mV of ngspice (0.1 mV)")


# --------------------------------------------------------------------------------------------- 2
def wave():
    model = run("wave")
    worst = 0
    for q4, q5, v in model:
        deck = f"""WAVE network
V4 n4 0 DC {5 if q4 else 0}
V5 n5 0 DC {5 if q5 else 0}
R715 n4 b 82k
R717 n5 b 43k
Q701 vcc b e Q3904
Vcc vcc 0 DC 5
R746 e wave 5.1k
R701 wave vm 33k
Vm vm 0 DC -5
.model Q3904 NPN(IS=6.734f BF=200 VAF=74 BR=0.7371 RB=10)
.control
op
wrdata @OUT@ v(wave)
.endc
.end
"""
        sp = float(np.atleast_1d(spice(deck, ["wave"]))[-1])
        worst = max(worst, abs(sp - v))
    # The CEM3396's thresholds are 1.3-1.6 V apart (DS p. 3): 50 mV is far inside them.
    check(worst < 0.05, f"WAVE: the four levels within {worst * 1e3:.0f} mV of ngspice (2N3904; 50 mV)")


# --------------------------------------------------------------------------------------------- 3
def sample_hold():
    ron, ch, co, r = 250.0, 33e-9, 6.8e-9, 1e6
    ang, window = 3.0, 100e-6
    m = run("sh", 192000)
    deck = f"""S&H cell
Vang ang 0 DC {ang}
S1 ang held ctl 0 SW
Vctl ctl 0 PULSE(0 1 0 1n 1n {window} 1)
.model SW SW(RON={ron} ROFF=1e15 VT=0.5)
Ch held 0 {ch} IC=0
R1 held out {r}
Co out 0 {co} IC=0
.control
tran 1u 20m uic
wrdata @OUT@ v(out)
.endc
.end
"""
    s = spice(deck, ["out"])
    worst = 0
    for t in (1e-3, 3e-3, 5.6e-3, 10e-3, 19e-3):
        i, j = np.argmin(abs(s[:, 0] - t)), np.argmin(abs(m[:, 0] - t))
        worst = max(worst, abs(s[i, 1] - m[j, 1]))
    check(worst < 2e-3, f"S&H: the smoothed node 1-19 ms after a 100 us charge within {worst * 1e3:.2f} mV of ngspice (2 mV)")


# --------------------------------------------------------------------------------------------- 4
def filter_deck(freq, res, src):
    w0 = 2 * math.pi * 700 * 2 ** (-freq / 0.5)
    i0 = 2 * VT * w0 * 33e-9
    k = 4.0 * max(0.0, res - 0.15) / (4.0 - 0.15)
    lr = 2 * VT
    caps = [33e-9, 33e-9, 33e-9, 470e-12 * 70]
    cells = []
    prev = "x1"
    for n, c in enumerate(caps, 1):
        cells.append(f"B{n} 0 y{n} I={i0 * c / 33e-9:.9e}*tanh((v({prev})-v(y{n}))/{2 * VT})\nC{n} y{n} 0 {c:.4e}")
        prev = f"y{n}"
    return f"""CEM3396 filter
{src}
Bx x1 0 V=v(u)-{k:.9f}*{lr}*tanh((v(y4)-v(u))/{lr})
{chr(10).join(cells)}
"""


def filter_response():
    worst = 0
    for res in (0.0, 2.0, 3.5):
        for hz in (100, 700, 2000):
            amp = 1e-3
            m = run("filter", 768000, 0.0, res, hz, amp)
            gm = np.sqrt(2 * np.mean(m[:, 2] ** 2)) / amp
            deck = filter_deck(0.0, res, f"Vu u 0 SIN(0 {amp} {hz})") + f""".control
tran 1.3u 0.4
linearize
wrdata @OUT@ v(y4)
.endc
.end
"""
            s = spice(deck, ["y4"])
            tail = s[s[:, 0] >= 0.35]
            gs = np.sqrt(2 * np.mean(tail[:, 1] ** 2)) / amp
            worst = max(worst, abs(20 * math.log10(gm / gs)))
    check(worst < 0.1, f"filter: gain at 100/700/2000 Hz, resonance 0/2/3.5 V, within {worst:.3f} dB of ngspice (0.1 dB)")


def filter_oscillation():
    m = run("kick", 768000, 0.0, 4.4)
    t, y = m[:, 0], m[:, 1] - np.mean(m[m[:, 0] > 0.2, 1])
    tail = (t > 0.2)

    def pitch(tt, yy):
        z = np.where((yy[:-1] < 0) & (yy[1:] >= 0))[0]
        zt = tt[z] - yy[z] * (tt[z + 1] - tt[z]) / (yy[z + 1] - yy[z])
        return (len(zt) - 1) / (zt[-1] - zt[0])

    fm, am = pitch(t[tail], y[tail]), np.max(np.abs(y[tail]))
    deck = filter_deck(0.0, 4.4, "Vu u 0 PWL(0 0 1u 1e-3)") + """.control
tran 1.3u 0.3
linearize
wrdata @OUT@ v(y4)
.endc
.end
"""
    s = spice(deck, ["y4"])
    ts, ys = s[:, 0], s[:, 1]
    ys = ys - np.mean(ys[ts > 0.2])
    fs, as_ = pitch(ts[ts > 0.2], ys[ts > 0.2]), np.max(np.abs(ys[ts > 0.2]))
    c = 1200 * math.log2(fm / fs)
    check(abs(c) < 3 and abs(20 * math.log10(am / as_)) < 0.3,
          f"filter: self-oscillation at 4.4 V {fm:.1f} Hz ({c:+.2f} cents), level {20 * math.log10(am / as_):+.2f} dB against ngspice (3 cents, 0.3 dB)")


# --------------------------------------------------------------------------------------------- 5
def converter():
    vwf, rt, period, hold, vpw = 0.5, 510e3, 1 / 220.0, 1.3e-6, 1.0
    m = run("converter", 768000, vwf, rt, period, hold, vpw)
    t = m[:, 0]
    sel = t > period * 2
    peak_m = np.max(m[sel, 1])
    duty_m = np.mean(m[sel & (t < period * 3), 3][1:])
    deck = f"""converter
Ich 0 ct DC {vwf / rt:.9e}
Ct ct 0 3.3n IC=0
S1 ct 0 ctl 0 SW
Vctl ctl 0 PULSE(0 1 {period} 1n 1n {hold} {period})
.model SW SW(RON=1 ROFF=1e15 VT=0.5)
.control
tran 0.5u {4 * period} uic
wrdata @OUT@ v(ct)
.endc
.end
"""
    s = spice(deck, ["ct"])
    ss = s[s[:, 0] > period * 2]
    peak_s = np.max(ss[:, 1])
    one = ss[ss[:, 0] < period * 3]
    duty_s = np.mean(one[:, 1] < vpw)
    check(abs(peak_m / peak_s - 1) < 0.002 and abs(duty_m - duty_s) < 0.003,
          f"converter: ramp peak {peak_m:.4f} V ({100 * (peak_m / peak_s - 1):+.2f} %), pulse duty {duty_m:.4f} ({duty_m - duty_s:+.4f}) against ngspice (0.2 %, 0.003)")


if __name__ == "__main__":
    dac()
    wave()
    sample_hold()
    filter_response()
    filter_oscillation()
    converter()
    print("\n" + ("all passed" if failures == 0 else f"{failures} FAILED"))
    sys.exit(1 if failures else 0)
