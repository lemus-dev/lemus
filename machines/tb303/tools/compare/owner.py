#!/usr/bin/env python3
"""The voice against owners' recordings of lemusdev.org/ro-mono-303/record: the same three patterns
(L long notes, A accents, S bass line) at the page's 17 knob settings, each at 120 and 40 BPM from
a DAW over DIN sync. The first set: TB-303 #275000, sent 2026-11-30
(private/reference/owner-275000, <take>-<bpm>.wav, 32-bit float, 44.1 kHz). The patterns and the
takes' knobs are the page's (website/src/pages/ro-mono-303/record.astro).

Each take is cut on its step grid (the pattern's first onset and the tempo) and every note measured
on its own: its pitch, its harmonics' levels in fixed windows after the onset, and, where
RESONANCE is up, where the resonance stands over time. A render through tb303render plays the
same pattern at the same knobs, at the unit's pitch (TM4 and TM5 fitted to L1), and is measured
the same way.

  owner.py grid                              each take's notes against its step grid (ms)
  owner.py pitch                             each note's pitch (L1, L2): TM4 and TM5 for the renders
  owner.py ring [--top HZ] [--cal N=V ...]   L3-L7: the resonant peak per note and CUT OFF tick, his and ours
  owner.py cutoff [--fit N,N] [--start V,V] [--evals N] [--cal ...]
                                             fit CUT OFF's calibration (default TM3's ring and its share at mid) to L3-L7
  owner.py harm TAKE[,TAKE] [--from MS] [--to MS] [--n N] [--bpm B] [--top HZ] [--cal ...]
                                             each note's level and harmonics, ours - his, level-matched on the first note
  owner.py sweep TAKE[,TAKE] [--every MS] [--ms MS] [--bpm B] [--top HZ] [--cal ...]
                                             the resonant peak through each note, his and ours
  owner.py env [--top HZ] [--cal ...]        E1/E2's C2 against Din Sync's all-100 % / all-50 % C2 and ours
  owner.py accent [--top HZ] [--cal ...]     the accent's lift per ACCENT position: this unit, Din Sync's, ours

Every render is the plugin's unit (--unit, the latest model) with FULL CUT OFF at --top Hz if given
(model 1 shipped 2300; left out, or 0, the unit's own law or --cal's) and TM4/TM5 at this unit's
pitch, unless --cal sets them; VOLUME 10 (OWNER_VOLUME sets it); OWNER_MODEL=N renders model N. Run
with the venv python.
"""
import json, os, subprocess, sys, tempfile
from concurrent.futures import ThreadPoolExecutor
import numpy as np
import soundfile as sf

HERE = os.path.dirname(os.path.abspath(__file__))
ROOT = os.path.normpath(os.path.join(HERE, "../../../.."))
REAL = os.environ.get("OWNER_DIR", os.path.normpath(os.path.join(HERE, "../../private/reference/owner-275000")))
TB303RENDER = os.environ.get("TB303RENDER", next((p for p in (os.path.join(ROOT, "../build/tb303/tb303render_artefacts/Release/tb303render"),
                                                             os.path.join(ROOT, "build/tb303/tb303render_artefacts/Release/tb303render"))
                                                   if os.path.exists(p)), ""))
SR = 44100
VOLUME = float(os.environ.get("OWNER_VOLUME", 1.0))  # the renders' VOLUME knob (his isn't stated)
KNOBS = ["cutoff", "resonance", "envmod", "decay", "accent"]
TEMPI = (120, 40)

# The record page's patterns (website/src/pages/ro-mono-303/record.astro): N a note, T a tie, R a
# rest; each note (MIDI, accent, slide) is the next N. C with neither key is C2 (65.4 Hz).
C1, C2, C3, C4 = 24, 36, 48, 60
PATTERNS = {
    "L": ("NTTTNTTTNTTTNTTT", [(C1, 0, 0), (C2, 0, 0), (C3, 0, 0), (C4, 0, 0)]),
    "A": ("NTRRNTRRNTRRNTRR", [(C2, 0, 0), (34, 1, 0), (C2, 1, 0), (43, 1, 0)]),
    "S": ("NNTNNRNNNTNRNNTN", [(C1, 0, 0), (C2, 0, 1), (39, 0, 0), (C3, 1, 0), (31, 1, 0), (34, 0, 1), (C2, 0, 0),
                              (41, 1, 0), (C2, 1, 1), (C3, 0, 0), (43, 0, 1)]),
}
# The takes: pattern, waveform, CUT OFF, RESONANCE, ENV MOD, DECAY, ACCENT in ticks (0-10).
TAKES = {
    "L1": ("L", "saw", (10, 0, 0, 5, 5)), "L2": ("L", "square", (10, 0, 0, 5, 5)),
    **{f"L{i + 3}": ("L", "saw", (c, 10, 0, 5, 5)) for i, c in enumerate((0, 3, 5, 8, 10))},
    "E1": ("L", "saw", (10, 10, 10, 10, 10)), "E2": ("L", "saw", (5, 5, 5, 5, 5)),
    **{f"A{i + 1}": ("A", "saw", (0, 0, 0, 5, a)) for i, a in enumerate((0, 3, 5, 8, 10))},
    "A6": ("A", "saw", (5, 10, 0, 5, 5)), "A7": ("A", "saw", (5, 10, 0, 5, 10)),
    "S1": ("S", "saw", (5, 5, 5, 5, 5)),
}
# The input gain moved twice during the session (the floor steps -99 / -88 / -95 dBFS), and E1,
# L6 and L7 clip at the interface (negative peaks at -1.0): levels compare within a group only,
# and the clipped takes' harmonics above the resonance don't count.
GAIN_GROUP = {**{t: 0 for t in ("L1", "L2")}, **{t: 1 for t in ("L3", "L4", "L5", "L6", "L7", "E1", "E2", "A1", "A2", "A3")},
              **{t: 2 for t in ("A4", "A5", "A6", "A7", "S1")}}
CLIPPED = ("E1", "L6", "L7")


def notes_of(pattern):
    """[(step, steps held, midi, accent, slide)] for one pass of a pattern."""
    time, notes = PATTERNS[pattern]
    out, k = [], 0
    for s, c in enumerate(time):
        if c != "N":
            continue
        held = 1
        while s + held < 16 and time[s + held] == "T":
            held += 1
        m, a, sl = notes[k]
        out.append((s, held, m, a, sl))
        k += 1
    return out


def step_s(bpm):
    return 60.0 / bpm / 4


def load(path):
    x, sr = sf.read(path, dtype="float64")
    if x.ndim > 1:
        x = x.mean(axis=1)
    assert sr == SR, path
    return x


def real(take, bpm):
    return load(os.path.join(REAL, f"{take}-{bpm}.wav"))


def first_onset(x):
    """The first sample where the 1 ms envelope passes a tenth of the take's peak, less the ms the
    envelope needs to rise there (s)."""
    n = len(x) // 44 * 44
    e = np.abs(x[:n]).reshape(-1, 44).max(axis=1)
    i = int(np.argmax(e > 0.1 * e.max()))
    seg = np.abs(x[max(0, (i - 2) * 44):(i + 2) * 44])
    j = int(np.argmax(seg > 0.1 * e.max()))
    return (max(0, (i - 2) * 44) + j) / SR


def passes(x, bpm, t0):
    return int((len(x) / SR - t0 - 0.05) // (16 * step_s(bpm)))


def onsets(x, bpm, t0, pattern):
    """Each note's onset (s) in every pass, from its step's line: the first sample its envelope
    passes a fifth of the note's peak, searched from 10 ms before the line. Slid-into notes keep
    the line (no new gate)."""
    st = step_s(bpm)
    out = []
    for p in range(passes(x, bpm, t0)):
        row = []
        prev_slide = False
        for s, held, m, a, sl in notes_of(pattern):
            t = t0 + (p * 16 + s) * st
            if prev_slide:
                row.append(t)
            else:
                a0 = int((t - 0.010) * SR)
                seg = np.abs(x[a0:a0 + int(0.06 * SR)])
                k = int(np.argmax(seg > 0.2 * seg.max())) if len(seg) else 0
                row.append((a0 + k) / SR)
            prev_slide = bool(sl)
        out.append(row)
    return np.array(out)


# --- renders -----------------------------------------------------------------------------------

def top_text(top):
    return f"{top:g} Hz" if top else "the unit's own"


def unit_args(top=0.0, cal=()):
    a = ["--unit"] + (["--model", os.environ["OWNER_MODEL"]] if os.environ.get("OWNER_MODEL") else []) + (["--top", f"{top:g}"] if top else [])
    names = {c.split("=")[0] for c in cal}
    for k, v in PITCH_CAL.items():
        if k not in names:
            a += ["--cal", f"{k}={v:.6g}"]
    for c in cal:
        a += ["--cal", c]
    return a


# His unit's pitch from L1 (owner.py pitch): TM4's offset and TM5's width that put our C1-C4 on his.
PITCH_CAL = {"tuneCents": -3.1, "vcoScale": 1.00105}  # C1-C4 within a cent of his (2026-11-30)


def spec(take, bpm, knobs=None, name=None):
    pattern, wave, k = TAKES[take]
    p = {kn: v / 10 for kn, v in zip(KNOBS, k)}
    p.update(knobs or {})
    n_pass = 5 if bpm == 120 else 4
    notes = []
    names = {24: "C-1", 31: "G-1", 34: "A#1", 36: "C-2", 39: "D#2", 41: "F-2", 43: "G-2", 48: "C-3", 60: "C-4"}
    for q in range(n_pass):
        for s, held, m, a, sl in notes_of(pattern):
            notes.append({"line": q * 16 + s, "note": names[m], "len": held - 0.5, "accent": bool(a), "slide": bool(sl)})
    return {"name": name or f"{take}-{bpm}", "bpm": bpm, "lpb": 4, "lines": n_pass * 16,
            "params": {"waveform": int(wave == "square"), "tuning": 0.5, "volume": VOLUME, **p}, "notes": notes}


def render_specs(specs, args, jobs=8):
    """Render specs through tb303render; returns {name: samples}."""
    tmp = tempfile.TemporaryDirectory()

    def run(chunk):
        path = os.path.join(tmp.name, f"specs-{chunk[0]['name']}.json")
        json.dump(chunk, open(path, "w"))
        subprocess.run([TB303RENDER, path, "--out", tmp.name, "--rate", str(SR), *args], check=True, stdout=subprocess.DEVNULL)

    chunks = [c for c in (specs[i::jobs] for i in range(jobs)) if c]
    with ThreadPoolExecutor(jobs) as ex:
        list(ex.map(run, chunks))
    # Half a second of silence in front, as the recordings have, so the first onset has room.
    res = {s["name"]: np.concatenate([np.zeros(SR // 2), load(os.path.join(tmp.name, s["name"] + ".wav"))]) for s in specs}
    tmp.cleanup()
    return res


def render(takes, args, tempi=TEMPI):
    return render_specs([spec(t, b) for t in takes for b in tempi], args)


# --- measurements ------------------------------------------------------------------------------

def harmonics(x, t0, t1, f0, n=40):
    """The complex level of harmonics 1..n of f0 over [t0, t1) s (Hann window), as amplitude."""
    a, b = int(round(t0 * SR)), int(round(t1 * SR))
    seg = x[a:b]
    w = np.hanning(len(seg))
    t = np.arange(len(seg)) / SR
    h = np.arange(1, n + 1)
    h = h[h * f0 < 0.45 * SR]
    ph = np.exp(-2j * np.pi * np.outer(h * f0, t))
    return 2 * np.abs(ph @ (seg * w)) / w.sum()


def pitch_of(x, t0, t1, nominal, span=80):
    """The fundamental (Hz) over [t0, t1): the comb of its first 12 harmonics with the most energy,
    searched within `span` cents of the nominal, refined by a parabola through the best three."""
    def energy(c):
        return float((harmonics(x, t0, t1, nominal * 2 ** (c / 1200), 12) ** 2).sum())
    step = 2.0 if span > 10 else 0.5
    cs = np.arange(-span, span + 1e-9, step)
    e = [energy(c) for c in cs]
    i = int(np.argmax(e))
    c = cs[i]
    for _ in range(2):  # a parabola, then again on a step a quarter as wide
        step /= 4
        y = [energy(c - step), energy(c), energy(c + step)]
        den = y[0] - 2 * y[1] + y[2]
        if den < 0:
            c += float(np.clip(0.5 * step * (y[0] - y[2]) / den, -step, step))
    return nominal * 2 ** (c / 1200)


def midi_hz(m):
    return 440 * 2 ** ((m - 69) / 12)


def note_windows(bpm, held, a_ms, b_ms):
    """[a, b) after the onset, clipped to the gate (half a step before the note's last step ends)."""
    gate = (held - 0.5) * step_s(bpm)
    return a_ms / 1000, min(b_ms / 1000, gate - 0.01)


def resonant_peak(amps, f0, lo=120.0, hi=9000.0):
    """Where the resonance stands from a note's harmonics: their levels with the saw's 1/h undone,
    the strongest's frequency refined by a parabola through its neighbours (log level against
    log frequency), and how far it stands over the median of the harmonics an octave under it (dB)."""
    h = np.arange(1, len(amps) + 1)
    f = h * f0
    w = 20 * np.log10(np.maximum(amps, 1e-12)) + 20 * np.log10(h)
    m = (f >= lo) & (f <= hi)
    if m.sum() < 3:
        return float("nan"), 0.0
    idx = np.where(m)[0]
    i = idx[int(np.argmax(w[idx]))]
    fp = f[i]
    if 0 < i < len(w) - 1:
        y0, y1, y2 = w[i - 1], w[i], w[i + 1]
        x0, x1, x2 = np.log(f[i - 1]), np.log(f[i]), np.log(f[i + 1])
        den = (x0 - x1) * (x0 - x2) * (x1 - x2)
        A = (x2 * (y1 - y0) + x1 * (y0 - y2) + x0 * (y2 - y1)) / den
        B = (x2 * x2 * (y0 - y1) + x1 * x1 * (y2 - y0) + x0 * x0 * (y1 - y2)) / den
        if A < 0:
            xv = -B / (2 * A)
            if x0 <= xv <= x2:
                fp = float(np.exp(xv))
    under = (f > fp / 2.2) & (f < fp / 1.4)
    stand = float(w[i] - np.median(w[under])) if under.sum() >= 1 else 0.0
    return float(fp), stand


def take_notes(x, take, bpm, t0=None):
    """[(pass, note index, onset s, step, held, midi, accent, slide)] for every note of a take."""
    pattern = TAKES[take][0]
    t0 = first_onset(x) if t0 is None else t0
    on = onsets(x, bpm, t0, pattern)
    out = []
    for p in range(on.shape[0]):
        for k, (s, held, m, a, sl) in enumerate(notes_of(pattern)):
            out.append((p, k, on[p, k], s, held, m, a, sl))
    return out


def cents(a, b):
    return 1200 * np.log2(a / b)


def fmt(v, w=6, d=0):
    return " " * (w - 1) + "-" if v is None or not np.isfinite(v) else f"{v:+{w}.{d}f}"


# --- commands ----------------------------------------------------------------------------------

def cmd_grid():
    print("take     bpm  first   passes  onset - grid (ms), per note over the passes: median [min, max]")
    for take in TAKES:
        for bpm in TEMPI:
            x = real(take, bpm)
            t0 = first_onset(x)
            on = onsets(x, bpm, t0, TAKES[take][0])
            st = step_s(bpm)
            grid = np.array([[t0 + (p * 16 + s) * st for s, *_ in notes_of(TAKES[take][0])] for p in range(on.shape[0])])
            d = (on - grid) * 1000
            print(f"{take:6s} {bpm:4d} {t0:6.3f} {on.shape[0]:6d}   " +
                  "  ".join(f"{np.median(c):+5.1f}[{c.min():+4.0f},{c.max():+4.0f}]" for c in d.T))


def measure_pitch(x, take, bpm, a_ms=60, b_ms=400):
    """Each note's pitch (cents from A440 ET), median over the passes."""
    out = {}
    for p, k, t, s, held, m, a, sl in take_notes(x, take, bpm):
        if sl or (k > 0 and notes_of(TAKES[take][0])[k - 1][4]):
            continue
        w0, w1 = note_windows(bpm, held, a_ms, b_ms)
        f = pitch_of(x, t + w0, t + w1, midi_hz(m))
        out.setdefault((k, m), []).append(cents(f, midi_hz(m)))
    return {key: float(np.median(v)) for key, v in out.items()}, {key: float(np.ptp(v)) for key, v in out.items()}


def cmd_pitch():
    print("take bpm   C1      C2      C3      C4     (cents from A440 equal temperament; median over passes, spread)")
    rows = {}
    for take in ("L1", "L2", "L3", "L5", "L7", "E2"):
        for bpm in TEMPI:
            med, spr = measure_pitch(real(take, bpm), take, bpm)
            rows[(take, bpm)] = med
            print(f"{take:4s} {bpm:3d} " + "  ".join(f"{med[k]:+6.1f}({spr[k]:3.1f})" for k in sorted(med)))
    l1 = np.array([[rows[("L1", b)][k] for k in sorted(rows[("L1", b)])] for b in TEMPI]).mean(axis=0)
    octs = np.diff(l1)
    print(f"\nL1 (both tempi): C1-C4 {' '.join(f'{c:+.1f}' for c in l1)} cents; octaves C1-C2 C2-C3 C3-C4: "
          + " ".join(f"{1200 + o:.1f}" for o in octs) + " cents")
    # TM5 width: cents per octave over C1-C4 as a straight line; TM4: the offset at C2.
    slope = np.polyfit(np.arange(4), l1, 1)
    print(f"straight line through C1-C4: {1200 + slope[0]:.2f} cents an octave, C2 at {np.polyval(slope, 1):+.1f} cents")
    # Ours with no TM4/TM5 change.
    r = render_specs([spec("L1", 120, name="ours")], ["--unit", "--top", "2300"])["ours"]
    om, _ = measure_pitch(r, "L1", 120)
    ol = np.array([om[k] for k in sorted(om)])
    print(f"ours as shipped: C1-C4 {' '.join(f'{c:+.1f}' for c in ol)} cents")
    s2 = np.polyfit(np.arange(4), ol, 1)
    width = (1200 + slope[0]) / (1200 + s2[0])
    tune = np.polyval(slope, 1) - np.polyval(s2, 1)
    print(f"-> --cal vcoScale={width:.5f} --cal tuneCents={tune:.2f}  (vcoScale scales the octave; check below)")
    r = render_specs([spec("L1", 120, name="ours")], ["--unit", "--top", "2300", "--cal", f"vcoScale={width:.6g}", "--cal", f"tuneCents={tune:.4g}"])["ours"]
    om, _ = measure_pitch(r, "L1", 120)
    print(f"ours with them:  C1-C4 {' '.join(f'{om[k]:+.1f}' for k in sorted(om))} cents")


def parse(argv):
    top, cal, rest, opts = 0.0, [], [], {}
    i = 0
    while i < len(argv):
        a = argv[i]
        if a == "--top":
            top = float(argv[i + 1]); i += 1
        elif a == "--cal":
            cal.append(argv[i + 1]); i += 1
        elif a.startswith("--"):
            opts[a[2:]] = argv[i + 1]; i += 1
        else:
            rest.append(a)
        i += 1
    return top, cal, rest, opts


# His unit's pitch per note from L1 (owner.py pitch), and ours at PITCH_CAL: renders are searched
# within a few cents of it.
UNIT_CENTS = {24: -5.5, 36: -5.3, 48: -3.4, 60: -1.4}


def ring_table(x, take, bpm, a_ms=40, b_ms=400, n=60, span=80):
    """Per note (k): the resonant peak (Hz) and how far it stands (dB), median over the passes."""
    res = {}
    for p, k, t, s, held, m, a, sl in take_notes(x, take, bpm):
        w0, w1 = note_windows(bpm, held, a_ms, b_ms)
        f0 = pitch_of(x, t + w0, t + w1, midi_hz(m) * 2 ** (UNIT_CENTS.get(m, 0) / 1200), span)
        amps = harmonics(x, t + w0, t + w1, f0, n)
        res.setdefault(k, []).append(resonant_peak(amps, f0))
    return {k: (float(np.median([v[0] for v in vs])), float(np.median([v[1] for v in vs]))) for k, vs in res.items()}



def cmd_ring(top, cal):
    takes = ["L3", "L4", "L5", "L6", "L7"]
    ours = render(takes, unit_args(top, cal))
    print(f"resonant peak, Hz (stands dB): his / ours, cents ours - his.  Ours: FULL CUT OFF {top_text(top)} {' '.join(cal)}")
    print("take tick bpm   " + "   ".join(f"{n:^26s}" for n in ("C1", "C2", "C3", "C4")))
    for take in takes:
        for bpm in TEMPI:
            h = ring_table(real(take, bpm), take, bpm)
            o = ring_table(ours[f"{take}-{bpm}"], take, bpm, span=8)
            print(f"{take:4s} {TAKES[take][2][0]:3d} {bpm:4d}  " + "  ".join(
                f"{h[k][0]:5.0f}({h[k][1]:3.0f}) {o[k][0]:5.0f}({o[k][1]:3.0f}) {cents(o[k][0], h[k][0]):+5.0f}" for k in sorted(h)))


RING_TAKES = ["L3", "L4", "L5", "L6", "L7"]


def ring_cells(tab_his, tab_ours, f0s):
    """(cents ours - his) for the cells both measure: the peak standing 3 dB or more in both, and
    over 1.4 times the note's fundamental in both (under it the comb has nothing to find)."""
    out = []
    for k, (fh, sh) in tab_his.items():
        fo, so = tab_ours[k]
        if sh >= 3 and so >= 3 and fh > 1.4 * f0s[k] and fo > 1.4 * f0s[k]:
            out.append(cents(fo, fh))
    return out


FIT_BOUNDS = {"vcfRingHz": (250, 700), "cutoffTaperMid": (0.03, 0.6), "taperAShape": (0.0, 1.0),
              "cutoffDialLow": (0.0, 0.35), "cutoffDialHigh": (0.75, 1.0)}


def cmd_cutoff(cal, opts):
    """Fit CUT OFF's calibration to his L3-L7 at 120 BPM: the RMS over notes and ticks of the
    resonant peak's distance, ours against his, in cents. --fit names the values (default TM3's
    ring and CUT OFF's own share at mid), --start their starting values."""
    from scipy.optimize import minimize
    names = opts.get("fit", "vcfRingHz,cutoffTaperMid").split(",")
    start = dict(zip(names, [float(v) for v in opts.get("start", "").split(",") if v])) if "start" in opts else {}
    defaults = {"vcfRingHz": 400, "cutoffTaperMid": 0.12, "taperAShape": 1.0, "cutoffDialLow": 0.1, "cutoffDialHigh": 1.0}
    f0s = {k: midi_hz(m) for k, (s, h, m, a, sl) in enumerate(notes_of("L"))}
    his = {t: ring_table(real(t, 120), t, 120) for t in RING_TAKES}
    lo = np.array([FIT_BOUNDS[n][0] for n in names]); hi = np.array([FIT_BOUNDS[n][1] for n in names])
    seen = {}

    def val(x):
        return lo + (hi - lo) * np.clip(x, 0, 1)

    def f(x):
        v = val(x)
        key = tuple(np.round(v, 5))
        if key not in seen:
            c = [f"{n}={vv:.6g}" for n, vv in zip(names, v)] + list(cal)
            ours = render_specs([spec(t, 120) for t in RING_TAKES], unit_args(0, c))
            d, per = [], []
            for t in RING_TAKES:
                cc = ring_cells(his[t], ring_table(ours[f"{t}-120"], t, 120, span=3), f0s)
                d += cc
                per.append(np.mean(cc) if cc else np.nan)
            seen[key] = float(np.sqrt(np.mean(np.square(d))))
            print("  " + " ".join(f"{n} {vv:.4g}" for n, vv in zip(names, v)) + f"  -> {seen[key]:6.1f} cents RMS; mean per tick "
                  + " ".join(fmt(p, 5) for p in per), flush=True)
        return seen[key] + 1e4 * float(np.sum(np.maximum(0, x - 1) ** 2 + np.maximum(0, -x) ** 2))

    x0 = np.array([(start.get(n, defaults[n]) - lo[i]) / (hi[i] - lo[i]) for i, n in enumerate(names)])
    simplex = [x0] + [x0 + 0.12 * np.eye(len(names))[i] * (1 if x0[i] < 0.85 else -1) for i in range(len(names))]
    r = minimize(f, x0, method="Nelder-Mead", options={"xatol": 0.004, "fatol": 0.5, "maxfev": int(opts.get("evals", 50)),
                                                       "initial_simplex": simplex})
    v = val(r.x)
    print("fit: " + " ".join(f"--cal {n}={vv:.5g}" for n, vv in zip(names, v)) + f"   {r.fun:.1f} cents RMS")


def note_harmonics(x, take, bpm, a_ms, b_ms, n=16, span=80):
    """Per note (k): its harmonics 1..n (amplitude) over [a_ms, b_ms) after the onset, the passes'
    power averaged; and the note's power over the window."""
    out = {}
    for p, k, t, s, held, m, a, sl in take_notes(x, take, bpm):
        w0, w1 = note_windows(bpm, held, a_ms, b_ms)
        f0 = pitch_of(x, t + max(w0, 0.03), t + max(w1, 0.08), midi_hz(m) * 2 ** (UNIT_CENTS.get(m, -4) / 1200), span)
        h = harmonics(x, t + w0, t + w1, f0, n)
        seg = x[int((t + w0) * SR):int((t + w1) * SR)]
        out.setdefault(k, []).append((h ** 2, float((seg ** 2).mean())))
    return {k: (np.sqrt(np.mean([v[0] for v in vs], axis=0)), float(np.mean([v[1] for v in vs]))) for k, vs in out.items()}


def db(v):
    return 10 * np.log10(np.maximum(v, 1e-30))


def cmd_harm(takes, top, cal, opts):
    """Each note's harmonics against his, both level-matched on the take's first note over the
    same window (so an accent's lift shows as level)."""
    a_ms, b_ms, n = float(opts.get("from", 10)), float(opts.get("to", 120)), int(opts.get("n", 16))
    tempi = [int(opts["bpm"])] if "bpm" in opts else list(TEMPI)
    ours = render(takes, unit_args(top, cal), tempi)
    print(f"harmonics {a_ms:g}-{b_ms:g} ms after each onset, dB ours - his, level-matched on the take's first note. "
          f"Ours: FULL CUT OFF {top_text(top)} {' '.join(cal)}")
    for take in takes:
        pattern, wave, k = TAKES[take]
        for bpm in tempi:
            hh = note_harmonics(real(take, bpm), take, bpm, a_ms, b_ms, n)
            ho = note_harmonics(ours[f"{take}-{bpm}"], take, bpm, a_ms, b_ms, n, span=8)
            g = db(hh[0][1]) - db(ho[0][1])
            print(f"\n{take} {bpm} BPM  {wave}  CUT RES ENV DEC ACC {' '.join(str(v) for v in k)}")
            print("note        lvl his  ours-his |  " + " ".join(f"{i:>4d}" for i in range(1, n + 1)))
            for kk, (s, held, m, a, sl) in enumerate(notes_of(pattern)):
                if kk not in hh:
                    continue
                lh = db(hh[kk][1]) - db(hh[0][1])
                lo = db(ho[kk][1]) + g - db(hh[0][1])
                d = 20 * np.log10(np.maximum(ho[kk][0], 1e-9)) + g - 20 * np.log10(np.maximum(hh[kk][0], 1e-9))
                his_rel = 20 * np.log10(np.maximum(hh[kk][0], 1e-9) / hh[kk][0].max())
                d = np.where(his_rel > -50, d, np.nan)
                nm = ["C", "C#", "D", "D#", "E", "F", "F#", "G", "G#", "A", "A#", "B"][m % 12] + str(m // 12 - 1)
                print(f"{nm:4s}{'acc' if a else '   '}{' sl' if sl else '   '}  {lh:+6.1f}  {lo - lh:+6.1f}  |  "
                      + " ".join(fmt(v, 4) for v in d[:n]))
                if opts.get("abs"):
                    print(f"{'his, dB re strongest':24s}|  " + " ".join(f"{v:4.0f}" for v in his_rel[:n]))


def sweep_track(x, t, dur, win=0.015, hop=0.005, lo=100.0, hi=8000.0):
    """The resonant peak (Hz) every `hop` s over [t, t+dur): a `win` Hann window, its spectrum
    smoothed over a third of an octave and whitened by the saw's 6 dB an octave."""
    nfft = 1 << 14
    fr = np.fft.rfftfreq(nfft, 1 / SR)
    m = (fr > lo) & (fr < hi)
    f = fr[m]
    lo_i = np.searchsorted(fr, f * 2 ** (-1 / 6)); hi_i = np.searchsorted(fr, f * 2 ** (1 / 6))
    out = []
    n = int(win * SR)
    w = np.hanning(n)
    for j in range(int(dur / hop)):
        a = int((t + j * hop) * SR)
        seg = x[a:a + n]
        if len(seg) < n:
            break
        p = np.abs(np.fft.rfft(seg * w, nfft)) ** 2
        cs = np.concatenate([[0], np.cumsum(p)])
        sm = (cs[hi_i] - cs[lo_i]) / np.maximum(hi_i - lo_i, 1)
        ww = 10 * np.log10(sm + 1e-30) + 20 * np.log10(f)
        out.append(f[int(np.argmax(ww))])
    return np.array(out)


def cmd_sweep(takes, top, cal, opts):
    """The resonant peak's track through each accented (or every) note, his and ours, median over
    the passes; printed every `--every` ms (default 10) for the first `--ms` (default 150)."""
    every, ms = int(opts.get("every", 10)), float(opts.get("ms", 150))
    tempi = [int(opts["bpm"])] if "bpm" in opts else list(TEMPI)
    ours = render(takes, unit_args(top, cal), tempi)
    print(f"resonant peak (Hz) every {every} ms from the onset: his / ours (cents). Ours: FULL CUT OFF {top_text(top)} {' '.join(cal)}")
    for take in takes:
        pattern, wave, k = TAKES[take]
        for bpm in tempi:
            print(f"\n{take} {bpm} BPM  CUT RES ENV DEC ACC {' '.join(str(v) for v in k)}")
            print("note      " + " ".join(f"{i * every:>13d}" for i in range(int(ms / every))))
            tr = {}
            for src, x, sp in (("his", real(take, bpm), 80), ("ours", ours[f"{take}-{bpm}"], 8)):
                for p, kk, t, s, held, m, a, sl in take_notes(x, take, bpm):
                    tr.setdefault((src, kk), []).append(sweep_track(x, t, ms / 1000 + 0.02))
            for kk, (s, held, m, a, sl) in enumerate(notes_of(pattern)):
                h = np.median(tr[("his", kk)], axis=0); o = np.median(tr[("ours", kk)], axis=0)
                nm = ["C", "C#", "D", "D#", "E", "F", "F#", "G", "G#", "A", "A#", "B"][m % 12] + str(m // 12 - 1)
                step = every // 5
                print(f"{nm:4s}{'acc' if a else '   '}  " + " ".join(
                    f"{h[i]:5.0f}/{o[i]:5.0f}{cents(o[i], h[i]):+4.0f}"[:13].rjust(13) for i in range(0, min(len(h), len(o), int(ms / 5)), step)))


DINSYNC = os.path.normpath(os.path.join(HERE, "../../private/reference/dinsync/real"))
ENV_TIMES_MS = (0, 10, 20, 30, 50, 75, 100, 150, 200, 300, 400, 600, 800, 1000, 1200)


def cmd_env(top, cal, opts):
    """E1 and E2's C2 at 40 BPM (a 1.31 s gate) against Din Sync's plain saw C2 at all 100 % and all
    50 % (a 1.32 s gate) and ours: the resonant peak (Hz) through the note."""
    ours = render(["E1", "E2"], unit_args(top, cal), (40,))
    print(f"resonant peak (Hz) through the C2, from its onset (ms). Ours: FULL CUT OFF {top_text(top)} {' '.join(cal)}")
    print(f"{'':22s}" + " ".join(f"{t:>6d}" for t in ENV_TIMES_MS))
    for take, ds in (("E1", "ds-c100-r100-e100-d100-a100-saw"), ("E2", "ds-c050-r050-e050-d050-a050-saw")):
        rows = {}
        for src, x in (("this unit", real(take, 40)), ("ours", ours[f"{take}-40"])):
            tr = [sweep_track(x, t, 1.25, win=0.02, hop=0.005) for p, k, t, *_ in take_notes(x, take, 40) if k == 1]
            rows[src] = np.median(tr, axis=0)
        d = load(os.path.join(DINSYNC, ds + ".wav"))
        rows["Din Sync's unit"] = sweep_track(d, first_onset(d), 1.25, win=0.02, hop=0.005)
        print(take)
        for src, r in rows.items():
            print(f"  {src:20s}" + " ".join(f"{r[t // 5]:6.0f}" if t // 5 < len(r) else "     -" for t in ENV_TIMES_MS))
        for src in ("ours", "Din Sync's unit"):
            r, h = rows[src], rows["this unit"]
            print(f"  {src + ' - this, c':20s}" + " ".join(f"{cents(r[t // 5], h[t // 5]):+6.0f}" if t // 5 < min(len(r), len(h)) else "     -" for t in ENV_TIMES_MS))


def lift_db(x, t_plain, t_acc, ms=150):
    a = x[int(t_plain * SR):int((t_plain + ms / 1000) * SR)]
    b = x[int(t_acc * SR):int((t_acc + ms / 1000) * SR)]
    return db((b ** 2).mean()) - db((a ** 2).mean())


def cmd_accent(top, cal, opts):
    """The accent's lift (dB, the first 150 ms of an accented note against the take's plain C2) at
    each ACCENT position: this unit's A1-A5 (CUT OFF, RESONANCE, ENV MOD 0), Din Sync's set A5 (all
    0, C2 plain then accented), ours at both."""
    ticks = [0, 3, 5, 8, 10]
    print("ACCENT   this unit (A#1 C2 G2, 40 BPM)     ours                      | Din Sync (C2)   ours")
    specs = []
    for i, a in enumerate(ticks):
        specs.append(spec(f"A{i + 1}", 40))
    for pos in (25, 50, 75, 100):
        specs.append({"name": f"ds-{pos}", "bpm": 119, "lpb": 8, "lines": 100,
                      "params": {"waveform": 0, "tuning": 0.5, "volume": 0.6, "cutoff": 0, "resonance": 0, "envmod": 0, "decay": 0, "accent": pos / 100},
                      "notes": [{"line": 4, "note": "C-2", "len": 21}, {"line": 52, "note": "C-2", "len": 21, "accent": True}]})
    ours = render_specs(specs, unit_args(top, cal))
    rows = []
    for i, a in enumerate(ticks):
        take = f"A{i + 1}"
        r = []
        for x in (real(take, 40), ours[f"{take}-40"]):
            tn = take_notes(x, take, 40)
            v = []
            for kk in (1, 2, 3):
                v.append(np.median([lift_db(x, t0, t1) for (p0, k0, t0, *_), (p1, k1, t1, *_) in
                                    zip([n for n in tn if n[1] == 0], [n for n in tn if n[1] == kk])]))
            r.append(v)
        rows.append(f"{a:4d}     " + " ".join(f"{v:+5.1f}" for v in r[0]) + "         " + " ".join(f"{v:+5.1f}" for v in r[1]))
    for i, pos in enumerate((25, 50, 75, 100)):
        d = load(os.path.join(DINSYNC, f"ds-c000-r000-e000-d000-a{pos:03d}-saw.wav"))
        o = ours[f"ds-{pos}"]
        line = 4 * 60 / 119 / 8
        dd = []
        for x in (d, o):
            t1 = first_onset(x)
            seg = np.abs(x[int((t1 + 2.5) * SR):])
            t2 = t1 + 2.5 + int(np.argmax(seg > 0.1 * seg.max())) / SR
            dd.append(lift_db(x, t1, t2))
        rows[i] = rows[i] if i < len(rows) else ""
        print(rows[i] + f"   | {pos:3d} %  {dd[0]:+5.1f}  {dd[1]:+5.1f}")
    print(rows[4])


def main():
    if len(sys.argv) < 2:
        sys.exit(__doc__)
    cmd = sys.argv[1]
    top, cal, rest, opts = parse(sys.argv[2:])
    if cmd == "grid":
        cmd_grid()
    elif cmd == "pitch":
        cmd_pitch()
    elif cmd == "ring":
        cmd_ring(top, cal)
    elif cmd == "cutoff":
        cmd_cutoff(cal, opts)
    elif cmd == "env":
        cmd_env(top, cal, opts)
    elif cmd == "accent":
        cmd_accent(top, cal, opts)
    elif cmd == "harm":
        cmd_harm(rest[0].split(","), top, cal, opts)
    elif cmd == "sweep":
        cmd_sweep(rest[0].split(","), top, cal, opts)
    else:
        sys.exit(__doc__)


if __name__ == "__main__":
    main()
