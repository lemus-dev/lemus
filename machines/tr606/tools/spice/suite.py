#!/usr/bin/env python3
"""Every TR-606 netlist against ngspice: runs compare_circuit.py on a set of cases (each voice
with a plain and an accented trigger, the hats' choke; the trigger and accent, noise, metal source
and mixer) and summarises the difference per output, in % of the output's range. The snare,
cymbal, hats, metal source and mixer run at 192 kHz, as the board runs them.

    suite.py [--out DIR] [--rate HZ] [--only NAME,...] [--jobs N] [--no-substeps] [--extra "ARGS"]

The trigger edges get 8 substeps, the first 8 quarter steps by backward Euler, as the board does
(--no-substeps leaves them out).
Each case keeps its decks, data and a plot under DIR/<case>/ (default build/tr606/spice).
"""
import argparse
import concurrent.futures as cf
import json
import math
import os
import subprocess
import sys

import numpy as np

HERE = os.path.dirname(os.path.abspath(__file__))
REPO = os.path.normpath(os.path.join(HERE, "../../../.."))
NET = os.path.join(REPO, "machines/tr606/core/netlists")
CMP = os.path.join(HERE, "compare_circuit.py")
PY = sys.executable

E = 1e-7  # edge time: a trigger edge takes well under a microsecond (Circuit::jump)
T = 0.01  # trigger time


def pulse(v, t=T, w=1e-3, base=0.0):
    return [(0, base), (t, base), (t + E, v), (t + w, v), (t + w + E, base)]


def pulses(specs, base=0.0):
    pts = [(0, base)]
    for t, v in specs:
        pts += [(t, base), (t + E, v), (t + 1e-3, v), (t + 1e-3 + E, base)]
    return pts


def hold(v):
    return [(0, v)]


def sines(parts, seconds, step):
    n = int(round(seconds / step)) + 1
    t = np.arange(n) * step
    x = sum(a * np.sin(2 * math.pi * f * t + ph) for f, a, ph in parts)
    return list(zip(t, x))


def square(f, seconds, v=4.7, edge=5e-6):
    pts = [(0, 0.0)]
    per = 1 / f
    k = 1
    while k * per / 2 < seconds:
        t = k * per / 2
        lo, hi = (0.0, v) if k % 2 else (v, 0.0)
        pts += [(t, lo), (t + edge, hi)]
        k += 1
    return pts


def triangle(half_samples, amp, seconds, rate=96000):
    h = half_samples / rate
    n = int(seconds / h) + 2
    return [(0, 0.0)] + [((2 * k + 1) * h / 2, amp if k % 2 == 0 else -amp) for k in range(n)]


def fmt(pts):
    return ",".join(f"{t:.9g},{v:.6g}" for t, v in pts)


WN = [(317, 0.09, 0.0), (1123, 0.09, 1.0), (2203, 0.09, 2.0), (3571, 0.09, 3.0)]
# the metal oscillators (docs/circuit/metal.md)
METAL = {"o1": 202.9, "o2": 440.4, "o3": 627.2, "o4": 246.4, "o5": 308.0, "o6": 367.0}
W = 1.15e-3  # the CPU's trigger (docs/firmware.md)
GROUP = 192000  # the rate the board runs the snare, cymbal, hats, metal source and mixer at (VoiceBoard)


def trigpulse(v, t=T):
    return [(0, 0.0), (t, 0.0), (t + E, v), (t + W, v), (t + W + E, 0.0)]


def biased(pts, dc):
    return [(t, v + dc) for t, v in pts]


def cases():
    C = []

    def add(name, files, seconds, inputs, controls=None, t0=0.0, ttrig=T, rate=None):
        C.append(dict(name=name, files=files, seconds=seconds, inputs=inputs, controls=controls or {}, t0=t0, ttrig=ttrig, rate=rate))

    N, A = 4.76, 14.3  # TRIG plain, and accented at AC LEVEL max (docs/circuit/trig.md)
    D = 6.0            # a data line high (+B)
    for tag, v in (("n", N), ("a", A)):
        add(f"bd_{tag}", "bd", 1.0, {"trig": trigpulse(v), "data": hold(D)})
    add("bd_data_only", "bd", 0.3, {"trig": hold(0), "data": hold(D)})
    sec = 0.5
    wn = biased(sines(WN, sec, 3 / GROUP), 7.5)
    add("sd_n_wn0", "sd", sec, {"trig": trigpulse(N), "data": hold(D), "wn": hold(7.5)}, rate=GROUP)
    for tag, v in (("n", N), ("a", A)):
        add(f"sd_{tag}", "sd", sec, {"trig": trigpulse(v), "data": hold(D), "wn": wn}, rate=GROUP)
    sec = 0.8
    wnt = biased(sines(WN, sec, 6 / 96000), 7.5)
    for tom in ("lt", "ht"):
        other = "ht" if tom == "lt" else "lt"
        for tag, v in (("n", N), ("a", A)):
            add(f"{tom}_{tag}", "toms", sec, {"trig": trigpulse(v), "data" + tom: hold(D), "data" + other: hold(0), "wn": wnt})
    add("toms_both_a", "toms", sec, {"trig": trigpulse(A), "datalt": hold(D), "dataht": hold(D), "wn": wnt})
    # the cymbal and hats: the metal source's bands as triangles on their 7.5 V bias, locked to the grid
    for sec, tag, v in ((1.5, "n", N), (1.5, "a", A)):
        hi = biased(triangle(14, 0.13, sec, GROUP), 7.5)
        lo = biased(triangle(28, 0.13, sec, GROUP), 7.5)
        add(f"cy_{tag}", "cy", sec, {"trig": trigpulse(v), "data": hold(D), "hi": hi, "lo": lo}, rate=GROUP)
    add("cy_n_metal0", "cy", 1.0, {"trig": trigpulse(N), "data": hold(D), "hi": hold(7.5), "lo": hold(7.5)}, rate=GROUP)
    sec = 0.8
    hi = biased(triangle(14, 0.13, sec, GROUP), 7.5)
    for tag, v in (("n", N), ("a", A)):
        add(f"oh_{tag}", "hats", sec, {"trig": trigpulse(v), "dataoh": hold(D), "datach": hold(0), "hi": hi, "tclk": hold(0)}, rate=GROUP)
        add(f"ch_{tag}", "hats", 0.4, {"trig": trigpulse(v), "dataoh": hold(0), "datach": hold(D), "hi": hi[: len(hi) // 2], "tclk": hold(0)},
            rate=GROUP)
    add("oh_choke", "hats", sec, {"trig": pulses([(T, N), (0.1, N)]), "dataoh": [(0, D), (0.05, D), (0.05001, 0)],
                                  "datach": [(0, 0), (0.05, 0), (0.05001, D)], "hi": hi, "tclk": hold(0)}, rate=GROUP)
    for acc in (0.0, 1.0):
        for a in (0, 0.5, 1):
            add(f"trig_acc{acc:.0f}_{a}", "trig", 0.01, {"pulse": [(0, 0), (0.002, 0), (0.002 + E, D), (0.002 + W, D), (0.002 + W + E, 0)],
                                                         "dataac": hold(D * acc)}, {"accent": a}, ttrig=0.002)
    add("metal", "metal", 0.1, {k: square(f, 0.1, 5.0) for k, f in METAL.items()}, rate=GROUP)
    nz = sines([(53, 0.002, 0.0), (1777, 0.002, 1.0), (4111, 0.002, 2.0)], 0.3, 3 / 96000)
    add("noise", "noise", 0.3, {"nz": nz})
    mixin = sines([(55, 0.5, 0.0)], 0.3, 6 / GROUP)
    mixin2 = sines([(1200, 0.3, 0.0), (3300, 0.2, 1.0)], 0.3, 3 / GROUP)
    add("mix", "mix", 0.3, {"bd": mixin, "cy": mixin2, "sd": hold(0), "toms": hold(0), "hats": hold(0)}, rate=GROUP)
    return C


def load(work):
    d = np.genfromtxt(os.path.join(work, "ours.csv"), delimiter=",", names=True)
    names = d.dtype.names[1:]
    raw = np.loadtxt(os.path.join(work, "spice.txt"), skiprows=1)
    return d["time"], {n: d[n] for n in names}, raw[:, 0], {n: raw[:, k + 1] for k, n in enumerate(names)}


def analyse(work, t0, ttrig):
    t, y, ts, ys = load(work)
    res = {}
    w = t >= t0
    for n, v in y.items():
        s = np.interp(t, ts, ys[n])
        d = (v - s)[w]
        sw, vw, tw = s[w], v[w], t[w]
        span = max(np.ptp(sw), 1e-12)
        k = int(np.argmax(np.abs(d)))
        rms = float(np.sqrt(np.mean(d * d)))
        win = {}
        for lab, a, b in (("atk", ttrig, ttrig + 0.005), ("mid", ttrig + 0.005, ttrig + 0.05), ("tail", ttrig + 0.05, 1e9)):
            m = (tw >= a) & (tw < b)
            if m.any():
                win[lab] = float(np.sqrt(np.mean(d[m] ** 2)) / span)
        res[n] = dict(range=float(span), peak_ours=float(np.max(np.abs(vw))), peak_spice=float(np.max(np.abs(sw))),
                      maxd=float(np.max(np.abs(d))), t_maxd=float(tw[k]), rms=rms, rms_rel=rms / span,
                      max_rel=float(np.max(np.abs(d)) / span), sig_rms=float(np.sqrt(np.mean(sw * sw))), win=win)
    return res


# The netlists whose op-amps' poles the voicing board integrates by the trapezoidal rule
# (VoiceBoard, Circuit::setPoleTrap).
POLE_TRAP = set()


def run_case(c, rate, out, plot=True, extra=()):
    work = os.path.join(out, c["name"])
    os.makedirs(work, exist_ok=True)
    args = [PY, CMP, f"models.cir,{c['files']}.cir", "--rate", str(c.get("rate") or rate), "--seconds", str(c["seconds"])]
    for k, v in c["inputs"].items():
        args += ["--input", f"{k}={fmt(v)}"]
    for k, v in c["controls"].items():
        args += ["--control", f"{k}={v}"]
    if c["files"] in POLE_TRAP:
        args += ["--pole-trap"]
    args += list(extra)
    args += ["--keep", work]
    if plot:
        args += ["--plot", os.path.join(work, "plot.png")]
    r = subprocess.run(args, cwd=NET, capture_output=True, text=True)
    with open(os.path.join(work, "compare.txt"), "w") as f:
        f.write(r.stdout + r.stderr)
    if not os.path.exists(os.path.join(work, "spice.txt")):
        return c["name"], dict(error=(r.stdout + r.stderr)[-2000:])
    out = dict(stdout=r.stdout, stderr=r.stderr, res=analyse(work, c["t0"], c["ttrig"]))
    with open(os.path.join(work, "result.json"), "w") as f:
        json.dump(out, f, indent=1)
    return c["name"], out


def main():
    ap = argparse.ArgumentParser()
    ap.add_argument("--out", default=os.path.join(REPO, "..", "build", "tr606", "spice"))
    ap.add_argument("--rate", type=float, default=96000)
    ap.add_argument("--only")
    ap.add_argument("--jobs", type=int, default=4)
    ap.add_argument("--no-substeps", action="store_true")
    ap.add_argument("--extra", default="")
    a = ap.parse_args()
    a.out = os.path.abspath(a.out)  # compare_circuit.py runs in the netlists' folder
    # the board's edges are its trigger and data lines', not the metal squares' or the audio's
    edges = ["--edge-substeps", "8", "--edge-be", "8", "--edge-inputs", "trig,data,datalt,dataht,dataoh,datach,pulse,dataac"]
    extra = ([] if a.no_substeps else edges) + a.extra.split()
    cs = cases()
    if a.only:
        keep = a.only.split(",")
        cs = [c for c in cs if any(c["name"] == k or c["name"].startswith(k + "_") or c["files"] == k for k in keep)]
    results = {}
    with cf.ThreadPoolExecutor(a.jobs) as ex:
        futs = [ex.submit(run_case, c, a.rate, a.out, True, extra) for c in cs]
        for fu in cf.as_completed(futs):
            name, out = fu.result()
            results[name] = out
            if "error" in out:
                print(f"{name}: ERROR {out['error']}", flush=True)
    print(f"\n{'case':20s} {'out':5s} {'peak ours/spice':>16s} {'range':>7s} {'max %':>7s} {'rms %':>7s}")
    for c in cs:
        out = results.get(c["name"], {})
        for n, r in out.get("res", {}).items():
            if r["range"] < 1e-3:
                continue  # an output that isn't sounding in this case
            print(f"{c['name']:20s} {n:5s} {r['peak_ours']:7.3f}/{r['peak_spice']:7.3f} {r['range']:7.3f}"
                  f" {100 * r['max_rel']:7.2f} {100 * r['rms_rel']:7.3f}")


if __name__ == "__main__":
    main()
