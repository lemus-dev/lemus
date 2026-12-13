#!/usr/bin/env python3
"""The Matrix-1000 against recordings of real units, per note, and the A/B scenes of them.

    lemus/.venv/bin/python machines/matrix1000/tools/compare/notes.py [BUILD_DIR] [--scenes]

Each clip is a span of a recording where a ROM patch is played (its number on the unit's display,
research.md "Reference"); its notes come from basic-pitch (private/matrix1000/reference/tools/
transcribe.py, amplitude 0.4 or more). Ours plays the same patch (selected by SysEx bank and program
change) and the same notes from the factory state, rendered by matrix1000render, aligned to the clip
within +-60 ms by envelope correlation. Per note, 60-350 ms after its onset: the levels of the first
eight harmonics of the clip's loudest note there, against the fundamental, and the note's level against
the clip's (both normalised to the whole clip, the recording's gain being unknown). --scenes writes each
clip pair as a Lemus AB scene (private/matrix1000/reference/scenes/rom/), the real unit first.
"""
import json
import math
import os
import subprocess
import sys
import tempfile

import numpy as np
import soundfile as sf

HERE = os.path.dirname(os.path.abspath(__file__))
ROOT = os.path.dirname(os.path.dirname(os.path.dirname(os.path.dirname(HERE))))
PRIVATE = os.path.join(os.path.dirname(ROOT), "private", "matrix1000")
args = [a for i, a in enumerate(sys.argv[1:], 1) if not a.startswith("--") and sys.argv[i - 1] != "--patch"]
BUILD = args[0] if args else os.path.join(os.path.dirname(ROOT), "build", "matrix1000")
RENDER = os.path.join(BUILD, "matrix1000render")
SCENES = "--scenes" in sys.argv
FIT_HISTORY = "--fit-history" in sys.argv
# --patch N: that clip alone.
ONLY = int(sys.argv[sys.argv.index("--patch") + 1]) if "--patch" in sys.argv else None
CACHE = os.path.expanduser("~/Library/Application Support/Lemus/matrix1000/factory-r3.ram")  # core/warm.h kFactoryFile
# basic-pitch's own venv (Python 3.11, basic-pitch[onnx]): BASIC_PITCH_PYTHON, else the scratch one.
BP = os.environ.get("BASIC_PITCH_PYTHON", "python3")
TRANSCRIBE = os.path.join(PRIVATE, "reference", "tools", "transcribe.py")

# (video, patch, from, seconds): the span after the patch change, where it is played alone.
CLIPS = [
    ("mBGFXwXAOKQ", 235, 697.0, 8.0),
    ("mBGFXwXAOKQ", 274, 742.0, 8.0),
    ("mBGFXwXAOKQ", 250, 538.0, 8.0),
    ("mBGFXwXAOKQ", 241, 666.0, 8.0),
    ("mBGFXwXAOKQ", 422, 323.0, 8.0),
    ("mBGFXwXAOKQ", 431, 396.0, 8.0),
    ("mBGFXwXAOKQ", 237, 128.5, 8.0),
    ("mBGFXwXAOKQ", 247, 137.5, 8.0),
    ("mBGFXwXAOKQ", 248, 153.5, 8.0),
    ("mBGFXwXAOKQ", 420, 4.5, 8.0),
]
LEAD = 24.0  # ours: boot, patch selected at 4.4 s, the clip's first note from 24 s (room for HIST)
# A voice's two DCOs keep their phase across notes (the firmware reads each counter at a note and
# shortens the first period to carry on from it), so their relative phase at the player's first note
# is what the unit played before. A chord on all six voices of the first note's key HIST seconds before
# it stands for that history; with it the voices' LFOs start elsewhere too, so the notes' delay after
# power-on and HIST are fitted together (--fit-history: the combs the two DCOs make while the first
# note sounds, against the recording's; the delay's envelope correlation). Fitted clips:
# patch -> (delay, HIST). The others keep no history (the first notes after power-on).
FITTED = {235: (1.2, 16.8)}


def notes_of(video, patch, t0, dur, rec=None, sr=48000):
    """The keys played in the clip, from the transcription of the patch's part of the video. A held
    note whose level dips (a pulse width swept to an end, a resonance or VCA LFO) is heard by
    basic-pitch as notes of one pitch end to end: those are tied back into one note, as are notes
    of one pitch whose gap (under 1.5 s) the recording plays through, the pitch's fundamental not
    falling 12 dB below the note's (rec: the video's audio). Notes still sounding at the clip's start are kept,
    from where they began (up to 4 s before). Returns the notes (times from t0, so a held note
    starts before 0) and how far before t0 the first begins."""
    path = os.path.join(PRIVATE, "reference", "youtube", video, f"notes-{patch}.json")
    raw = sorted((n for n in json.load(open(path)) if n[3] >= 0.25 and 24 <= n[2] <= 108), key=lambda n: n[0])

    def level(a, b, m):
        """The note's fundamental over a..b (dB), from 0.2 s pieces: its weakest piece."""
        f0 = 440 * 2 ** ((m - 69) / 12)
        out = []
        for t in np.arange(a, max(a + 1e-3, b - 0.1), 0.1):
            seg = rec[int(t * sr) : int((t + 0.2) * sr)]
            if len(seg) < 64:
                continue
            N = 1 << 16
            X = np.abs(np.fft.rfft(seg * np.hanning(len(seg)), N))
            k = int(round(f0 * N / sr))
            out.append(20 * math.log10(X[max(0, k - 3) : k + 4].max() + 1e-12))
        return min(out) if out else -180

    merged, last = [], {}
    for s, e, m, a in raw:
        k = last.get(m)
        if k is not None:
            ps, pe, _, pa = merged[k]
            gap = s - pe
            tie = gap < 0.03 or (rec is not None and gap < 1.5 and level(pe, s, m) > level(max(ps, pe - 0.3), pe, m) - 12)
            if s >= ps and tie:
                merged[k] = [ps, max(pe, e), m, max(pa, a)]
                continue
        last[m] = len(merged)
        merged.append([s, e, m, a])
    # A note still held at the clip's end is released after it (and after the margin), not at its end.
    out = [(s - t0, min(e, t0 + dur + 0.5) - t0, m, a) for s, e, m, a in merged if a >= 0.4 and t0 - 4 <= s < t0 + dur and e > t0]
    pre = max([0.0] + [-n[0] for n in out])
    return out, pre


MARGIN = 0.1  # rendered before and after the span, so aligning shifts ours without wrapping it round


def render_ours(patch, notes, dur, wav, vels=None, delay=0.0, hist=None, margin=False):
    """delay: the notes that much later after power-on (a free-running LFO's phase, see main); hist:
    the six voices' last notes that long before the first (the DCOs' relative phase, see HIST);
    margin: with MARGIN seconds before and after the span (for align)."""
    lead = LEAD + delay
    midi = [f"4.40:f0 10 06 0a {patch // 100:02x} f7", f"4.45:c0 {patch % 100:02x}"]
    if hist is not None and notes:
        at, key = lead + notes[0][0] - hist, notes[0][2]
        midi += [f"{at:.4f}:90 {key:02x} 40"] * 6 + [f"{at + 0.3:.4f}:80 {key:02x} 40"] * 6
    for i, (s, e, m, a) in enumerate(notes):
        vel = max(1, min(127, int(vels[i] if vels is not None else 40 + 87 * a)))
        midi.append(f"{lead + s:.4f}:90 {m:02x} {vel:02x}")
        midi.append(f"{lead + max(e, s + 0.05):.4f}:80 {m:02x} 40")
    midi.sort(key=lambda x: float(x.split(":")[0]))
    subprocess.run([RENDER, "--ram", CACHE, "--seconds", str(lead + dur + 0.2), "--midi", ";".join(midi), "--from", str(lead - MARGIN),
                    "--wav", wav], check=True, capture_output=True)
    y, sr = sf.read(wav)
    m = int(MARGIN * sr)
    return y[: int(dur * sr) + 2 * m] if margin else y[m : m + int(dur * sr)]


# What basic-pitch heard of each clip's patch playing C4 (2026-11-27 and 2026-12-12, every run alike but
# one: on 2026-12-12 it once heard 422 as 47, a semitone off, and that scene played every note sharp).
# Pinned, so a run can't shift a clip's keys; transposition() asks basic-pitch for patches not here.
HEARD_C4 = {235: 48, 274: 48, 250: 72, 241: 72, 422: 48, 431: 48, 237: 48, 247: 84, 248: 48, 420: 48}


def transposition(patch, tmp):
    """What basic-pitch hears when the patch plays C4 (a patch transposes, or sounds a second
    oscillator a fifth or an octave up): the recording's transcribed notes less this are the keys."""
    if patch in HEARD_C4:
        return HEARD_C4[patch] - 60
    wav = os.path.join(tmp, f"c4-{patch}.wav")
    render_ours(patch, [(0.1, 1.1, 60, 0.8)], 1.6, wav)
    out = os.path.join(tmp, f"c4-{patch}.json")
    subprocess.run([BP, TRANSCRIBE, wav, "0.0", "1.6", out], check=True, capture_output=True)
    heard = [n for n in json.load(open(out)) if n[0] < 0.4]
    if not heard:
        return 0
    return max(heard, key=lambda n: (n[1] - n[0]) * n[3])[2] - 60


def envelope(x, sr, hop=240):
    n = len(x) // hop
    return np.sqrt(np.mean(x[: n * hop].reshape(n, hop) ** 2, axis=1) + 1e-12)


def align(real, ours, sr, margin=0.0):
    """Ours shifted to the clip, by envelope correlation within +-60 ms (5 ms steps), then samples:
    from the margin rendered around it (render_ours(margin=True), margin=MARGIN), else zeros where
    the shift runs past its ends (a wrap would bring its start round to the end)."""
    m = int(margin * sr)
    centre = ours[m : m + len(real)] if m else ours
    er, eo = np.log(envelope(real, sr)), np.log(envelope(centre, sr))
    best, lag = -1e9, 0
    for k in range(-12, 13):
        a, b = (er[k:], eo[: len(eo) - k]) if k >= 0 else (er[: len(er) + k], eo[-k:])
        c = np.corrcoef(a, b)[0, 1]
        if c > best:
            best, lag = c, k
    shift = lag * 240
    if m:
        out = ours[m - shift : m - shift + len(real)]
    else:
        out = np.zeros_like(ours)
        if shift >= 0:
            out[shift:] = ours[: len(ours) - shift]
        else:
            out[:shift] = ours[-shift:]
    return out, shift / sr, best


def combgram(x, sr, f0, seconds):
    """The combs of a held note at f0 (Hz): harmonics 12-60's levels against their eight neighbours'
    median (dB), 100 ms frames every 20 ms over its first `seconds`, smoothed a little (1.5 frames and
    harmonics) so a near miss still counts."""
    from scipy.ndimage import gaussian_filter, median_filter

    x = x[: int(seconds * sr)]
    w, hop, nf = int(0.1 * sr), int(0.02 * sr), 1 << 17
    fr = np.fft.rfftfreq(nf, 1 / sr)
    ks = [int(np.argmin(np.abs(fr - h * f0))) for h in range(1, 61)]
    m = []
    for s in range(0, len(x) - w, hop):
        X = np.abs(np.fft.rfft(x[s : s + w] * np.hanning(w), nf))
        m.append([20 * math.log10(X[k - 6 : k + 7].max() + 1e-9) for k in ks])
    m = np.array(m)
    return gaussian_filter((m - median_filter(m, size=(1, 9), mode="nearest"))[:, 11:], 1.5)


def harmonics(seg, sr, f0, n=8):
    N = 1 << 16
    X = np.abs(np.fft.rfft(seg * np.hanning(len(seg)), N))
    out = []
    for h in range(1, n + 1):
        k = int(round(f0 * h * N / sr))
        if k + 3 >= len(X):
            out.append(np.nan)
            continue
        out.append(20 * math.log10(X[k - 3 : k + 4].max() + 1e-12))
    return np.array(out)


def fit_history(patch, notes, span, real, cut, shift, vels, sr, tmp):
    """The notes' delay after power-on and HIST together (see FITTED): every delay 0-1.5 s (0.1 s) with
    HIST over 3-19 s (0.25 s), then 0.05 s around the three best; the score is the combs' correlation
    while the clip's first note sounds (up to 3.3 s) plus half the envelope correlation."""
    from concurrent.futures import ThreadPoolExecutor

    f0 = 440 * 2 ** ((notes[0][2] + shift - 69) / 12)
    seconds = min(3.3, max(0.5, notes[0][1] - cut / sr))
    ref = combgram(real[cut:], sr, f0, seconds)

    def score(dh):
        d, h = dh
        y = render_ours(patch, notes, span, os.path.join(tmp, f"{patch}-{d:.2f}-{h:.2f}.wav"), vels, d, h, margin=True)
        y, _, c = align(real, y, sr, MARGIN)
        g = combgram(y[cut:], sr, f0, seconds)
        n = min(len(g), len(ref))
        cc = float(np.corrcoef(g[:n].ravel(), ref[:n].ravel())[0, 1])
        return cc + 0.5 * c, cc, c, d, h

    delays = [round(float(d), 1) for d in np.arange(0.0, 1.55, 0.1)]
    with ThreadPoolExecutor(8) as pool:
        rows = list(pool.map(score, [(d, round(float(h), 2)) for h in np.arange(3.0, 19.01, 0.25) for d in delays]))
        near = sorted(rows, reverse=True)[:3]
        grid = {(d, round(float(r[4] + k * 0.05), 2)) for r in near for k in range(-4, 5) for d in delays}
        rows += list(pool.map(score, sorted(grid)))
    best = max(rows)
    print(f"patch {patch}: history fit: delay {best[3]:.1f} s, HIST {best[4]:.2f} s (combs {best[1]:.2f}, envelope {best[2]:.2f}; "
          f"no history, delay 0: combs {score((0.0, 3.0))[1]:.2f})", flush=True)
    return best[3], best[4]


def main():
    rows = []
    scenes_dir = os.path.join(PRIVATE, "reference", "scenes", "rom")
    if SCENES:
        os.makedirs(os.path.join(scenes_dir, "clips"), exist_ok=True)
    with tempfile.TemporaryDirectory() as tmp:
        for i, (video, patch, t0, dur) in enumerate(CLIPS, 1):
            if ONLY is not None and patch != ONLY:
                continue
            x, sr = sf.read(os.path.join(PRIVATE, "reference", "youtube", video, f"{video}.wav"), always_2d=True)
            rec = x.mean(axis=1)
            shift = transposition(patch, tmp)
            found, pre = notes_of(video, patch, t0, dur, rec, sr)
            # Analysed from the first note's start (pre seconds before the clip), so the held notes'
            # velocities are fitted and their envelopes and LFOs run as on the real unit; the scene is
            # the clip itself.
            notes = [(a + pre, b + pre, m - shift, v) for a, b, m, v in found]
            span = pre + dur
            real = rec[int((t0 - pre) * sr) :][: int(span * sr)]
            if not notes:
                print(f"{patch}: no notes")
                continue
            # Velocities: the players' are unknown and most patches route velocity to the VCA (and
            # the filter), so each note's is set to match its level to the real one's (three passes,
            # the clip's overall level matched first), before the brightness is compared.
            vels = [40 + 87 * a for *_, a in notes]
            # A free-running LFO (trigger off) runs from power-on, so its phase at the player's first
            # note is the unit's state, unknown: the notes are started 0-1.5 s later after power-on
            # (0.1 s steps), keeping the delay whose level follows the recording's best.
            cut = int(round(pre * sr))
            hist = None
            if FIT_HISTORY:
                delay, hist = fit_history(patch, notes, span, real, cut, shift, vels, sr, tmp)
            elif patch in FITTED:
                delay, hist = FITTED[patch]
            else:
                delay, best = 0.0, -2.0
                for d in np.arange(0.0, 1.55, 0.1):
                    y = render_ours(patch, notes, span, os.path.join(tmp, f"{patch}.wav"), vels, d)
                    n = min(len(real), len(y))
                    _, _, c = align(real[cut:n], y[cut:n], sr)
                    if c > best + 0.02:
                        delay, best = float(d), c
            for it in range(4):
                ours = render_ours(patch, notes, span, os.path.join(tmp, f"{patch}.wav"), vels, delay, hist, margin=True)
                ours, lag, corr = align(real, ours, sr, MARGIN)
                cut = int(round(pre * sr))  # the level matched over the clip
                g = math.sqrt(np.mean(real[cut:] ** 2) / max(np.mean(ours[cut : len(real)] ** 2), 1e-20))
                if it == 3:
                    break
                for k, (s0, e0, m0, a0) in enumerate(notes):
                    a, b = int((s0 + 0.03) * sr), int((s0 + 0.25) * sr)
                    if b > len(real):
                        continue
                    d = 20 * math.log10(math.sqrt(np.mean((g * ours[a:b]) ** 2) + 1e-12) / math.sqrt(np.mean(real[a:b] ** 2) + 1e-12))
                    vels[k] = min(127.0, max(1.0, vels[k] * 10 ** (-d / 40)))
            harm, lev = [], []
            onsets = sorted(set(round(s, 2) for s, *_ in notes if s >= pre))
            for s in onsets:
                a, b = int((s + 0.06) * sr), int((s + 0.35) * sr)
                if b > len(real):
                    continue
                here = [n for n in notes if abs(n[0] - s) < 0.03]
                m = max(here, key=lambda n: n[3])[2] + shift  # the pitch heard
                f0 = 440 * 2 ** ((m - 69) / 12)
                hr, ho = harmonics(real[a:b], sr, f0), harmonics(g * ours[a:b], sr, f0)
                harm.append((ho - ho[0]) - (hr - hr[0]))
                lev.append(20 * math.log10(math.sqrt(np.mean((g * ours[a:b]) ** 2) + 1e-12) / math.sqrt(np.mean(real[a:b] ** 2) + 1e-12)))
            harm = np.array(harm)
            med = np.nanmedian(harm, axis=0)
            rows.append((patch, len(onsets), corr, lag, med, np.std(lev) if lev else 0))
            print(f"patch {patch} (C4 heard as {60 + shift}): {len(notes)} notes (from {pre:.1f} s before), {len(onsets)} onsets, envelope corr {corr:.2f} (lag {lag * 1000:+.0f} ms, notes {delay:.1f} s later, history {'none' if hist is None else f'{hist:.2f} s before'}); "
                  f"harmonics 2-8 ours-real (median dB): {' '.join(f'{v:+.1f}' for v in med[1:])}; per-note level spread {np.std(lev):.1f} dB")
            if SCENES:
                slug = f"{i:02d}-p{patch}"
                cut = int(round(pre * sr))
                sf.write(os.path.join(scenes_dir, "clips", slug + ".wav"), real[cut:], sr, subtype="FLOAT")
                sf.write(os.path.join(scenes_dir, "clips", slug + "-ob-poly-1000.wav"), g * ours[cut : cut + len(real) - cut], sr, subtype="FLOAT")
                history = "" if hist is None else (
                    f" and the two DCOs' relative phase matched (each voice last played {hist:.2f} s before the first note, "
                    "the unit's history, fitted to the combs the DCOs make)")
                scene = {
                    "name": f"m1k-rom-{slug}",
                    "title": f"Patch {patch}",
                    "bpm": 60,
                    "beats": dur,
                    "tail": 0,
                    "rate": sr,
                    "notes": [],
                    "comment": f"ROM patch {patch}: the real unit ({video} {t0:.1f}-{t0 + dur:.1f} s, black face, mono, direct) and ob-poly-1000 "
                    f"playing the same notes (basic-pitch, amplitude 0.4 or more; a held note's pieces tied, notes held into the clip "
                    f"played from their start) on the same patch from the factory state, a free-running LFO's phase matched (notes "
                    f"{delay:.1f} s later after power-on){history}, aligned "
                    f"({lag * 1000:+.0f} ms) and matched in level over the clip (the recording's gain is unknown). Notes the transcription "
                    f"missed or added differ between the two.",
                    "sources": [
                        {"label": f"real unit ({video})", "audio": f"clips/{slug}.wav", "machine": "matrix1000"},
                        {"label": "ob-poly-1000", "audio": f"clips/{slug}-ob-poly-1000.wav", "machine": "matrix1000"},
                    ],
                }
                json.dump(scene, open(os.path.join(scenes_dir, slug + ".json"), "w"), indent=1)
    if rows:
        allmed = np.nanmedian(np.array([r[4] for r in rows]), axis=0)
        print("\nall clips: harmonics 2-8 ours-real, median dB: " + " ".join(f"{v:+.1f}" for v in allmed[1:]))


if __name__ == "__main__":
    main()
