#!/usr/bin/env python3
"""The Matrix-1000's service checks on the model.

    lemus/.venv/bin/python machines/matrix1000/tools/service/check.py [BUILD_DIR]

From the owner's manual (Ext. Funct. 7, pp. 38-39) and the Matrix-6 service manual (part 950060,
"Calibrations"; the same voice and firmware family):
1. Auto-calibrate (test 0; also run by the re-initialization): oscillators, resonance and filters
   pass, no BAD WAVE / BAD RES / BAD VCF (the firmware's failure bits, RAM $7225-$7227).
2. DAC zero (test 2): "Adjust VR701 for 0 V +-1 mV at DACOUT": the firmware writes code 0 in range
   00 and leaves it; the model's trimmed DAC gives 0 V there.
3. Tuning: an init patch (DCO 1's sawtooth, which sounds an octave under the key) on each voice from
   C2 to C7 is in tune: the DCOs are counters on E, so only the counters' rounding remains (within
   1.5 cents up to C7). Under 30.52 Hz (2 MHz / 65536) the 16-bit counters run out: C1 on this patch
   (16.35 Hz) sounds at 30.52 Hz, the firmware's own floor, not a fault.
The power supply and memory-voltage checks have nothing to measure here (no supply is modelled).
Exit status 1 if anything fails.
"""
import math
import os
import re
import subprocess
import sys
import tempfile

import numpy as np
import soundfile as sf

ROOT = os.path.dirname(os.path.dirname(os.path.dirname(os.path.dirname(os.path.dirname(os.path.abspath(__file__))))))
BUILD = sys.argv[1] if len(sys.argv) > 1 else os.path.join(os.path.dirname(ROOT), "build", "matrix1000")
RENDER = os.path.join(BUILD, "matrix1000render")
RUN = os.path.join(BUILD, "matrix1000circuitrun")
failures = 0


def check(ok, what):
    global failures
    print(("ok    " if ok else "FAIL  ") + what)
    failures += not ok


def render(*args):
    return subprocess.run([RENDER, *map(str, args)], capture_output=True, text=True, check=True).stdout


with tempfile.TemporaryDirectory() as tmp:
    ram = os.path.join(tmp, "warm.ram")
    # 1
    out = render("--warm", ram)
    m = re.search(r"ok (\d), ([\d.]+) s, failures ([0-9a-f]+)", out)
    check(m is not None and m.group(1) == "1" and m.group(3) == "00",
          f"auto-calibrate: passes, no BAD WAVE/RES/VCF ({m.group(2) if m else '?'} s of the firmware's time)")

    # 2: Select five times to Ext. Funct., 7 (test mode), Enter, + + (test 2), Enter.
    keys = "4.5:sel,4.8:sel,5.1:sel,5.4:sel,5.7:sel,6.0:7,6.3:ent,6.6:+,6.9:+,7.2:ent"
    out = render("--ram", ram, "--seconds", "7.6", "--keys", keys, "--trace-timers", "7.2", "7.6")
    words = [l.split() for l in out.splitlines() if " dac " in l]
    first = next((w for w in reversed(words) if w[2] == "0"), None)
    last = words[-1] if words else None
    code = range_ = None
    if first and last and last[2] == "1":
        hi, lo, addr = int(first[3], 16), int(last[3], 16), int(first[5], 16)
        code = ((hi & 0x7F) << 5) | (lo >> 3)
        range_ = ((addr >> 8) & 1, (addr >> 7) & 1)
    dac = subprocess.run([RUN, "dac"], capture_output=True, text=True, check=True).stdout.split("\n")[0].split()
    ang = float(dac[3])  # code 0, range 00
    check(code == 0 and range_ == (0, 0) and abs(ang) < 1e-3,
          f"DAC zero (test 2): code {code} in range {range_} left on the DAC, ANG {ang * 1e3:.3f} mV (0 +- 1 mV)")

    # 3: an init patch, notes C1-C7 in turn (the voices rotate), 0.5 s each.
    notes = [36, 48, 60, 72, 84, 96]
    midi = ";".join(f"{5.0 + 0.5 * i:.2f}:90 {n:02x} 64;{5.4 + 0.5 * i:.2f}:80 {n:02x} 40" for i, n in enumerate(notes))
    wav = os.path.join(tmp, "tune.wav")
    render("--ram", ram, "--seconds", "9", "--patch-init", "--midi", midi, "--from", "5.0", "--wav", wav)
    x, sr = sf.read(wav)
    worst = 0
    for i, n in enumerate(notes):
        seg = x[int((0.5 * i + 0.1) * sr):int((0.5 * i + 0.35) * sr)]
        seg = seg - seg.mean()
        # the fundamental by a long FFT and parabolic interpolation, in the octave the patch sounds
        N = 1 << 20
        X = np.abs(np.fft.rfft(seg * np.hanning(len(seg)), N))
        f0 = 440 * 2 ** ((n - 69) / 12)
        cands = []
        for octv in (-2, -1, 0, 1):
            k = int(round(f0 * 2 ** octv * N / sr))
            lo, hi_ = int(k * 0.97), int(k * 1.03)
            j = lo + int(np.argmax(X[lo:hi_]))
            a, b, c = X[j - 1], X[j], X[j + 1]
            f = (j + 0.5 * (a - c) / (a - 2 * b + c)) * sr / N
            cands.append((X[j], f, octv))
        _, f, octv = max(cands)
        c = 1200 * math.log2(f / (f0 * 2 ** octv))
        worst = max(worst, abs(c))
    check(worst < 1.5, f"tuning: C2-C7 on the init patch within {worst:.2f} cents (the counters' rounding; 1.5 cents)")

print("\n" + ("all passed" if failures == 0 else f"{failures} FAILED"))
sys.exit(1 if failures else 0)
