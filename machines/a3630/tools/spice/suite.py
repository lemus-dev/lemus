#!/usr/bin/env python3
"""Each of the 3630's control-path stages against ngspice: the stage as the model computes it
(a3630stages, core/stages.h) and a deck of the same part of the schematic (docs/circuit.md), with the
parts' values as the schematic prints them (not read from core/circuit.h, so a wrong value there
shows). Fails if any output's largest difference passes 1 % of its range; transients are compared
allowing one model sample of time either way (the model steps at its own rate, 96 kHz here as in
the plugin at 48 kHz).

The audio path's parts (the input buffer, the 2150A, the 2252) are checked against their data
sheets by tools/service/check.py instead: they are one op-amp stage each, or a chip with no free
SPICE model.

    suite.py [--build DIR] [--keep]
"""
import argparse
import json
import math
import os
import subprocess
import sys
import tempfile

HERE = os.path.dirname(os.path.abspath(__file__))
LIMIT = 1.0  # % of the output's range
RAIL = 15.0
SPAN_FLOOR = 1.0  # V: a node that barely moves is compared against a volt, not its own range
MODEL_RATE = 96000.0

DIODE = ".model D1N4148 D(Is=2.52n N=1.752)"  # the 1N4148 values core/circuit.h uses [DS]
# An LM339 section wired as a follower (open collector, output fed back to the inverting input): it
# sinks up to 16 mA (typical at 1.5 V) when the output is above the input, and never sources; its
# gain (200 V/mV typical) taken as a 10 uV region.
FOLLOWER = "B{name} {out} vn I = 16m * (1 + tanh((V({out}) - V({inp})) / 10u)) / 2"


def r(v):
    """A resistance that SPICE accepts for a pot's end (0 ohms -> 1 milliohm)."""
    return max(v, 1e-3)


def ngspice(deck, keep, name):
    """Runs a deck; returns the rows wrdata wrote, or for an operating point the printed values by
    name ({"v(w)": ...})."""
    d = tempfile.mkdtemp(prefix="a3630spice-")
    path = os.path.join(d, name + ".cir")
    out = os.path.join(d, name + ".dat")
    with open(path, "w") as f:
        f.write(deck.replace("@OUT@", out))
    res = subprocess.run(["ngspice", "-b", path], capture_output=True, text=True)
    if not os.path.exists(out):
        sys.stderr.write(res.stdout[-3000:] + res.stderr[-3000:])
        raise RuntimeError(f"ngspice wrote nothing for {name}")
    if keep:
        print(f"      deck kept: {path}")
    text = open(out).read()
    if "=" in text:
        vals = {}
        for line in text.splitlines():
            if "=" in line:
                k, v = line.split("=")
                vals[k.strip()] = float(v)
        return vals
    return [[float(x) for x in line.split()] for line in text.splitlines() if line.strip()]


def stages(build, *args):
    out = subprocess.run([os.path.join(build, "a3630stages"), *map(str, args)], capture_output=True, text=True, check=True).stdout
    rows = []
    head = ""
    for line in out.splitlines():
        if line.startswith("#"):
            head = line
            continue
        if line.strip():
            rows.append([float(x) for x in line.split()])
    return head, rows


def pct(a, b, span):
    span = max(span, 1e-9)
    return 100.0 * max(abs(x - y) for x, y in zip(a, b)) / span


def worst_shifted(t_model, model, t_spice, spice, dt):
    """The largest difference, letting each model point match SPICE anywhere within dt of its time."""
    def at(t):
        if t <= t_spice[0]:
            return spice[0]
        if t >= t_spice[-1]:
            return spice[-1]
        lo, hi = 0, len(t_spice) - 1
        while hi - lo > 1:
            mid = (lo + hi) // 2
            if t_spice[mid] <= t:
                lo = mid
            else:
                hi = mid
        f = (t - t_spice[lo]) / (t_spice[hi] - t_spice[lo])
        return spice[lo] + f * (spice[hi] - spice[lo])
    worst = 0.0
    for t, m in zip(t_model, model):
        cands = [at(t - dt), at(t), at(t + dt)]
        lo, hi = min(cands), max(cands)
        e = 0.0 if lo <= m <= hi else min(abs(m - lo), abs(m - hi))
        worst = max(worst, e)
    return worst


# --- the decks -------------------------------------------------------------------------------------

def knee_deck(thr, ratio, soft):
    """U2 (5,6,7) summing the 2252's output (R17) and the THRESHOLD wiper (R18), D8 (R83 across it
    when SOFT), the RATIO pot R120 with R213 across its upper section, U2 (1,2,3) at 1 + R20/R21."""
    up, dn = 6.8e3 + 10e3 * thr, 6.2e3 + 10e3 * (1 - thr)
    lo, hi = 1e3 * ratio, 1e3 * (1 - ratio)
    return f"""* knee
VP vp 0 {RAIL}
VN vn 0 -{RAIL}
RUP vp w {r(up)}
RDN w vn {r(dn)}
V2252 d 0 DC 0
R17 d inv 3k
R18 w inv 100k
R16 inv o7 20k
E7 o7 0 0 inv 1e7
D8 a o7 D1N4148
{"R83 a o7 1k" if soft else ""}
RHI a rw {r(hi)}
R213 a rw 470
RLO rw 0 {r(lo)}
R20 o1 m 2.2k
R21 m 0 1k
E1 o1 0 rw m 1e7
{DIODE}
.control
dc V2252 -1.5 1.5 0.05
wrdata @OUT@ v(o7) v(a) v(o1)
.endc
.end
"""


def ladders_deck():
    """The GAIN REDUCTION ladder (R146 ... R134 from ground, R133 to ground and R135 from V- at its
    top) and the INPUT/OUTPUT ladder (R151 ... R162, R163, R164)."""
    gr = [2e3] * 6 + [6.2e3] * 3 + [10e3] * 3
    io = [680, 560, 1e3, 2e3, 3.3e3, 4.7e3, 3.3e3, 3.9e3, 5.1e3, 6.2e3, 8.2e3, 10e3]
    lines = [f"VN vn 0 -{RAIL}"]
    for tag, chain, rtop, rgnd in (("g", gr, 20e3, 8.2e3), ("i", io, 47e3, 20e3)):
        prev = "0"
        for k, rv in enumerate(chain):
            lines.append(f"R{tag}{k} {prev} {tag}{k} {rv}")
            prev = f"{tag}{k}"
        lines.append(f"R{tag}top vn {prev} {rtop}")
        lines.append(f"R{tag}gnd {prev} 0 {rgnd}")
    nodes = " ".join(f"v(g{k}) v(i{k})" for k in range(12))
    return "* ladders\n" + "\n".join(lines) + f"""
.control
op
print {nodes} > @OUT@
.endc
.end
"""


def gatethr_deck(taper, high):
    """U9 (1,6,7)'s non-inverting input: R85/R86 from V+, R124 (10k A) to the R84/R88 node, R88 from
    the output, which R92 pulls up to V+ (open collector off: OPEN) or the LM339 holds at V- (CLOSE).
    D9 is off once C45 has charged, so the hold network doesn't load the output."""
    out = "RPU vp o 4.7k" if high else f"VO o 0 -14.8\nRPU vp o 4.7k"
    return f"""* gate threshold
VP vp 0 {RAIL}
VN vn 0 -{RAIL}
R85 vp l 10k
R86 l 0 100
RA l w {r(10e3 * taper)}
RB w h {r(10e3 * (1 - taper))}
R84 h vn 8.2k
R88 o h 18k
{out}
.control
op
print v(w) > @OUT@
.endc
.end
"""


def ecnode_deck(out_knob, g, vl):
    """The EC+ node (2150A pin 2): R79 to ground, R80 from U8 (8,9,14) at g, R81 from the OUTPUT wiper
    (R123 10k B across the rails), R30 from node L at vl, R205 to the other channel's node at 0 V."""
    up, dn = 10e3 * (1 - out_knob), 10e3 * out_knob
    return f"""* EC+ node
VP vp 0 {RAIL}
VN vn 0 -{RAIL}
RUP vp w {r(up)}
RDN w vn {r(dn)}
R81 w p 3.3k
VG g 0 {g}
R80 g p 620
VL l 0 {vl}
R30 l p 560
R79 p 0 33
R205 p 0 4.7k
.control
op
print v(p) > @OUT@
.endc
.end
"""


def envelope_deck(peak, att_taper, rel_taper, v1, vg, out_knob=0.5):
    """U2 pin 1 (v1, a step) on through ATTACK (R19 + R121) into C39, the U8 (1,6,7) follower onto C40
    with R78 + R122 to ground, S4 (PEAK: C40's node; RMS: U2 pin 1), the U8 (2,4,5) follower onto
    C71, pulled up through R76 + R75 to the R215/R214 bias, R77 into C37 (node N), the U8 (10,11,13)
    follower pulling N to the R76/R75 tap, the U8 (8,9,14) follower onto C38, R80 into the EC+ node
    with R79, R81 from the OUTPUT wiper, R205 to the other node, and the gate idle: node L (C19) with
    R30 to EC+ and D5 + R32 to U4's output at vg."""
    up, dn = 10e3 * (1 - out_knob), 10e3 * out_knob
    sel = "c40" if peak else "u1"
    return f"""* envelope
VP vp 0 {RAIL}
VN vn 0 -{RAIL}
VU1 u1 0 PWL(0 0 10m 0 10.0001m {v1} 60m {v1} 60.0001m 0)
RATT u1 c39 {470 + 1e6 * att_taper}
C39 c39 0 0.047u
{FOLLOWER.format(name="E", out="c40", inp="c39")}
C40 c40 0 0.47u
RREL c40 0 {30e3 + 2e6 * rel_taper}
R82 c40 x 1meg
VSEL x {sel} 0
{FOLLOWER.format(name="F", out="f", inp="x")}
C71 f 0 0.047u
R76 f tap 1.5k
R75 tap b 3k
R215 b 0 150
R214 vp b 10k
R77 f n 100k
C37 n 0 0.22u
{FOLLOWER.format(name="N", out="n", inp="tap")}
{FOLLOWER.format(name="G", out="g", inp="n")}
C38 g 0 0.047u
R80 g p 620
R79 p 0 33
RUP vp w {r(up)}
RDN w vn {r(dn)}
R81 w p 3.3k
R205 p 0 4.7k
R30 l p 560
C19 l 0 1u
D5 l k D1N4148
R32 k vgn 1k
VGN vgn 0 {vg}
{DIODE}
.options reltol=1e-5 abstol=1e-12 vntol=1e-7
.ic v(c39)=0 v(c40)=0 v(f)=0 v(n)=0 v(g)=0
.control
tran 1u 400m 0 1u uic
linearize
wrdata @OUT@ v(c39) v(c40) v(f) v(n) v(g) v(p)
.endc
.end
"""


def gate_deck(amp, gthr_taper, rate_taper):
    """U4 pin 8 (a 1 kHz burst from 10 to 110 ms) into the full-wave rectifier, U9 (8,9,14) as a
    follower and U9 (10,11,13) with R90/R91 pulling C44 to -|u4|; U9 (1,6,7) comparing it with the
    R124 wiper (open collector: R92 pull-up, R88 back to R124's top); R93 and D9 charging C45, R89 to
    V-, D10 holding it at a diode under ground; U9 (2,4,5) and Q1 holding C20 at ground through R33
    while C45 is above ground (OPEN), R125 + R95/R87 taking it down when not."""
    return f"""* gate detector
VP vp 0 {RAIL}
VN vn 0 -{RAIL}
BU4 u4s 0 V = u(time - 10m) * u(110m - time) * {amp} * sin(2 * 3.14159265358979 * 1000 * (time - 10m))
{FOLLOWER.format(name="Q1", out="q", inp="u4s")}
R90 u4s m 10k
R91 m q 10k
BQ2 q vn I = 16m * (1 + tanh(V(m) / 10u)) / 2
C44 q 0 0.1u
R85 vp l 10k
R86 l 0 100
RA l w {r(10e3 * gthr_taper)}
RB w h {r(10e3 * (1 - gthr_taper))}
R84 h vn 8.2k
R88 o h 18k
R92 vp o 4.7k
EC cmp 0 q w 1
SLOW o vlo cmp 0 SWC
VLO vlo 0 -14.8
R93 o d9 4.7k
D9 d9 k45 D1N4148
C45 k45 0 0.1u
R89 k45 vn 1meg
D10 0 k45 D1N4148
SQ1 c20 r33 k45 0 SWC
R33 r33 0 270
C20 c20 0 1u
RRATE c20 rn {r(1e6 * rate_taper)}
R95 rn vn 10k
R87 rn 0 30k
.model SWC SW(VT=0 VH=0 RON=1 ROFF=1e12)
{DIODE}
.options reltol=1e-5 abstol=1e-12 vntol=1e-7
.ic v(q)=0 v(k45)=@C45@ v(c20)=@C20@
.control
tran 1u 400m 0 1u uic
linearize
wrdata @OUT@ v(q) v(k45) v(c20)
.endc
.end
"""


def gatemix_deck(v_open, v_closed):
    """U4 (5,6,7)'s output stepping from the open level to the closed one at 10 ms and back at 60 ms,
    through D5 and R32 onto C19 (node L), R30 into the EC+ node; the compressor idle (U8 (8,9,14)
    off: C38 and R80 on the node), OUTPUT at its centre."""
    return f"""* gate mix
VP vp 0 {RAIL}
VN vn 0 -{RAIL}
VU4 u4 0 PWL(0 {v_open} 10m {v_open} 10.0001m {v_closed} 60m {v_closed} 60.0001m {v_open})
R32 u4 k 1k
D5 l k D1N4148
C19 l 0 1u
R30 l p 560
R79 p 0 33
R80 g p 620
C38 g 0 0.047u
RUP vp w 5k
RDN w vn 5k
R81 w p 3.3k
R205 p 0 4.7k
{DIODE}
.options reltol=1e-5 abstol=1e-12 vntol=1e-7
.control
tran 1u 200m 0 1u
linearize
wrdata @OUT@ v(l) v(p)
.endc
.end
"""


# --- the cases -------------------------------------------------------------------------------------

def main():
    ap = argparse.ArgumentParser()
    ap.add_argument("--build", default=os.path.join(HERE, "../../../../build/a3630"))
    ap.add_argument("--keep", action="store_true")
    a = ap.parse_args()
    consts = json.loads(subprocess.run([os.path.join(a.build, "a3630stages"), "consts"], capture_output=True, text=True, check=True).stdout)
    taper = consts["taper"]  # the model's A taper at 0, 0.05 ... 1
    bad = 0

    def report(name, worst):
        nonlocal bad
        ok = worst < LIMIT
        bad += not ok
        print(f"{'ok  ' if ok else 'FAIL'}  {name}: largest difference {worst:.3f} % of range")

    # 1. The knee: v2252 -1.5 ... +1.5 V at five THRESHOLD / RATIO / knee settings.
    for thr, ratio, soft in [(0.5, 0.5, False), (0.5, 0.5, True), (0.0, 1.0, False), (1.0, 0.2, True), (0.3, 0.8, False)]:
        _, m = stages(a.build, "knee", thr, ratio, int(soft))
        s = ngspice(knee_deck(thr, ratio, soft), a.keep, "knee")
        # wrdata: x v(o7) x v(a) x v(o1)
        worst = 0.0
        for col, mi in ((1, 1), (3, 2), (5, 3)):
            sv = [row[col] for row in s]
            mv = [row[mi] for row in m]
            worst = max(worst, pct(mv, sv, max(sv) - min(sv)))
        report(f"knee: THRESHOLD {thr} RATIO {ratio} {'soft' if soft else 'hard'} (U2 pin 7, node A, U2 pin 1)", worst)

    # 2. The LED ladders' taps.
    _, m = stages(a.build, "ladders")
    s = ngspice(ladders_deck(), a.keep, "ladders")
    worst = 0.0
    for col, tag in ((0, "g"), (1, "i")):
        sv = [s[f"v({tag}{k})"] for k in range(12)]
        mv = [row[col] for row in m]
        worst = max(worst, pct(mv, sv, max(sv) - min(sv)))
    report("GAIN REDUCTION and INPUT/OUTPUT ladders (24 taps)", worst)

    # 3. The gate comparator's threshold, its output high (OPEN) and low, at each 1/20 of R124.
    mv, sv = [], []
    for k in range(21):
        knob = k / 20
        _, m = stages(a.build, "gatethr", knob)
        t, hi, lo = m[0]
        for high, mval in ((True, hi), (False, lo)):
            mv.append(mval)
            sv.append(ngspice(gatethr_deck(t, high), a.keep, "gatethr")["v(w)"])
    report("gate THRESHOLD comparator (R124 wiper, output high and low, 21 settings)", pct(mv, sv, max(sv) - min(sv)))

    # 4. The EC+ node at the OUTPUT knob's ends and centre, the compressor's follower and node L.
    mv, sv = [], []
    for out_knob in (0.0, 0.25, 0.5, 0.75, 1.0):
        for g, vl in ((0.0, 0.0), (-2.0, 0.0), (-6.0, -3.0), (0.0, -8.0)):
            _, m = stages(a.build, "ecnode", out_knob, g, vl)
            mv.append(m[0][0])
            sv.append(ngspice(ecnode_deck(out_knob, g, vl), a.keep, "ecnode")["v(p)"])
    report("EC+ node (5 OUTPUT settings x 4 control states)", pct(mv, sv, max(sv) - min(sv)))

    # 5. The envelope: a step on U2 pin 1, attack and release, PEAK and RMS.
    dt = 1 / MODEL_RATE
    for peak, att, rel, v1 in [(True, 0.0, 0.0, -3.0), (True, 0.5, 0.5, -3.0), (True, 0.3, 0.2, -8.0), (False, 0.0, 0.0, -3.0), (False, 0.5, 1.0, -1.0)]:
        head, m = stages(a.build, "envelope", int(peak), att, rel, v1, "--rate", MODEL_RATE)
        vg = float(head.split("vg ")[1].rstrip(")"))
        s = ngspice(envelope_deck(peak, taper_at(taper, att), taper_at(taper, rel), v1, vg), a.keep, "envelope")
        ts = [row[0] for row in s]
        tm = [row[0] for row in m]
        worst = 0.0
        names = ["C39", "C40", "F", "N", "G", "EC+"]
        detail = []
        for k, nm in enumerate(names):
            sv = [row[2 * k + 1] for row in s]
            mvv = [row[k + 1] for row in m]
            w = 100 * worst_shifted(tm, mvv, ts, sv, dt) / max(max(sv) - min(sv), 1e-9)
            detail.append(f"{nm} {w:.2f}")
            worst = max(worst, w)
        report(f"envelope: {'PEAK' if peak else 'RMS'} ATTACK {att} RELEASE {rel}, U2 pin 1 to {v1} V ({', '.join(detail)} %)", worst)

    # 6. The gate's detector: bursts above and below the threshold, fast and slow RATE.
    for amp, gthr, grate in [(11.0, 1.0, 0.0), (8.0, 1.0, 0.5), (3.0, 0.5, 1.0), (1.0, 0.3, 0.2), (0.5, 0.15, 0.0)]:
        head, m = stages(a.build, "gate", amp, gthr, grate, "--rate", MODEL_RATE)
        c20_0 = m[0][3]
        deck = gate_deck(amp, taper_at(taper, gthr), taper_at(taper, grate)).replace("@C20@", f"{c20_0}").replace("@C45@", f"{m[0][2]}")
        s = ngspice(deck, a.keep, "gate")
        ts = [row[0] for row in s]
        tm = [row[0] for row in m]
        worst = 0.0
        detail = []
        for k, nm in enumerate(["C44", "C45", "C20"]):
            sv = [row[2 * k + 1] for row in s]
            mvv = [row[k + 1] for row in m]
            w = 100 * worst_shifted(tm, mvv, ts, sv, dt) / max(max(sv) - min(sv), SPAN_FLOOR)
            detail.append(f"{nm} {w:.2f}")
            worst = max(worst, w)
        report(f"gate detector: {amp} V burst, THRESHOLD {gthr}, RATE {grate} ({', '.join(detail)} %)", worst)

    # 7. The gate's mix into EC+: U4 steps closed and open.
    head, m = stages(a.build, "gatemix", "--rate", MODEL_RATE)
    v_open = float(head.split("open ")[1].split()[0])
    v_closed = float(head.split("closed ")[1].rstrip(")"))
    s = ngspice(gatemix_deck(v_open, v_closed), a.keep, "gatemix")
    ts = [row[0] for row in s]
    tm = [row[0] for row in m]
    worst = 0.0
    detail = []
    for k, nm in enumerate(["L", "EC+"]):
        sv = [row[2 * k + 1] for row in s]
        mvv = [row[k + 1] for row in m]
        w = 100 * worst_shifted(tm, mvv, ts, sv, dt) / max(max(sv) - min(sv), 1e-9)
        detail.append(f"{nm} {w:.2f}")
        worst = max(worst, w)
    report(f"gate mix: U4 {v_open:.3f} -> {v_closed:.3f} V and back ({', '.join(detail)} %)", worst)

    print("all match ngspice" if bad == 0 else f"{bad} failed")
    sys.exit(1 if bad else 0)


def taper_at(table, knob):
    """The model's A taper (from a3630stages consts, every 1/20) at a knob position."""
    x = knob * 20
    k = min(int(x), 19)
    return table[k] + (x - k) * (table[k + 1] - table[k])


if __name__ == "__main__":
    main()
