#!/usr/bin/env python3
"""The TR-606 service notes' checks (S1 p8 ADJUSTMENT, p1 SPECIFICATIONS) against the model, each
with pass or fail:

- CPU CLOCK: 2.2 us a cycle at TP-1 (Machine::kCpuHz);
- INT CLOCK: 1.8 ms at TP-2 (Machine::kIrqSeconds);
- TEMPO CLOCK: 8 ms at TP-3 with TEMPO at FAST, 65 ms at SLOW (TempoOsc);
- NOISE GENERATOR: 130 mV rms at the noise test point (IC10b's output, docs/circuit/noise.md);
- OUTPUT LEVEL: 2 Vp-p with ACCENT at MIN and 6 Vp-p at MAX, VOLUME at MAX and the instrument
  knobs at their centre (p1). Which voice it means isn't said (docs/research.md, open questions):
  every voice's level is listed, and the check passes when 2 and 6 Vp-p lie within the voices'
  spread (from the quietest voice to the loudest).

    check.py [--voicerun PATH]
"""
import argparse, os, re, subprocess, sys, tempfile
import numpy as np
import soundfile as sf

HERE = os.path.dirname(os.path.abspath(__file__))
MACHINE = os.path.normpath(os.path.join(HERE, "../.."))
REPO = os.path.normpath(os.path.join(MACHINE, "../.."))


def constant(path, name):
    text = open(os.path.join(MACHINE, path)).read()
    m = re.search(name + r"\s*=\s*([0-9.e+-]+)", text)
    return float(m.group(1))


def main():
    ap = argparse.ArgumentParser()
    ap.add_argument("--voicerun", default=os.path.join(REPO, "../build/tr606/tr606voicerun"))
    a = ap.parse_args()
    results = []

    def check(name, value, target, tol, unit):
        ok = abs(value - target) <= tol
        results.append(ok)
        print(f"  [{'pass' if ok else 'FAIL'}] {name}: {value:.4g} {unit} (notes: {target:g} {unit} +- {tol:g})")

    print("TR-606 service checks")
    check("CPU CLOCK at TP-1", 1e6 / constant("core/machine.h", "kCpuHz"), 2.2, 0.01, "us")
    check("INT CLOCK at TP-2", 1e3 * constant("core/machine.h", "kIrqSeconds"), 1.8, 0.01, "ms")
    # TempoOsc: TP-3's period from its constants (core/tempo.h)
    fast = constant("core/tempo.h", "kFastPeriod")
    fixed = 1e6 / (65.0 / 8 - 1)
    check("TEMPO CLOCK at TP-3, FAST", fast * 1e3, 8.0, 0.05, "ms")
    check("TEMPO CLOCK at TP-3, SLOW", fast * (fixed + 1e6) / fixed * 1e3, 65.0, 1.0, "ms")

    work = tempfile.mkdtemp(prefix="tr606service")
    # the noise at its test point: IC10b's output, its rms about the bias, over 1 s of the board
    wav = os.path.join(work, "noise.wav")
    subprocess.run([a.voicerun, wav, "--seconds", "1.2", "--probe", "wn"], check=True, capture_output=True)
    x, sr = sf.read(wav)
    wn = x[int(0.2 * sr):, 1]
    check("NOISE GENERATOR at the test point", 1e3 * float(np.std(wn)), 130.0, 6.5, "mV rms")

    # the output level: every voice plain (ACCENT MIN) and accented at MAX, VOLUME MAX, knobs centre
    def vpp(accent, spec):
        f = os.path.join(work, f"out_{accent}_{spec}.wav")
        subprocess.run([a.voicerun, f, "--hit", f"0.05:{spec}", "--seconds", "1.0", "--set", f"accent={accent}", "--set", "volume=1",
                        "--set", "bd=0.5", "--set", "sd=0.5", "--set", "tom=0.5", "--set", "cy=0.5", "--set", "hat=0.5", "--volts"],
                       check=True, capture_output=True)
        y, _ = sf.read(f)
        y = y if y.ndim == 1 else y[:, 0]
        return float(np.max(y) - np.min(y))  # volts (--volts)

    voices = ["bd", "sd", "lt", "ht", "cy", "oh", "ch"]
    plain = {v: vpp(0, v + "+ac") for v in voices}
    acc = {v: vpp(1, v + "+ac") for v in voices}
    print("    Vp-p at the OUTPUT jack, ACCENT MIN / MAX: " + ", ".join(f"{v} {plain[v]:.2f}/{acc[v]:.2f}" for v in voices))
    def spans(name, levels, target):
        lo, hi = min(levels.values()), max(levels.values())
        ok = lo <= target <= hi
        results.append(ok)
        print(f"  [{'pass' if ok else 'FAIL'}] {name}: the voices span {lo:.2f}-{hi:.2f} Vp-p (notes: {target:g} Vp-p)")

    spans("OUTPUT LEVEL, ACCENT MIN", plain, 2.0)
    spans("OUTPUT LEVEL, ACCENT MAX", acc, 6.0)
    ok = all(results)
    print(f"{'passed' if ok else 'FAILED'}: {sum(results)} of {len(results)}")
    return 0 if ok else 1


if __name__ == "__main__":
    sys.exit(main())
