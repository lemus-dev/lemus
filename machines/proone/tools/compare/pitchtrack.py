#!/usr/bin/env python3
"""Pitch and level per 20 ms frame of a stretch of a recording: notes, their onsets and lengths.

    pitchtrack.py FILE.wav START END [--min HZ] [--max HZ]
Prints one line per detected note: onset (s), length (s), Hz, note name, level (dBFS).
"""
import sys
import wave

import numpy as np

NAMES = ["C", "C#", "D", "D#", "E", "F", "F#", "G", "G#", "A", "A#", "B"]


def load(path, start, end):
    w = wave.open(path)
    sr, ch = w.getframerate(), w.getnchannels()
    w.setpos(int(start * sr))
    raw = w.readframes(int((end - start) * sr))
    x = np.frombuffer(raw, dtype=np.int16).astype(float).reshape(-1, ch).mean(axis=1) / 32768
    return x, sr


def frame_pitch(x, sr, fmin, fmax):
    x = x - x.mean()
    if np.sqrt(np.mean(x * x)) < 1e-3:
        return 0.0
    n = len(x)
    r = np.fft.irfft(np.abs(np.fft.rfft(x, 2 * n)) ** 2)[:n]
    lo, hi = int(sr / fmax), min(int(sr / fmin), n - 1)
    k = lo + int(np.argmax(r[lo:hi]))
    if r[k] < 0.3 * r[0]:
        return 0.0
    a, b, c = r[k - 1], r[k], r[k + 1]
    d = 0.5 * (a - c) / (a - 2 * b + c)
    return sr / (k + d)


def name(hz):
    m = 69 + 12 * np.log2(hz / 440)
    n = int(round(m))
    return f"{NAMES[n % 12]}{n // 12 - 1}{(m - n) * 100:+.0f}c"


def main():
    path, start, end = sys.argv[1], float(sys.argv[2]), float(sys.argv[3])
    fmin = float(sys.argv[sys.argv.index("--min") + 1]) if "--min" in sys.argv else 40
    fmax = float(sys.argv[sys.argv.index("--max") + 1]) if "--max" in sys.argv else 2000
    x, sr = load(path, start, end)
    hop, win = int(0.01 * sr), int(0.04 * sr)
    track = []
    for i in range(0, len(x) - win, hop):
        seg = x[i:i + win]
        track.append((start + i / sr, frame_pitch(seg, sr, fmin, fmax), 20 * np.log10(np.sqrt(np.mean(seg * seg)) + 1e-9)))
    notes, cur = [], None
    for t, f, db in track:
        if f > 0 and cur and abs(1200 * np.log2(f / cur["f"][-1])) < 40:
            cur["f"].append(f)
            cur["db"].append(db)
            cur["end"] = t
        else:
            if cur and cur["end"] - cur["t"] >= 0.04:
                notes.append(cur)
            cur = {"t": t, "end": t, "f": [f], "db": [db]} if f > 0 else None
    if cur and cur["end"] - cur["t"] >= 0.04:
        notes.append(cur)
    for n in notes:
        hz = float(np.median(n["f"]))
        print(f"{n['t']:8.3f}  {n['end'] - n['t'] + 0.04:6.3f}  {hz:8.2f}  {name(hz):10s} {max(n['db']):6.1f}")


if __name__ == "__main__":
    main()
