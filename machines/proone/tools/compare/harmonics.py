#!/usr/bin/env python3
"""Harmonic levels of steady stretches: H2..H6 in dB re H1, per 0.25 s window.

    harmonics.py FILE.wav START END [--float]   (--float: a model render, 32-bit float WAV)
"""
import sys
import wave

import numpy as np


def load(path, start, end, is_float):
    if is_float:
        d = open(path, "rb").read()
        pos, ch, sr, data = 12, 1, 48000, b""
        while pos + 8 <= len(d):  # RIFF chunks: fmt and data, whatever else is there
            cid, size = d[pos:pos + 4], int.from_bytes(d[pos + 4:pos + 8], "little")
            if cid == b"fmt ":
                ch = int.from_bytes(d[pos + 10:pos + 12], "little")
                sr = int.from_bytes(d[pos + 12:pos + 16], "little")
            elif cid == b"data":
                data = d[pos + 8:pos + 8 + size]
            pos += 8 + size + (size & 1)
        x = np.frombuffer(data, dtype=np.float32).astype(float).reshape(-1, ch).mean(axis=1)
        return x[int(start * sr):int(end * sr)], sr
    w = wave.open(path)
    sr, ch = w.getframerate(), w.getnchannels()
    w.setpos(int(start * sr))
    raw = w.readframes(int((end - start) * sr))
    return np.frombuffer(raw, dtype=np.int16).astype(float).reshape(-1, ch).mean(axis=1) / 32768, sr


def main():
    path, start, end = sys.argv[1], float(sys.argv[2]), float(sys.argv[3])
    x, sr = load(path, start, end, "--float" in sys.argv)
    win = int(0.25 * sr)
    for i in range(0, len(x) - win, win):
        seg = x[i:i + win] * np.hanning(win)
        n = 8 * win
        X = np.abs(np.fft.rfft(seg, n))
        f = np.fft.rfftfreq(n, 1 / sr)
        band = (f > 60) & (f < 8000)
        k0 = np.argmax(np.where(band, X, 0))
        f0 = f[k0]
        h = []
        for m in range(1, 7):
            j = np.argmin(np.abs(f - m * f0))
            sl = slice(max(j - 8, 0), j + 9)
            h.append(X[sl].max())
        db = [20 * np.log10(v / h[0] + 1e-12) for v in h[1:]]
        lvl = 20 * np.log10(np.sqrt(np.mean(x[i:i + win] ** 2)) + 1e-12)
        print(f"{start + i / sr:8.2f}  f0 {f0:8.1f}  {lvl:6.1f} dBFS  " + " ".join(f"H{m + 2} {d:6.1f}" for m, d in enumerate(db)))


if __name__ == "__main__":
    main()
