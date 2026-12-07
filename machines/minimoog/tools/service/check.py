#!/usr/bin/env python3
"""The service manual's adjustments and checks (docs/service.md) run on the emulation, through
minimoogrender: each prints what the unit gives against the manual's figure, and pass or FAIL.

    check.py [--render PATH] [--only NAME,...] [--list]

Levels are the manual's AC-voltmeter dB, re 0.775 V, at HIGH OUTPUT. Frequencies are measured on
the self-oscillating filter (oscillators off, a key held, LOUDNESS SUSTAIN 10) or the A-440.
"""
import argparse
import math
import os
import re
import subprocess
import sys
import tempfile

import numpy as np
import scipy.io.wavfile as wavfile

HERE = os.path.dirname(os.path.abspath(__file__))
REPO = os.path.normpath(os.path.join(HERE, "../../../.."))
RENDER = os.path.join(REPO, "build/minimoog/minimoogrender")


def full_scale():
    """HIGH OUTPUT's volts at 0 dBFS: Board::kVoltsFullScale, read from core/board.h."""
    with open(os.path.join(HERE, "..", "..", "core", "board.h")) as f:
        return float(re.search(r"kVoltsFullScale = ([0-9.]+);", f.read()).group(1))


FULL_SCALE = full_scale()

LOW_A, THIRD_A, HIGH_A = 4, 28, 40  # keys: the A's from the bottom (key 0 is the low F)
SELF = ["on1=0", "lsustain=1", "lattack=0", "fsustain=0", "amount=0"]  # the filter alone, the VCA open


def dial5(d):
    """CUTOFF's dial (-5..+5) as a rotation."""
    return (d + 5) / 10


def render(sets, key=19, seconds=1.0, rate=48000, extra=()):
    fd, path = tempfile.mkstemp(suffix=".wav")
    os.close(fd)
    args = [RENDER, path, "--rate", str(rate), "--seconds", str(seconds)]
    if key is not None:
        args += ["--note", "%d,0.02,%f" % (key, seconds)]
    # the oscillators held where they were tuned (the drift is slow; the hiss stays)
    args += ["--set", "drift=0"]
    for s in sets:
        args += ["--set", s]
    args += list(extra)
    r = subprocess.run(args, capture_output=True, text=True)
    if r.returncode:
        sys.exit(r.stderr)
    rate, x = wavfile.read(path)
    os.unlink(path)
    return rate, x.astype(float) * FULL_SCALE  # volts at HIGH OUTPUT


def analyse(rate, v, start=0.5):
    """The strongest line's frequency (Hz, parabolic peak) and the level in dB re 0.775 V rms."""
    seg = v[int(start * rate):]
    seg = seg - seg.mean()
    n = len(seg)
    spec = np.abs(np.fft.rfft(seg * np.blackman(n)))
    k = int(np.argmax(spec[3:])) + 3
    if 0 < k < len(spec) - 1:
        a, b, c = np.log(spec[k - 1] + 1e-30), np.log(spec[k] + 1e-30), np.log(spec[k + 1] + 1e-30)
        k = k + 0.5 * (a - c) / (a - 2 * b + c)
    rms = math.sqrt(float(np.mean(seg ** 2)))
    return k * rate / n, 20 * math.log10(rms / 0.775 + 1e-30)


def selfosc(sets, key=19, rate=48000, seconds=1.0, extra=()):
    return analyse(*render(SELF + ["emphasis=1"] + sets, key=key, rate=rate, seconds=seconds, extra=extra))


def oscillates(sets, key=19):
    rate, v = render(SELF + sets, key=key, seconds=1.2)
    early = v[int(0.3 * rate):int(0.5 * rate)]
    late = v[int(0.9 * rate):]
    a0 = early.std()
    a1 = late.std()
    return a1 > 0.01 and a1 >= 0.95 * a0


def bisect(fn, lo, hi, n=10):
    """fn true on the high side."""
    for _ in range(n):
        m = (lo + hi) / 2
        if fn(m):
            hi = m
        else:
            lo = m
    return (lo + hi) / 2


def tune_cutoff(target, sets, key=19, extra=(), rate=48000):
    return bisect(lambda c: selfosc(sets + ["cutoff=%f" % c], key=key, extra=extra, rate=rate)[0] >= target, 0.0, 1.0, 12)


def cents(f, ref):
    return 1200 * math.log2(f / ref)


RESULTS = []
RESULT_TEXT = []
QUIET = []  # while set, report() keeps the line for the caller instead of printing it


def report(name, ok, text):
    RESULTS.append(ok)
    RESULT_TEXT.append(text)
    if not QUIET:
        print("  %s %-6s %s" % ("ok  " if ok else "FAIL", name, text))


def c_5_13_range():
    f, lvl = selfosc(["cutoff=%f" % dial5(-1.1)])
    report("5.13", abs(f - 440) <= 2, "CUTOFF -1.1, EMPHASIS 10: %.1f Hz (440, RANGE), %.1f dB" % (f, lvl))


def c_5_12_regen():
    th = bisect(lambda e: oscillates(["cutoff=%f" % dial5(-1.1), "emphasis=%f" % e]), 0.5, 1.0, 8) * 10
    report("5.12", 7.5 <= th <= 8.0, "regeneration starts at EMPHASIS %.2f (7.5-8.0, REGEN CAL)" % th)


def c_5_13_top():
    f0, l0 = selfosc(["cutoff=%f" % dial5(-1.1)], rate=96000)
    f, lvl = selfosc(["cutoff=1"], rate=96000)
    report("5.13", f >= 16000 and abs(lvl - l0) <= 2,
           "CUTOFF fully clockwise, EMPHASIS 10: %.0f Hz (16 kHz or more), %+.1f dB against 440 Hz (within 2)" % (f, lvl - l0))


def c_5_13_bottom():
    lowest = None
    for d in np.arange(-1.5, -5.01, -0.1):
        if not oscillates(["cutoff=%f" % dial5(d), "emphasis=1"]):
            break
        lowest = selfosc(["cutoff=%f" % dial5(d)])[0]
    report("5.13", lowest is not None and lowest < 300,
           "the lowest regeneration before it dies: %s (under 300 Hz)" % ("%.0f Hz" % lowest if lowest else "none"))


def c_5_14_scale():
    sets = ["kbd1=1", "kbd2=1"]
    c = tune_cutoff(1760, sets, key=THIRD_A)
    errs = []
    for key, ref in ((LOW_A, 440), (16, 880), (THIRD_A, 1760), (HIGH_A, 3520)):
        f = selfosc(sets + ["cutoff=%f" % c], key=key)[0]
        errs.append("%d Hz %+.0f c" % (ref, cents(f, ref)))
    worst = max(abs(float(e.split()[2])) for e in errs)
    report("5.14", worst <= 20, "KEYBOARD CONTROL 1+2, the third A at 1760 Hz: " + ", ".join(errs) + " (within 20 c: SCALE)")


def c_5_15_third():
    sets = ["kbd1=1"]
    c = tune_cutoff(440, sets, key=LOW_A)
    f = selfosc(sets + ["cutoff=%f" % c], key=HIGH_A)[0]
    report("5.15", abs(f - 880) <= 50, "KEYBOARD CONTROL 1, low A at 440 Hz: high A %.0f Hz (880 +- 50)" % f)


def c_5_16_ext():
    c = tune_cutoff(440, [])
    f = selfosc(["cutoff=%f" % c], extra=["--filter-cv", "2.0"])[0]
    report("5.16", abs(f - 1760) <= 100, "filter at 440 Hz, +2.00 V into FILTER CONTROL: %.0f Hz (1760 +- 100)" % f)


def c_5_17_contour():
    c = tune_cutoff(440, [])
    sets = [s for s in SELF if not s.startswith("fsustain") and not s.startswith("amount")]
    rate, v = render(sets + ["emphasis=1", "cutoff=%f" % c, "amount=1", "fsustain=1", "fattack=0", "fdecay=0"],
                     rate=192000, seconds=1.0)
    f, _ = analyse(rate, v)
    report("5.17", abs(f - 35000) <= 10000, "AMOUNT OF CONTOUR fully clockwise (filter SUSTAIN 10): %.0f Hz (35 +- 10 kHz)" % f)


def c_5_18_knob():
    c0 = tune_cutoff(440, [])
    c1 = tune_cutoff(1760, [])
    div = (c1 - c0) * 10
    report("5.18", 1.5 <= div <= 2.5, "CUTOFF from 440 to 1760 Hz: %.2f divisions (about 2)" % div)


def c_5_7_a440():
    rate, v = render(["on1=0", "lsustain=0", "a440=1", "volume=1"], key=None, seconds=1.5)
    f, lvl = analyse(rate, v, start=0.8)
    report("5.7", abs(f - 440) <= 1 and abs(lvl + 8) <= 2, "A-440: %.2f Hz (440 +- 1, A-440 ADJ), %.1f dB (-8 +- 2)" % (f, lvl))


def c_5_23_loudness():
    sets = ["lattack=0", "ldecay=0", "lsustain=1", "volume=1"]
    _, l0 = analyse(*render(sets))
    _, l1 = analyse(*render(sets, extra=["--loudness-cv", "2.0"]))
    report("5.23", abs((l0 - l1) - 10) <= 3, "+2.00 V into EXT LOUDNESS: the output falls %.1f dB (10 +- 3)" % (l0 - l1))


def square_feedthrough(strig):
    """A 0 dB (0.775 V) 1 kHz square into EXT LOUDNESS, the oscillators off: the output after 0.6 s,
    the output capacitor's slow settling taken out (a straight-line fit), dB re 0.775 V rms."""
    sets = ["on1=0", "volume=1", "lsustain=1", "lattack=0", "ldecay=0"]
    extra = ["--loudness-square", "0.775,1000"] + (["--strig"] if strig else [])
    rate, v = render(sets, key=None, seconds=1.0, extra=extra)
    seg = v[int(0.6 * rate):int(0.6 * rate) + int(0.4 * rate) // 48 * 48]
    t = np.arange(len(seg))
    seg = seg - np.polyval(np.polyfit(t, seg, 1), t)
    return 20 * math.log10(math.sqrt(float(np.mean(seg ** 2))) / 0.775 + 1e-12)


def c_5_24_vca2():
    lvl = square_feedthrough(False)
    report("5.24.1", lvl <= -60, "no trigger, 1 kHz 0 dB square into EXT LOUDNESS: %.1f dB (-60, 2ND VCA BAL)" % lvl)


def c_5_25_vca1():
    lvl = square_feedthrough(True)
    report("5.25", lvl <= -55, "S-trigger, LOUDNESS SUSTAIN 10, the same square: %.1f dB (-55 at most, 1ST VCA BAL)" % lvl)


def c_5_27_noise():
    lv = []
    for pink in (0, 1):
        sets = ["on1=0", "onnoise=1", "volnoise=1", "pink=%d" % pink, "cutoff=1", "lsustain=1", "volume=1"]
        rate, v = render(sets, seconds=1.2)
        seg = v[int(0.4 * rate):] - v[int(0.4 * rate):].mean()
        lv.append(20 * math.log10(math.sqrt(float(np.mean(seg ** 2))) / 0.775))
    report("5.27", all(abs(l + 5) <= 3 for l in lv), "NOISE, VOLUME full: white %.1f dB, pink %.1f dB (-5 +- 3, NOISE LEVEL)" % tuple(lv))


def c_5_36_wide():
    """SM 5.36: OSC. 3 CONTROL off, sawtooth, RANGE LO, FREQUENCY counterclockwise: clicks two to five
    seconds apart; LO's top overlaps 32's bottom."""
    def period(sets, seconds, rate):
        r, v = render(["on1=0", "on3=1", "osc3kbd=0", "wave3=2"] + sets, key=None, seconds=seconds, rate=rate,
                      extra=["--probe", "osc3"])
        v = v[int(0.5 * r):]
        jumps = np.where(np.diff(v) > 1.5)[0]  # the sawtooth's resets, up
        keep = [j for k, j in enumerate(jumps) if k == 0 or j - jumps[k - 1] > r * 0.0005]
        return float(np.mean(np.diff(keep))) / r if len(keep) > 1 else float("inf")
    slow = period(["range3=0", "freq3=0"], 14.0, 8000)
    lo_top = 1 / period(["range3=0", "freq3=1"], 2.0, 48000)
    r32_bottom = 1 / period(["range3=1", "freq3=0"], 3.0, 48000)
    report("5.36", 2 <= slow <= 5 and lo_top > r32_bottom,
           "OSC. 3 wide range: LO, FREQUENCY counterclockwise, a click every %.2f s (2-5 s); LO's top %.1f Hz over 32's bottom %.1f Hz"
           % (slow, lo_top, r32_bottom))


# The panel as the checks from 5.8 to 5.11 leave it (Fig. 5-5's settings as docs/service.md reads
# them): the filter open (CUTOFF +5), EMPHASIS and AMOUNT 0, the loudness contour at its shortest
# with SUSTAIN 10, VOLUME full; the S-trigger plug in (the VCA open with no key).
OPEN = ["cutoff=1", "emphasis=0", "amount=0", "lattack=0", "ldecay=0", "lsustain=1", "volume=1"]


def level(v):
    """dB re 0.775 V rms, the mean taken out."""
    v = v - v.mean()
    return 20 * math.log10(math.sqrt(float(np.mean(v ** 2))) / 0.775 + 1e-30)


def thd(rate, v, f0, upto=9):
    """Total harmonic distortion of a tone at f0 (harmonics 2..upto), in per cent."""
    v = v - v.mean()
    n = len(v)
    spec = np.abs(np.fft.rfft(v * np.blackman(n)))
    k = int(round(f0 * n / rate))
    fund = spec[k - 3:k + 4].max()
    h = math.sqrt(sum(spec[k * m - 3:k * m + 4].max() ** 2 for m in range(2, upto + 1) if k * m + 4 < len(spec)))
    return 100 * h / fund


def pitch_track(rate, v, window=0.05):
    """The strongest line's frequency in windows half overlapping."""
    n = int(window * rate)
    return np.array([analyse(rate, v[s:s + n], start=0)[0] for s in range(0, len(v) - n, n // 2)])


def osc_triangle(k, vol=0.5):
    """Oscillator k alone into the mixer at vol, its triangle."""
    sets = ["on1=0", "on2=0", "on3=0", "on%d=1" % k, "vol%d=%g" % (k, vol), "wave%d=0" % k]
    return sets + (["osc3kbd=1"] if k == 3 else [])


def c_5_8_signal():
    """SM 5.8: the S-trigger plug in, each oscillator's triangle in turn: 1 +- 3 dB at HIGH OUTPUT."""
    lv = []
    for k in (1, 2, 3):
        rate, v = render(OPEN + osc_triangle(k), key=None, extra=["--strig"])
        lv.append(level(v[int(0.5 * rate):]))
    report("5.8", all(abs(l - 1) <= 3 for l in lv),
           "signal flow, each oscillator's triangle at MIXER 5: %.1f / %.1f / %.1f dB (1 +- 3)" % tuple(lv))


def c_5_10_phones():
    """SM 5.10: the monitor plug half way into PHONES (one side, unloaded), VOLUME full: -1 +- 3 dB."""
    rate, v = render(OPEN + osc_triangle(1) + ["phones=1"], key=None, extra=["--strig", "--phones", "--probe", "phones"])
    lvl = level(v[int(0.5 * rate):])
    report("5.10", abs(lvl + 1) <= 3, "PHONES, its VOLUME full, oscillator 1's triangle: %.1f dB (-1 +- 3)" % lvl)


def c_5_11_low():
    """SM 5.11: LOW MAIN OUTPUT (R57/R58's divider): -30 +- 3 dB."""
    rate, v = render(OPEN + osc_triangle(1), key=None, extra=["--strig", "--probe", "vca@low"])
    lvl = level(v[int(0.5 * rate):])
    report("5.11", abs(lvl + 30) <= 3, "LOW MAIN OUTPUT, oscillator 1's triangle: %.1f dB (-30 +- 3)" % lvl)


def c_5_19_modulation():
    """SM 5.19: FILTER MODULATION on, the MOD wheel up, oscillator 3 the lowest square (RANGE LO,
    FREQUENCY counterclockwise, OSC. 3 CONTROL off, MODULATION MIX at OSC. 3); CUTOFF set for 440 Hz
    while the square is low: at least 2.4 kHz while it is high. The self-oscillating filter's pitch,
    in windows across two of the square's halves (about 2 s each); CUTOFF set in two steps of
    log2(440 / low) octaves at 5.18's octave a division."""
    mod = ["fmod=1", "modmix=0", "osc3kbd=0", "range3=0", "freq3=0", "wave3=3", "on3=0"]
    c = tune_cutoff(440, [])
    for _ in range(3):
        rate, v = render(SELF + ["emphasis=1", "cutoff=%f" % c] + mod, seconds=6.5, extra=["--mod", "1"])
        f = pitch_track(rate, v[int(0.5 * rate):])
        split = math.sqrt(f.min() * f.max())
        low, high = float(np.median(f[f < split])), float(np.median(f[f >= split]))
        if abs(cents(low, 440)) < 5:
            break
        c += math.log2(440 / low) / 10
    report("5.19", abs(cents(low, 440)) < 20 and high >= 2400,
           "FILTER MODULATION by oscillator 3's lowest square, MOD wheel up: %.0f Hz low, %.0f Hz high (440; at least 2400)"
           % (low, high))


# The panel's ATTACK/DECAY TIME scale: its printed marks at their rotations (docs/model.md, "Pots").
TIME_MARKS = [(0.103, "10 ms"), (0.397, "600 ms"), (0.603, "1 s"), (0.866, "10 s"), (1.0, "full")]


def contour_run(which, sets, seconds, off=None):
    """A key held from 0.05 s (to `off`, or the end); the contour's output (fout or lout), volts."""
    off = seconds if off is None else off
    return render(sets, key=None, seconds=seconds,
                  extra=["--note", "19,0.05,%f" % off, "--probe", "fout" if which == "filter" else "lout"])


def contour_times(rate, v):
    """From the key: the time to the peak; from the peak, the times to fall to a half and a tenth of it."""
    pk = int(np.argmax(v))

    def fall(f):
        below = np.where(v[pk:] <= f * v[pk])[0]
        return below[0] / rate if len(below) else float("inf")
    return pk / rate - 0.05, fall(0.5), fall(0.1), float(v[pk])


def contour_check(which, para, sets):
    """SM 5.20 / 5.22, made measurable on the contour's own output (the manual listens to the filter's
    pitch or the loudness): ATTACK rising through the printed scale's marks (DECAY and SUSTAIN 0), the
    time to the peak longer at each, then a sudden fall (under a tenth of the attack at the 1 s
    mark); DECAY likewise (ATTACK 0: a sudden attack, under 20 ms), the fall to a half longer at each; SUSTAIN
    10 with a key held: the contour rises and holds (within 1 % over a second), and with the key let
    go and the DECAY switch off it falls to a tenth within 20 ms ("instantly")."""
    a, d, s = ("fattack", "fdecay", "fsustain") if which == "filter" else ("lattack", "ldecay", "lsustain")
    attacks, falls = [], []
    for (rot, _), seconds in zip(TIME_MARKS, (3, 3, 3, 10, 14)):
        rate, v = contour_run(which, sets + ["%s=%g" % (a, rot), "%s=0" % d, "%s=0" % s], seconds)
        at, _, tenth, _ = contour_times(rate, v)
        attacks.append(at)
        falls.append(tenth)
    sudden = max(falls) < 0.1 * attacks[2]
    decays, quick = [], []
    for (rot, _), seconds in zip(TIME_MARKS, (3, 3, 3, 9, 12)):
        rate, v = contour_run(which, sets + ["%s=0" % a, "%s=%g" % (d, rot), "%s=0" % s], seconds)
        at, half, _, _ = contour_times(rate, v)
        decays.append(half)
        quick.append(at)
    rate, v = contour_run(which, sets + ["%s=0" % a, "%s=0" % d, "%s=1" % s], 3.0, off=2.0)
    held = v[int(1.0 * rate):int(2.0 * rate)]
    flat = (held.max() - held.min()) <= 0.01 * held.mean()
    rel = np.where(v[int(2.0 * rate):] <= 0.1 * held[-1])[0]
    release = rel[0] / rate if len(rel) else float("inf")
    rising = all(y > x for x, y in zip(attacks, attacks[1:]))
    slower = all(y > x for x, y in zip(decays, decays[1:]))
    ok = rising and sudden and slower and max(quick) < 0.02 and flat and release < 0.02
    report(para, ok,
           "%s contour: attack %s s at the marks %s, then falls to a tenth in %.1f ms; decay to a half %s s (attack %.1f ms); "
           "SUSTAIN 10 holds at %.0f %% of the peak, released in %.1f ms"
           % (which, "/".join("%.3g" % t for t in attacks), "/".join(n for _, n in TIME_MARKS), 1000 * max(falls),
              "/".join("%.3g" % t for t in decays), 1000 * max(quick), 100 * held.mean() / v.max(), 1000 * release))
    return ok


def c_5_20_filter_contour():
    """SM 5.20: the S-trigger plug out, CUTOFF -2, AMOUNT OF CONTOUR 3, FILTER SUSTAIN 0."""
    contour_check("filter", "5.20", SELF + ["emphasis=1", "cutoff=%f" % dial5(-2)] + ["amount=0.3"])


def c_5_22_loudness_contour():
    """SM 5.22: CUTOFF fully clockwise, EMPHASIS and AMOUNT 0, oscillator 1 on; then DECAY at the
    scale's 1 s with the DECAY switch on: the note decays gradually after the key is let go (at least
    half the scale's second to a tenth, as the DECAY with the key held, within 10 %)."""
    sets = ["cutoff=1", "emphasis=0", "amount=0", "on1=1", "volume=1"]
    QUIET.append(True)
    ok = contour_check("loudness", "5.22", sets)
    QUIET.pop()
    rate, v = contour_run("loudness", sets + ["lattack=0", "ldecay=0.603", "lsustain=1", "decay=1"], 6.0, off=2.0)
    held = v[int(1.0 * rate):int(2.0 * rate)]
    rel = np.where(v[int(2.0 * rate):] <= 0.1 * held[-1])[0]
    release = rel[0] / rate if len(rel) else float("inf")
    rate, v = contour_run("loudness", sets + ["lattack=0", "ldecay=0.603", "lsustain=0"], 6.0)
    decay = contour_times(rate, v)[2]
    RESULTS.pop()
    report("5.22", ok and release >= 0.5 and abs(release / decay - 1) <= 0.1,
           RESULT_TEXT.pop() + "; DECAY switch on, DECAY at 1 s: released in %.2f s (the decay %.2f s)" % (release, decay))


def c_5_24_noise():
    """SM 5.24: oscillator 1 off, VOLUME full, the S-trigger plug in: the noise at HIGH OUTPUT -65 dB
    at most."""
    rate, v = render(OPEN + ["on1=0"], key=None, extra=["--strig"])
    lvl = level(v[int(0.5 * rate):])
    report("5.24", lvl <= -65, "noise, the VCA open, nothing in the mixer: %.1f dB (-65 at most)" % lvl)


def c_5_26_ext():
    """SM 5.26: a -30 dB 1 kHz sine into EXT. SIGNAL INPUT, the MIXER's EXT on: the OVERLOAD lamp
    lights before any distortion is seen; then the plug out, EXTERNAL INPUT VOLUME where the noise is
    largest: under -45 dB. The lamp's light: its volts past 3 V, where the plugin shows it lit (a fifth
    of its 15 V rating). The distortion it warns of is the pre-amplifier's (the field service manual:
    'the overload light on when external signal levels become excessive'): its THD where the lamp
    lights, under 1 %. HIGH OUTPUT's THD there, printed alongside, is the filter's own input driven
    (docs/service.md, 5.26)."""
    pk = 0.775 * 10 ** (-30 / 20) * math.sqrt(2)
    sets = OPEN + ["on1=0", "onext=1", "hiss=0"]
    extra = ["--strig", "--ext-sine", "%g,1000" % pk]

    def lamp(ev):
        rate, v = render(sets + ["volext=%f" % ev], key=None, seconds=0.6, extra=extra + ["--probe", "lamp"])
        return float(v[int(0.3 * rate):].max())

    ev = bisect(lambda e: lamp(e) >= 3.0, 0.5, 1.0, 9)
    rate, pre = render(sets + ["volext=%f" % ev], key=None, seconds=0.8, extra=extra + ["--probe", "vcf@ext"])
    rate, out = render(sets + ["volext=%f" % ev], key=None, seconds=0.8, extra=extra)
    a = int(0.4 * rate)
    pre_thd, out_thd = thd(rate, pre[a:], 1000), thd(rate, out[a:], 1000)
    noise = []
    for e in np.arange(0.1, 1.001, 0.1):
        rate, v = render(OPEN + ["on1=0", "onext=1", "volext=%f" % e], key=None, extra=["--strig"])
        noise.append(level(v[int(0.5 * rate):]))
    report("5.26", pre_thd < 1 and max(noise) < -45,
           "EXT -30 dB 1 kHz: the lamp lights at EXTERNAL INPUT VOLUME %.2f, the pre-amp's THD %.2f %% (under 1; "
           "HIGH OUTPUT %.1f %%); the mixer's noise at most %.1f dB (under -45)" % (10 * ev, pre_thd, out_thd, max(noise)))


def c_5_37_osc_mod():
    """SM 5.37: oscillator 1 at 2', triangle, OSCILLATOR MODULATION on, the MOD wheel up, oscillator 3
    the lowest square (as 5.36 leaves it), MODULATION MIX at OSC. 3: oscillator 1 moves 13 to 23
    semitones; then oscillator 2 the same."""
    mod = ["oscmod=1", "modmix=0", "osc3kbd=0", "range3=0", "freq3=0", "wave3=3", "on3=0"]
    st = []
    for k in (1, 2):
        sets = OPEN + ["on1=0", "on%d=1" % k, "vol%d=0.5" % k, "range%d=5" % k, "wave%d=0" % k] + mod
        rate, v = render(sets, seconds=6.5, extra=["--mod", "1"])
        f = pitch_track(rate, v[int(0.5 * rate):])
        st.append(12 * math.log2(np.percentile(f, 95) / np.percentile(f, 5)))
    report("5.37", all(13 <= x <= 23 for x in st),
           "OSCILLATOR MODULATION by oscillator 3's lowest square, MOD wheel up: %.1f / %.1f semitones (13-23)" % tuple(st))


def c_5_38_osc_ext():
    """SM 5.38: each oscillator at 2' (oscillator 1 the triangle the manual leaves, 2 and 3 sawtooth)
    on the low A (about 440 Hz), +2.00 V into the rear's OSCILLATOR input: 1760 +- 150 Hz, scaled to
    the oscillator's own start."""
    res = []
    for k in (1, 2, 3):
        sets = OPEN + ["on1=0", "on%d=1" % k, "vol%d=0.5" % k, "range%d=5" % k, "wave%d=2" % k]
        f0 = analyse(*render(sets, key=LOW_A))[0]
        f1 = analyse(*render(sets, key=LOW_A, extra=["--osc-cv", "2.0"]))[0]
        res.append((f0, f1 * 440 / f0))
    report("5.38", all(abs(f - 1760) <= 150 for _, f in res),
           "+2.00 V into OSCILLATOR: " + ", ".join("%.1f Hz -> %.0f Hz at 440" % r for r in res) + " (1760 +- 150)")


CHECKS = [("5.13range", c_5_13_range), ("5.12", c_5_12_regen), ("5.13top", c_5_13_top), ("5.13bottom", c_5_13_bottom),
          ("5.14", c_5_14_scale), ("5.15", c_5_15_third), ("5.16", c_5_16_ext), ("5.17", c_5_17_contour),
          ("5.18", c_5_18_knob), ("5.7", c_5_7_a440), ("5.8", c_5_8_signal), ("5.10", c_5_10_phones),
          ("5.11", c_5_11_low), ("5.19", c_5_19_modulation), ("5.20", c_5_20_filter_contour),
          ("5.22", c_5_22_loudness_contour), ("5.23", c_5_23_loudness), ("5.24", c_5_24_noise),
          ("5.24.1", c_5_24_vca2), ("5.25", c_5_25_vca1), ("5.26", c_5_26_ext), ("5.27", c_5_27_noise),
          ("5.36", c_5_36_wide), ("5.37", c_5_37_osc_mod), ("5.38", c_5_38_osc_ext)]


def main():
    global RENDER
    ap = argparse.ArgumentParser()
    ap.add_argument("--render", default=RENDER)
    ap.add_argument("--only", default="")
    ap.add_argument("--list", action="store_true")
    a = ap.parse_args()
    RENDER = a.render
    if a.list:
        print(" ".join(n for n, _ in CHECKS))
        return
    only = set(a.only.split(",")) if a.only else None
    print("Minimoog service checks (%s)" % RENDER)
    for name, fn in CHECKS:
        if only is None or name in only:
            fn()
    print("%d of %d pass" % (sum(RESULTS), len(RESULTS)))
    sys.exit(0 if all(RESULTS) else 1)


if __name__ == "__main__":
    main()
