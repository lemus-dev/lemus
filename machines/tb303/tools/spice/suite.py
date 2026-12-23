#!/usr/bin/env python3
"""Every block of the voice against the full netlist, with one limit per figure: passes or fails.

Usage (from the machine folder, after building tb303blocks; needs ngspice):
    ../../.venv/bin/python tools/spice/suite.py [--only vco,pitch,vcf,env,vca] [--blocks PATH] [--jobs N]
           [--json OUT.json] [--accept]

The netlists run at the model's 25 C with the data-sheet transistors, the knobs at 0, 0.25, 0.5, 0.75 and 1 (one at
a time from the middle, pairs that act on each other at their corners, everything at once at the top), each pot
placed by its own printed law, never by the model. TM3 is set on the netlist as a technician sets it: to the ring
the model has at CUT OFF's centre. The pitch is read from the sound at the OUTPUT jack, not from the model's own
frequency, at 44.1, 48 and 96 kHz.

A figure fails when it is further from the netlist than its limit (LIMITS). Differences already known and left are in
accepted.json, by figure, with why they are left and each at the size it had when it was accepted: one fails when it
grows by more than a quarter of its limit, and so does a figure without a "why". --accept rewrites the sizes from
this run and keeps the reasons: only after looking at what is in it. SPICE's side is cached in build/tb303-spice (it
follows the netlists' text).

Why it exists: compare_*.py print the two sides and leave the judging to the reader. RESONANCE's wrong load stood in
their output for eleven weeks as "within 0.0-0.5 dB" (docs/improvements.md, 2026-12-23)."""
import hashlib, json, os, subprocess, sys, tempfile
from concurrent.futures import ThreadPoolExecutor
import numpy as np

HERE = os.path.dirname(os.path.abspath(__file__))
REPO = os.path.abspath(os.path.join(HERE, "..", "..", "..", ".."))
CACHE = os.path.join(REPO, "build", "tb303-spice")
ACCEPTED = os.path.join(HERE, "accepted.json")
LIB, BA = os.path.join(HERE, "models-datasheet.lib"), os.path.join(HERE, "ba662.lib")
BLOCKS = os.path.join(REPO, "build", "tb303", "tb303blocks")
FS, FV = 176400, 352800          # the voice's internal rate and its VCO's
OP = (314.0, 0.524)              # Q21's beta and tail current (mA) at the netlist's operating point
GRID = [0, 0.25, 0.5, 0.75, 1.0]

LIMITS = {                       # figure: (limit, unit)
    "vco.level": (0.03, "V"), "vco.harm": (0.3, "dB"), "vco.duty": (0.008, ""), "vco.slide": (0.5, "%"),
    "pitch.sound": (0.5, "cents"),
    "vcf.gain": (0.2, "dB"), "vcf.peakfreq": (15, "cents"), "vcf.peak": (0.25, "dB"),
    "vcf.sawlevel": (0.2, "dB"), "vcf.sawharm": (0.25, "dB"),
    "env.start": (0.5, "ms"), "env.release": (0.5, "ms"), "env.meg": (0.08, "V"), "env.iabc": (0.25, "dB"),
    "env.sweep": (0.02, "V"), "conv.ladder": (25, "cents"), "conv.rest": (10, "cents"),
    "vca.gain": (0.2, "dB"), "vca.swing": (0.2, "V"), "vca.harm": (1, "dB"),
}


def db(a, b):
    return 20 * np.log10(a / b)


def cents(a, b):
    return 1200 * np.log2(a / b)


def taper_a(x):
    return (32.11 ** x - 1) / 31.11


# ---------------------------------------------------------------- the netlists' side
def deck(files, params, body, analysis, outputs):
    text = ("* suite\n.param " + " ".join(f"{k}={v}" for k, v in params.items()) + f"\n.include {LIB}\n"
            + "".join(f".include {os.path.join(HERE, f)}\n" for f in files) + body
            + f"\n.options temp=25\n.control\nset wr_singlescale\noption numdgt=12\n{analysis}\nwrdata OUT {outputs}\nquit\n.endc\n.end\n")
    key = hashlib.md5((text.replace(HERE, "") + "".join(open(os.path.join(HERE, f)).read() for f in [LIB, *files])).encode()).hexdigest()
    path = os.path.join(CACHE, key + ".npy")
    if os.path.exists(path):
        return np.load(path)
    with tempfile.TemporaryDirectory() as t:
        with open(os.path.join(t, "deck.cir"), "w") as fh:
            fh.write(text.replace("OUT", os.path.join(t, "out.txt")))
        r = subprocess.run(["ngspice", "-b", os.path.join(t, "deck.cir")], capture_output=True, text=True)
        if not os.path.exists(os.path.join(t, "out.txt")):
            raise RuntimeError(r.stdout[-1500:] + r.stderr[-1500:])
        d = np.loadtxt(os.path.join(t, "out.txt"))
        part = os.path.join(CACHE, f"{key}.{os.getpid()}.part.npy")
        np.save(part, d)
        os.replace(part, path)
    return d


def spice_vco(hz):
    # the expo current that runs the core at this pitch, a few tries
    current = hz * 1e-8 * 5.3
    for _ in range(4):
        d = deck(["vco.cir"], dict(ichg=f"{current:.7e}", ideal=0, f=hz, treset=1e-6, c17ic=0), "",
                 "tran 0.5u 0.5 0.3 0.5u uic", "v(nsrc) v(nsq)")
        t, s = d[:, 0], d[:, 1]
        mid = 0.5 * (s.min() + s.max())
        k = np.where((s[:-1] < mid) & (s[1:] >= mid))[0]       # the saw rises through its middle only at a reset
        tc = t[k] + (mid - s[k]) / (s[k + 1] - s[k]) * (t[k + 1] - t[k])
        got = 1 / np.mean(np.diff(tc))
        if abs(got / hz - 1) < 3e-5:
            break
        current *= hz / got
    return d, got


def spice_env(knobs, seconds, notes, tm3):
    edge, gate, accent = 1e-5, [(0, 0)], [(0, 0)]
    for i, (on, off, acc) in enumerate(notes):
        gate += [(on, 0), (on + edge, 5.5), (off, 5.5), (off + edge, 0)]
        nxt = notes[i + 1][0] if i + 1 < len(notes) else seconds
        level = 11.85 if acc else 0
        accent += [(on - 0.001, accent[-1][1]), (on - 0.001 + edge, level), (nxt - 0.001, level)]
    pwl = lambda q: " ".join(f"{t:.6f} {v}" for t, v in q)
    c, r, m, d, x = knobs
    return deck(["ba662.lib", "env.cir"], dict(tcut=taper_a(c), tenv=taper_a(m), tdec=taper_a(d), xacc=x, wres=r, tm3=tm3),
                f"Vgate ngate 0 PWL({pwl(gate)})\nVacc nacc 0 PWL({pwl(sorted(set(accent)))})",
                f"tran 10u {seconds} 0 10u", "v(ngi) v(nmeg) i(vabc) v(nw4b) i(vlad)")


# ---------------------------------------------------------------- the voice's side
def ours(mode, args, columns):
    with tempfile.NamedTemporaryFile() as f:
        subprocess.run([BLOCKS, "raw", mode, f.name, ",".join(f"{a:.9g}" for a in args)], capture_output=True, check=True)
        return np.fromfile(f.name).reshape(-1, columns)


def trim_tm3():
    """TM3 on the netlist: the ladder current at CUT OFF's centre, RESONANCE full, the rest down, as the voice has it."""
    knobs, notes = (0.5, 1.0, 0, 0, 0), [(0.05, 0.06, 0)]
    d = ours("env", (*knobs, 0.08, *notes[0]), 6)
    want = float(np.interp(0.045, d[:, 0], d[:, 5]))

    def rest(tm3):
        s = spice_env(knobs, 0.08, notes, round(tm3, 1))
        return float(np.interp(0.045, s[:, 0], s[:, 5]))
    a, b = 9e4, 1.2e5
    ya, yb = rest(a), rest(b)
    for _ in range(5):
        c = a + (np.log(want) - np.log(ya)) * (b - a) / (np.log(yb) - np.log(ya))
        a, ya, moved, b, yb = b, yb, abs(c - b), c, rest(c)
        if moved < 0.5:
            break
    return round(b, 1)


def harmonics(t, x, hz, n):
    """Amplitudes of harmonics 1..n over whole periods."""
    length = np.floor((t[-1] - t[0]) * hz) / hz
    grid = np.linspace(0, length, int(length * 400000), endpoint=False) + t[0]
    y = np.interp(grid, t, x)
    y = y - y.mean()
    w = np.hanning(len(y))
    w = w / w.sum()
    return np.array([2 * abs(np.sum(y * w * np.exp(-2j * np.pi * hz * k * (grid - grid[0])))) for k in range(1, n + 1)])


# ---------------------------------------------------------------- the figures
def vco(hz):
    d = ours("vco", (hz, 0.5, 0.3), 2)
    t = np.arange(len(d)) / FV
    s, got = spice_vco(hz)
    o = {}
    jumps = np.where(np.diff(d[:, 0]) > 1.5)[0]
    jumps = jumps[np.insert(np.diff(jumps) > 2, 0, True)]
    mine = (len(jumps) - 1) / ((jumps[-1] - jumps[0]) / FV)    # over many periods: a reset lands on a whole sample
    n = min(20, int(9000 / hz))
    for c, name in ((0, "saw"), (1, "square")):
        a, b = harmonics(t, d[:, c], mine, n), harmonics(s[:, 0], s[:, 1 + c], got, n)
        for h in range(n):
            if b[h] > 0.3 * b[0] / (h + 1):                    # not where the duty puts a null
                o[f"vco.harm {name} {hz:.0f}Hz h{h + 1}"] = db(a[h], b[h])
        u = np.interp(np.arange(s[0, 0], s[-1, 0], 1 / FV), s[:, 0], s[:, 1 + c])
        a, b = [(np.percentile(x, 97), np.percentile(x, 3)) for x in (d[:, c], u)]
        o[f"vco.level {name} high {hz:.0f}Hz"], o[f"vco.level {name} low {hz:.0f}Hz"] = a[0] - b[0], a[1] - b[1]
        if c:
            o[f"vco.duty {hz:.0f}Hz"] = float(np.mean(d[:, 1] > sum(a) / 2) - np.mean(u > sum(b) / 2))
    return o


def slide():
    cv = ours("slide", (23, 35), 1)[:, 0]
    v0, v1 = 11 / 12, 23 / 12                                  # the CV's codes, volts
    t = np.arange(1, len(cv) + 1) / 44100
    k = (t > 0.002) & (t < 0.08)
    tau = -1 / np.polyfit(t[k], np.log(np.abs(v1 - cv[k]) / (v1 - v0)), 1)[0]
    return {"vco.slide time": 100 * (tau / 22.04e-3 - 1)}      # slide.cir's 22.04 ms


def pitch(note, rate):
    """The pitch of the sound itself against 110 Hz at 2.75 V and an octave a volt: the turn of its fundamental's phase
    from one half of a held note to the other."""
    x = ours("sound", (note, rate, 1.4, 0.5), 1)[:, 0][int(0.3 * rate):]
    hz = 440 * 2 ** ((note - 69) / 12)
    n = int(int(0.5 * hz) / hz * rate)                         # whole periods
    w = np.hanning(n)
    phase = [np.angle(np.sum(x[a:a + n] * w * np.exp(-2j * np.pi * hz * np.arange(a, a + n) / rate))) for a in (0, n)]
    turn = (phase[1] - phase[0] + np.pi) % (2 * np.pi) - np.pi
    return {f"pitch.sound note {note} {rate / 1000:g}kHz": cents(hz + turn / (2 * np.pi) * rate / n, hz)}


def vcf_response(amps, res):
    s = deck(["vcf.cir"], dict(iff=amps, kres=res), "Vin nin 0 DC 8.2 AC 1", "ac dec 60 25 16k", "vdb(nout)")
    x = ours("vcfac", (amps, res, 1.2, 0.6, *OP), 1)[:, 0]
    H, f = np.fft.rfft(np.concatenate([x, np.zeros(len(x))])) / 0.5, np.fft.rfftfreq(2 * len(x), 1 / FS)
    go = 20 * np.log10(np.abs(np.interp(s[:, 0], f, H.real) + 1j * np.interp(s[:, 0], f, H.imag)) + 1e-30)
    gs, o, tag = s[:, 1], {}, f"{amps * 1e6:g}uA RES {res:g}"
    for hz in (30, 60, 100, 250, 600, 1500, 3500, 8000):
        i = np.argmin(abs(s[:, 0] - hz))
        if gs[i] > gs.max() - 50:
            o[f"vcf.gain {hz}Hz {tag}"] = go[i] - gs[i]

    def peak(g):
        i = int(np.argmax(np.where(s[:, 0] > 90, g, -1e9)))
        if not 1 <= i <= len(g) - 2:
            return None
        a, b, c = g[i - 1:i + 2]
        p = 0.5 * (a - c) / (a - 2 * b + c)
        return s[i, 0] * (s[i + 1, 0] / s[i, 0]) ** p, b - 0.25 * (a - c) * p
    if res >= 0.5:
        a, b = peak(go), peak(gs)
        if a and b and b[0] > 120:
            o[f"vcf.peakfreq {tag}"], o[f"vcf.peak {tag}"] = cents(a[0], b[0]), a[1] - b[1]
    return o


def vcf_saw(hz, amps, res):
    s = deck(["vcf.cir"], dict(iff=amps, kres=res), f"Vin nin 0 PULSE(10.85 5.6 0 {1 / hz - 1e-6} 1e-6 0 {1 / hz})\n.ic v(nc17)=8.225",
             "tran 2u 0.9 0.6 2u", "v(nout)")
    d = ours("vcfsaw", (hz, amps, res, 0.9, 0.6, *OP), 1)[:, 0]
    n = min(24, int(8000 / hz))
    a, b = harmonics(np.arange(len(d)) / FS, d, hz, n), harmonics(s[:, 0], s[:, 1], hz, n)
    k = b > b.max() / 100
    level, tag = 10 * np.log10(np.sum(a ** 2) / np.sum(b ** 2)), f"{hz:.0f}Hz {amps * 1e6:g}uA RES {res:g}"
    return {f"vcf.sawlevel {tag}": level, f"vcf.sawharm {tag}": float(np.sqrt(np.mean((db(a[k], b[k]) - level) ** 2)))}


NOTES = [(0.05, 0.17, 0), (0.20, 0.32, 1), (0.35, 0.47, 1), (0.50, 0.56, 0), (0.65, 0.77, 0)]


def env_settings():
    """(CUT OFF, RESONANCE, ENV MOD, DECAY, ACCENT), seconds, notes."""
    out = []
    for i in range(5):
        for v in GRID:
            k = [0.5] * 5
            k[i] = v
            out.append((tuple(k), 1.0, tuple(NOTES)))
    for i, j in ((0, 2), (2, 3), (2, 4), (1, 4), (3, 4), (0, 4)):
        for v, w in ((0, 0), (0, 1), (1, 0), (1, 1), (0.25, 0.75), (0.75, 0.25)):
            k = [0.5] * 5
            k[i], k[j] = v, w
            out.append((tuple(k), 1.0, tuple(NOTES)))
    out += [(k, 1.0, tuple(NOTES)) for k in ((1, 1, 1, 1, 1), (1, 0.5, 1, 0.5, 1), (1, 1, 1, 0.25, 0.75), (0.75, 0.75, 0.75, 0.75, 0.75))]
    out += [((0.5, 0.5, 0.5, d, 0.5), 3.0, ((0.05, 2.5, 0),)) for d in (0, 0.5, 1.0)]
    return list(dict.fromkeys(out))


def env(knobs, seconds, notes, tm3):
    d = ours("env", (*knobs, seconds, *[v for n in notes for v in n]), 6)
    s = spice_env(knobs, seconds, list(notes), tm3)
    t = d[:, 0]
    q = np.column_stack([t] + [np.interp(t, s[:, 0], s[:, k]) for k in range(1, 6)])
    o, tag = {}, "C%g R%g E%g D%g A%g" % knobs
    at = lambda x, c, when: np.interp(when, t, x[:, c])
    if len(notes) > 1:
        o[f"conv.rest {tag}"] = cents(at(d, 5, 0.045), at(q, 5, 0.045))
    for i, (on, off, acc) in enumerate(notes):
        nxt = notes[i + 1][0] if i + 1 < len(notes) else seconds
        name = f"{tag} note {i + 1}{' accent' if acc else ''}"

        def edges(x):                                          # ms: gate to half the VCA current's peak; gate off to a tenth
            w = (t >= on) & (t < nxt)
            y, tt = x[w, 3], t[w]
            z = (tt >= off) & (y < 0.1 * y[tt < off][-1])
            return (tt[np.argmax(y > 0.5 * y.max())] - on) * 1e3, (tt[z][0] - off) * 1e3 if z.any() else np.nan
        a, b = edges(d), edges(q)
        o[f"env.start {name}"] = a[0] - b[0]
        if np.isfinite(a[1]) and np.isfinite(b[1]):
            o[f"env.release {name}"] = a[1] - b[1]
        for ms in (12, 25, 50, 110) if len(notes) > 1 else (25, 100, 300, 800, 2000):
            when = on + ms / 1e3
            if when >= off:
                continue
            o[f"env.meg {name} {ms}ms"] = at(d, 2, when) - at(q, 2, when)
            o[f"env.iabc {name} {ms}ms"] = db(at(d, 3, when), at(q, 3, when))
            o[f"env.sweep {name} {ms}ms"] = at(d, 4, when) - at(q, 4, when)
            o[f"conv.ladder {name} {ms}ms"] = cents(at(d, 5, when), at(q, 5, when))
    return o


def wiper(hz, k):
    """RESONANCE's wiper with its two loads, over VCF OUT (as out.cir has it)."""
    w = 2j * np.pi * hz
    y = 1 / (1 / (w * 1e-6) + 2.2e3 + 94e3) + 1 / (1 / (w * 10e-9) + 100e3 + 2.2e3)
    a, b = 50e3 * (1 - k) + 1, 50e3 * k + 1
    return (1 / a) / (1 / a + 1 / b + y)


def vca_gain(amps, res, volume):
    s = deck(["ba662.lib", "out.cir"], dict(iabc=amps, kres=res, tvol=taper_a(volume)), "Vin nvcf 0 DC 0 AC 1", "ac dec 40 20 16k", "vdb(nout)")
    f, H = s[:, 0], []
    for branch in (0, 1):
        x = ours("out", (branch, 0, 1e-3, 0, amps, volume, 1.6, 0.6), 2)[:, 1]
        F, fr = np.fft.rfft(np.concatenate([x, np.zeros(len(x))])) / 1e-3, np.fft.rfftfreq(2 * len(x), 1 / FS)
        H.append(np.interp(f, fr, F.real) + 1j * np.interp(f, fr, F.imag))
    g = 20 * np.log10(np.abs(H[0] + wiper(f, res) * H[1]))
    return {f"vca.gain {hz}Hz {amps * 1e6:g}uA RES {res:g} VOL {volume:g}": float(g[i] - s[i, 1])
            for hz in (30, 100, 1000, 8000) for i in [int(np.argmin(abs(f - hz)))]}


def vca_tone(volts, amps, volume):
    s = deck(["ba662.lib", "out.cir"], dict(iabc=amps, kres=0.5, tvol=taper_a(volume)), f"Vin nvcf 0 SIN(0 {volts} 200)",
             "tran 2u 0.6 0.5 2u", "v(np8) v(nout)")
    d = ours("out", (2, 200, volts, float(wiper(200.0, 0.5).real), amps, volume, 0.6, 0.5), 2)
    o, tag, t = {}, f"{volts:g}V {amps * 1e6:g}uA VOL {volume:g}", np.arange(len(d)) / FS
    for c, name in ((0, "pin8"), (1, "mixer")):
        x, y = d[:, c] - d[:, c].mean(), s[:, 1 + c]
        u = np.interp(np.linspace(s[0, 0], s[-1, 0], 40000), s[:, 0], y)
        u = u - u.mean()
        o[f"vca.swing {name} top {tag}"], o[f"vca.swing {name} bottom {tag}"] = float(x.max() - u.max()), float(x.min() - u.min())
        a, b = harmonics(t, x, 200, 5), harmonics(s[:, 0], y, 200, 5)
        for h in range(5):
            if b[h] > b[0] / 100:
                o[f"vca.harm {name} h{h + 1} {tag}"] = float(db(a[h], b[h]))
    return o


def jobs(only):
    out = []
    if "vco" in only:
        out += [(vco, (hz,)) for hz in (32.703, 65.406, 130.81, 261.63, 523.25)] + [(slide, ())]
    if "pitch" in only:
        out += [(pitch, (n, 44100)) for n in range(24, 85, 3)] + [(pitch, (n, r)) for r in (48000, 96000) for n in (24, 45, 60, 81)]
    if "vcf" in only:
        out += [(vcf_response, (i, r)) for i in (4e-6, 8e-6, 15e-6, 33e-6, 100e-6, 250e-6) for r in GRID if r < 1 or i < 5e-5]
        out += [(vcf_saw, (65.406, i, r)) for i in (8e-6, 33e-6, 120e-6) for r in (0, 0.5, 0.75, 1.0)]
        out += [(vcf_saw, (261.63, 33e-6, r)) for r in (0, 0.5, 1.0)]
    if "env" in only:
        tm3 = trim_tm3()
        out += [(env, (k, s, n, tm3)) for k, s, n in env_settings()]
    if "vca" in only:
        sets = [(47.8e-6, r, 0.75) for r in GRID] + [(47.8e-6, 0.5, v) for v in (0.25, 0.5, 1.0)]
        sets += [(i, 0.5, 0.75) for i in (5e-6, 20e-6, 100e-6, 170e-6, 300e-6)] + [(47.8e-6, r, v) for r in (0, 1.0) for v in (0.25, 1.0)]
        out += [(vca_gain, x) for x in sets] + [(vca_tone, (a, i, v)) for a in (0.3, 1.0, 3.0) for i, v in ((47.8e-6, 0.75), (170e-6, 0.3), (170e-6, 1.0))]
    return out


def main():
    global BLOCKS
    a = sys.argv[1:]
    opt = lambda f, d: a[a.index(f) + 1] if f in a else d
    BLOCKS = opt("--blocks", BLOCKS)
    only = opt("--only", "vco,pitch,vcf,env,vca").split(",")
    os.makedirs(CACHE, exist_ok=True)
    fig, broken = {}, []

    def one(j):
        try:
            return j[0](*j[1])
        except Exception as e:                                 # a block that can't be read is a failure, not a gap
            return {"!": f"{j[0].__name__}{j[1]}: {str(e)[-300:]}"}
    with ThreadPoolExecutor(int(opt("--jobs", "8"))) as pool:
        for r in pool.map(one, jobs(only)):
            if "!" in r:
                broken.append(r["!"])
            else:
                fig.update({k: float(v) for k, v in r.items()})
    if "--json" in a:
        json.dump(fig, open(opt("--json", ""), "w"), indent=0)
    limit = lambda k: LIMITS[k.split(" ")[0]][0]
    known = json.load(open(ACCEPTED)) if os.path.exists(ACCEPTED) else {}
    if "--accept" in a:
        for name in {k.split(" ")[0] for k in fig}:
            over = {k.split(" ", 1)[1]: round(v, 4) for k, v in sorted(fig.items()) if k.split(" ")[0] == name and abs(v) > limit(k)}
            if over:
                known[name] = {"why": known.get(name, {}).get("why", ""), "points": over}
            else:
                known.pop(name, None)
        with open(ACCEPTED, "w") as fh:
            json.dump(dict(sorted(known.items())), fh, indent=1)
            fh.write("\n")
    accepted = {f"{name} {p}": v for name, q in known.items() for p, v in q["points"].items()}
    failed = 0
    print(f"{'figure':14s} {'limit':>12s} {'points':>6s} {'accepted':>8s} {'failed':>6s}  worst")
    for name, (lim, unit) in LIMITS.items():
        mine = {k: v for k, v in fig.items() if k.split(" ")[0] == name}
        if not mine:
            continue
        # an accepted difference may not grow by a quarter of the limit, nor turn round past the limit itself
        def ok(k, v):
            if not np.isfinite(v):
                return False
            return abs(v) <= lim or (k in accepted and v * accepted[k] > 0 and abs(v) <= abs(accepted[k]) + 0.25 * lim)
        bad = sorted((k for k, v in mine.items() if not ok(k, v)), key=lambda k: -abs(mine[k]))
        worst = max(mine, key=lambda k: abs(mine[k]))
        failed += len(bad)
        print(f"{name:14s} {lim:>6g} {unit:5s} {len(mine):6d} {sum(k in accepted for k in mine):8d} {len(bad):6d}  {mine[worst]:+.3g} {worst.split(' ', 1)[1]}")
        for k in bad[:5]:
            print(f"    FAIL {mine[k]:+.3g} {unit} {k.split(' ', 1)[1]}" + (f" (accepted at {accepted[k]:+.3g})" if k in accepted else ""))
        if len(bad) > 5:
            print(f"    ... and {len(bad) - 5} more")
        if name in known and not known[name]["why"]:
            failed += 1
            print("    FAIL accepted without a reason (accepted.json)")
    # a figure that was accepted and isn't there any more hides nothing, but the list should say what is
    gone = [k for k in accepted if k.split(" ")[0] in {q.split(" ")[0] for q in fig} and abs(fig.get(k, 0)) <= limit(k)]
    if gone:
        print(f"{len(gone)} accepted difference(s) now within the limit: --accept drops them")
    for b in broken:
        print("BROKEN", b)
    print("FAIL" if failed or broken else "PASS")
    sys.exit(1 if failed or broken else 0)


if __name__ == "__main__":
    main()
