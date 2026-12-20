"""Builds the A/B scenes of the RY30 recordings against the plugin: each a stretch of a demo song or a
preset pattern, which the firmware plays as the real unit did.

For each scene: a plugin state with the song or pattern started (ry30plugintest --make-state, and
for a later stretch of a song, run on to it), our render of it (lemus-render), its place in the
recording found by band-envelope correlation inside the chapter and refined to the sample by the
waveforms, and that stretch of the recording cut out next to the scene.

  python scenes.py PLUGINTEST RENDER SOURCES REF.wav OUTDIR [NAME...]

OUTDIR gets <name>.json, states/<name>.state and audio/<name>-real.wav. The recording is the
"ALL THE PATTERNS" video (aVtCQr4a-nI): both demo songs, then most presets in turn.
"""
import json
import os
import subprocess
import sys
import numpy as np
import soundfile as sf
from scipy import signal

SR = 48000
HOP = 480

# name: (keys, run on after START in s, length in s, (the recording's window to search for the start,
# and optionally where its chapter ends: the cut stops 0.2 s before) in s, about)
DEMO1, DEMO2 = 7.6, 145.0
SCENES = {
    'demo1-intro': ('SONG,2,0,START', 0.0, 14.0, (DEMO1 - 2, DEMO1 + 6), 'Demo song 1 from its start: the noise swell and its filter, the first bars'),
    'demo1-a': ('SONG,2,0,START', 20.0, 16.0, (DEMO1 + 16, DEMO1 + 24), 'Demo song 1 from 20 s'),
    'demo1-b': ('SONG,2,0,START', 62.0, 16.0, (DEMO1 + 58, DEMO1 + 66), 'Demo song 1 from 62 s'),
    'demo1-c': ('SONG,2,0,START', 110.0, 16.0, (DEMO1 + 106, DEMO1 + 114), 'Demo song 1 from 110 s'),
    'demo2-intro': ('SONG,2,1,START', 0.0, 16.0, (DEMO2 - 2, DEMO2 + 14), 'Demo song 2 from its start'),
    'demo2-a': ('SONG,2,1,START', 50.0, 16.0, (DEMO2 + 46, DEMO2 + 66), 'Demo song 2 from 50 s'),
    'demo2-b': ('SONG,2,1,START', 100.0, 16.0, (DEMO2 + 96, DEMO2 + 116), 'Demo song 2 from 100 s'),
    'p100-funk1v': ('PATTERN,1,0,0,START', 0.0, 8.0, (296, 313, 312), 'Preset 100 Funk1V, 95 bpm'),
    'p106-tek1v': ('PATTERN,1,0,6,START', 0.0, 6.0, (355, 364, 363), 'Preset 106 Tek1 V, 120 bpm'),
    'p112-euro1v': ('PATTERN,1,1,2,START', 0.0, 7.0, (403, 414, 413), 'Preset 112 Euro1V, 115 bpm'),
    'p118-hous1v': ('PATTERN,1,1,8,START', 0.0, 7.0, (448, 458, 457), 'Preset 118 Hous1V, 123 bpm'),
    'p124-hous3v': ('PATTERN,1,2,4,START', 0.0, 8.0, (495, 507, 506), 'Preset 124 Hous3V, 93 bpm'),
    'p127-dancev': ('PATTERN,1,2,7,START', 0.0, 7.0, (526, 536, 535), 'Preset 127 DanceV, 113 bpm'),
    'p128-rock1v': ('PATTERN,1,2,8,START', 0.0, 7.0, (534, 545, 544), 'Preset 128 Rock1V, 160 bpm'),
    'p134-metalv': ('PATTERN,1,3,4,START', 0.0, 9.0, (585, 599, 598), 'Preset 134 MetalV, 164 bpm'),
    'p140-rb1v': ('PATTERN,1,4,0,START', 0.0, 7.0, (632, 643, 642), 'Preset 140 R&B1 V, 98 bpm'),
    'p146-shuf1v': ('PATTERN,1,4,6,START', 0.0, 10.0, (692, 707, 706), 'Preset 146 Shuf1V, 136 bpm'),
    'p155-fusiov': ('PATTERN,1,5,5,START', 0.0, 12.0, (776, 793, 792), 'Preset 155 FusioV, 114 bpm'),
    'p175-jazz1v': ('PATTERN,1,7,5,START', 0.0, 6.0, (960, 970, 969), 'Preset 175 Jazz1V, 196 bpm'),
    'p181-regg1v': ('PATTERN,1,8,1,START', 0.0, 5.0, (1004, 1013, 1012), 'Preset 181 Regg1V, 124 bpm'),
    'p187-latn1v': ('PATTERN,1,8,7,START', 0.0, 4.0, (1054.2, 1056.2, 1060), 'Preset 187 Latn1V, 118 bpm'),
    'p199-songoc': ('PATTERN,1,9,9,START', 0.0, 7.0, (1114, 1132, 1131), 'Preset 199 SongoC, 108 bpm'),
}

EDGES = np.geomspace(80, 11000, 17)


def bands(x):
    f, t, Z = signal.stft(x, SR, nperseg=2048, noverlap=2048 - HOP, boundary=None, padded=False)
    p = np.abs(Z) ** 2
    out = np.zeros((len(EDGES) - 1, p.shape[1]))
    for i, (lo, hi) in enumerate(zip(EDGES[:-1], EDGES[1:])):
        out[i] = p[(f >= lo) & (f < hi)].sum(0)
    b = 10 * np.log10(out + 1e-14)
    return b - b.mean(1, keepdims=True)


def locate(ours, ref, w0, w1):
    """The recording sample where our render's first sample falls, searched in [w0, w1] s."""
    seg = ref[int(max(0, w0) * SR):int(w1 * SR) + len(ours)]
    bo, br = bands(ours), bands(seg)
    n = bo.shape[1]
    best = (0, -2.0)
    for lag in range(0, br.shape[1] - n):
        r = br[:, lag:lag + n]
        r = r - r.mean(1, keepdims=True)
        c = (bo * r).sum() / (np.linalg.norm(bo) * np.linalg.norm(r) + 1e-9)
        if c > best[1]:
            best = (lag, c)
    coarse = int(max(0, w0) * SR) + best[0] * HOP
    # to the sample: the waveforms' cross-correlation within +-15 ms, over the first 4 s
    sos = signal.butter(4, 150, 'hp', fs=SR, output='sos')
    a = signal.sosfilt(sos, ours[:4 * SR])
    span = int(0.015 * SR)
    b = signal.sosfilt(sos, ref[coarse - span:coarse + span + len(a)])
    c = signal.correlate(b, a, mode='valid')
    fine = coarse - span + int(np.argmax(c))
    return fine, best[1]


def main():
    plugintest, render, sources, ref_path, outdir = sys.argv[1:6]
    only = sys.argv[6:]
    os.makedirs(os.path.join(outdir, 'states'), exist_ok=True)
    os.makedirs(os.path.join(outdir, 'audio'), exist_ok=True)
    tmp = os.path.join(outdir, '.render')
    os.makedirs(tmp, exist_ok=True)
    ref, sr = sf.read(ref_path, dtype='float32', always_2d=True)
    mono = ref.mean(1)
    for name, (keys, runon, length, window, about) in SCENES.items():
        w0, w1 = window[:2]
        end = window[2] if len(window) > 2 else None
        if only and name not in only:
            continue
        state = os.path.join(outdir, 'states', f'{name}.state')
        acts = [f'key:{keys}']
        if runon > 0:
            acts.append(f'run:{int(runon * 1000)}')
        subprocess.run([plugintest, '--make-state', state] + acts, check=True, stdout=subprocess.DEVNULL)
        scene = {'name': f'ry30 {name}', 'about': about, 'bpm': 60, 'beats': length, 'tail': 0, 'playing': False, 'rate': SR,
                 'sources': [{'use': 'ry30.lemus', 'label': 'ya-drums-30', 'state': os.path.abspath(state)}]}
        sp = os.path.join(tmp, f'{name}.json')
        json.dump(scene, open(sp, 'w'), indent=1)
        subprocess.run([render, sp, '--out', tmp, '--sources', sources], check=True, stdout=subprocess.DEVNULL)
        ours, _ = sf.read(os.path.join(tmp, f'ry30 {name}-ya-drums-30.wav'), dtype='float32', always_2d=True)
        at, score = locate(ours[:, :2].mean(1), mono, w0, w1)
        if end is not None and at / SR + length > end - 0.2:
            length = np.floor((end - 0.2 - at / SR) * 2) / 2  # the chapter ends: to the half second before
            scene['beats'] = length
        cut = ref[at:at + int(length * SR)]
        sf.write(os.path.join(outdir, 'audio', f'{name}-real.wav'), cut, SR, subtype='FLOAT')
        scene['about'] = (f'{about}. The real unit: aVtCQr4a-nI from {at / SR:.3f} s (a match of {score:.2f} on band envelopes, then '
                          f'to the sample). The unit runs its own clock 0.71 % fast; ours has it too (core/board.h).')
        scene['sources'] = [{'label': 'real unit (aVtCQr4a-nI)', 'audio': f'audio/{name}-real.wav', 'machine': 'ry30'},
                            {'use': 'ry30.lemus', 'label': 'ya-drums-30', 'state': f'states/{name}.state'}]
        json.dump(scene, open(os.path.join(outdir, f'{name}.json'), 'w'), indent=1)
        print(f'{name}: recording {at / SR:8.3f} s, score {score:.2f}', flush=True)


main()
