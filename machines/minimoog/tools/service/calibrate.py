#!/usr/bin/env python3
"""The service manual's filter adjustments in its order (5.12 REGEN CAL, 5.13 RANGE, 5.14 SCALE),
repeated until they settle, on the emulation through minimoogrender (check.py's measurements).
Prints the trims for core/board.h's Trims.

    calibrate.py [--rounds N]
"""
import argparse

import check

CUT = check.dial5(-1.1)


def solve(fn, target, n=12):
    """The trimmer position (0-1) where fn crosses target, whichever way fn runs."""
    up = fn(0.9) > fn(0.1)
    return check.bisect(lambda v: (fn(v) >= target) == up, 0.0, 1.0, n)


def osc_freq(k, key, rng, ex):
    """Oscillator k (1-3) alone, sawtooth, the filter open: its fundamental."""
    sets = ["on1=0", "on2=0", "on3=0", "on%d=1" % k, "vol%d=1" % k, "wave%d=2" % k, "range%d=%d" % (k, rng),
            "cutoff=1", "emphasis=0", "lsustain=1", "amount=0"]
    return check.analyse(*check.render(sets, key=key, seconds=1.0, extra=ex))[0]


def calibrate_oscillators(rounds):
    """SM Table 5-3 (serial numbers below 10175, the updated procedure): at 4', high A on 1760 Hz
    (the oscillator's RANGE trimmer) and low A on 220 Hz (its SCALE trimmer), repeated; the octave
    trimmer for high A on 220 Hz at 32'; oscillators 2 and 3 zero-beat to oscillator 1, the same."""
    t = {"frq1": 0.5760, "frq2": 0.5043, "frq3": 0.6190, "scl1": 0.1427, "scl2": 0.1427, "scl3": 0.1425, "oct": 0.4567}

    def ex(**over):
        d = dict(t, **over)
        out = []
        for k, v in d.items():
            out += ["--trim", "%s=%f" % (k, v)]
        return out

    R4, R32 = 4, 1  # RANGE positions: 4' and 32'
    for r in range(rounds):
        for k in (1, 2, 3):
            for _ in range(2):
                t["frq%d" % k] = solve(lambda v: osc_freq(k, check.HIGH_A, R4, ex(**{"frq%d" % k: v})), 1760)
                t["scl%d" % k] = solve(lambda v: osc_freq(k, check.LOW_A, R4, ex(**{"scl%d" % k: v})), 220)
            if k == 1:
                # the octave trimmer: 32' a factor 8 under 4'
                t["oct"] = solve(lambda v: osc_freq(1, check.HIGH_A, R32, ex(oct=v)), 220)
        print("round %d: " % (r + 1) + " ".join("%s %.4f" % kv for kv in t.items()), flush=True)
        for k in (1, 2, 3):
            fs = [osc_freq(k, key, R4, ex()) for key in (check.LOW_A, 16, check.THIRD_A, check.HIGH_A)]
            print("   osc %d at 4': %s" % (k, ", ".join("%.2f" % f for f in fs)), flush=True)
    return t


def golden(f, a, b, n=14):
    """The minimum of f on [a, b]."""
    g = (5 ** 0.5 - 1) / 2
    c, d = b - g * (b - a), a + g * (b - a)
    fc, fd = f(c), f(d)
    for _ in range(n):
        if fc < fd:
            b, d, fd = d, c, fc
            c = b - g * (b - a)
            fc = f(c)
        else:
            a, c, fc = c, d, fd
            d = a + g * (b - a)
            fd = f(d)
    return (a + b) / 2


def calibrate_vca():
    """SM 5.24.1 (2ND VCA BAL, no trigger) then 5.25 (1ST VCA BAL, S-trigger, LOUDNESS SUSTAIN 10): each
    trimmer to the null of a 0 dB 1 kHz square into EXT LOUDNESS."""
    sets = ["on1=0", "volume=1", "lsustain=1", "lattack=0", "ldecay=0"]

    def level(strig, b1, b2):
        extra = ["--loudness-square", "0.775,1000", "--trim", "bal1=%f" % b1, "--trim", "bal2=%f" % b2]
        rate, v = check.render(sets, key=None, seconds=1.0, extra=extra + (["--strig"] if strig else []))
        seg = v[int(0.6 * rate):int(0.6 * rate) + int(0.4 * rate) // 48 * 48]
        t = check.np.arange(len(seg))
        seg = seg - check.np.polyval(check.np.polyfit(t, seg, 1), t)
        return 20 * check.math.log10(check.math.sqrt(float(check.np.mean(seg ** 2))) / 0.775 + 1e-12)

    b2 = golden(lambda b: level(False, 0.5, b), 0.40, 0.65)
    b1 = golden(lambda b: level(True, b, b2), 0.40, 0.65)
    print("bal1 %.4f (%.1f dB)  bal2 %.4f (%.1f dB)" % (b1, level(True, b1, b2), b2, level(False, b1, b2)), flush=True)


def noise_levels(pos):
    out = []
    for pink in (0, 1):
        sets = ["on1=0", "onnoise=1", "volnoise=1", "pink=%d" % pink, "cutoff=1", "lsustain=1", "volume=1"]
        rate, v = check.render(sets, seconds=1.2, extra=["--trim", "noise=%f" % pos])
        seg = v[int(0.4 * rate):] - v[int(0.4 * rate):].mean()
        out.append(20 * check.math.log10(check.math.sqrt(float(check.np.mean(seg ** 2))) / 0.775))
    return out


def calibrate_noise():
    """SM 5.27: the NOISE LEVEL trimmer so that white and pink noise both read -5 +- 3 dB at HIGH
    OUTPUT (VOLUME full): their mean on -5."""
    pos = solve(lambda p: sum(noise_levels(p)) / 2, -5.0, 10)
    w, p = noise_levels(pos)
    print("noise level %.4f: white %.1f dB, pink %.1f dB" % (pos, w, p), flush=True)


def a440_freq(pos):
    rate, v = check.render(["on1=0", "lsustain=0", "a440=1", "volume=1"], key=None, seconds=1.5,
                           extra=["--trim", "a440adj=%f" % pos])
    return check.analyse(rate, v, start=0.8)


def calibrate_a440():
    """SM 5.7: A-440 ADJ (R68) for 440 Hz."""
    pos = solve(lambda p: a440_freq(p)[0], 440.0, 14)
    f, lvl = a440_freq(pos)
    print("a440adj %.4f: %.2f Hz, %.1f dB" % (pos, f, lvl), flush=True)


def main():
    ap = argparse.ArgumentParser()
    ap.add_argument("--rounds", type=int, default=3)
    ap.add_argument("--osc", action="store_true", help="the oscillator board's trimmers (Table 5-3) instead of the filter's")
    ap.add_argument("--vca", action="store_true", help="the VCA's balance trimmers (5.24.1, 5.25)")
    ap.add_argument("--noise", action="store_true", help="the noise level trimmer (5.27)")
    ap.add_argument("--a440", action="store_true", help="A-440 ADJ (5.7)")
    a = ap.parse_args()
    if a.a440:
        calibrate_a440()
        return
    if a.noise:
        calibrate_noise()
        return
    if a.vca:
        calibrate_vca()
        return
    if a.osc:
        calibrate_oscillators(a.rounds)
        return
    t = {"rng": 0.386, "regen": 0.6035, "scale": 0.5}

    def trims(**over):
        d = dict(t, **over)
        return ["--trim", "rng=%f" % d["rng"], "--trim", "regen=%f" % d["regen"], "--trim", "scale=%f" % d["scale"]]

    for r in range(a.rounds):
        # 5.12: regeneration from EMPHASIS 7.75 (the middle of 7.5-8.0)
        def oscillates(e, ex):
            rate, v = check.render(check.SELF + ["cutoff=%f" % CUT, "emphasis=%f" % e], seconds=1.2, extra=ex)
            early, late = v[int(0.3 * rate):int(0.5 * rate)], v[int(0.9 * rate):]
            return late.std() > 0.01 and late.std() >= 0.95 * early.std()

        def threshold(g):
            return check.bisect(lambda e: oscillates(e, trims(regen=g)), 0.5, 1.0, 8)

        t["regen"] = check.bisect(lambda g: threshold(g) <= 0.775, 0.0, 1.0, 8)
        # 5.13: EMPHASIS 10 at CUTOFF -1.1 on 440 Hz
        t["rng"] = check.bisect(lambda x: check.selfosc(["cutoff=%f" % CUT], extra=trims(rng=x))[0] >= 440, 0.0, 1.0, 12)
        # 5.14: KEYBOARD CONTROL 1+2, the low A and the third A two octaves apart (the ratio falls as
        # SCALE rises)
        def ratio(s):
            ex = trims(scale=s)
            f4 = check.selfosc(["kbd1=1", "kbd2=1", "cutoff=%f" % CUT], key=check.LOW_A, extra=ex)[0]
            f28 = check.selfosc(["kbd1=1", "kbd2=1", "cutoff=%f" % CUT], key=check.THIRD_A, extra=ex)[0]
            return f28 / f4
        t["scale"] = check.bisect(lambda s: ratio(s) <= 4.0, 0.0, 1.0, 10)
        print("round %d: rng %.4f regen %.4f scale %.4f" % (r + 1, t["rng"], t["regen"], t["scale"]), flush=True)


if __name__ == "__main__":
    main()
