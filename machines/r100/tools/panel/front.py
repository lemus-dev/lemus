#!/usr/bin/env python3
"""Straightens the front's measured print in docs/panel.json. `front.py --write` (after measure.py).

measure.py reads each label on its own, so the photo's noise (about 0.3 mm) and the last of its
perspective show: caps from 2.2 to 3.4 mm in one typeface, rules that tilt, columns that wander. The
panel was printed from one artwork, so here: one cap height a group (from the labels' widths, which
the photo's glare doesn't swell as it does their heights), one baseline a row, one left edge a
column, level rules with the gap at x 63-65 the photos show, digits centred over their keys. Colours:
the mean of T1 and T3 away from the glare, scaled by the white print beside them.
"""
import json
import os
import statistics as st
import sys

CAPS = {'section': 2.85, 'label': 2.45, 'window': 2.75, 'digit': 2.3, 'strip': 2.2}
COLOURS = {'case': '#434449', 'panel': '#434449', 'rear_section': '#434449', 'strip': '#e87434', 'strip_ink': '#6b4636', 'print_orange': '#e8784a',
           'start': '#d8622a', 'stop': '#3a64b8', 'key': '#6e6d60', 'rocker': '#77766a', 'slot': '#232326', 'slot_edge': '#5d5f64'}


def group(t):
    x, y, w, h = t['box']
    if t['colour'] == 'strip_ink':
        return 'strip'
    if y < 100:
        return 'window'
    if len(t['text']) == 1:
        return 'digit'
    return 'section' if x < 40 or x > 338 else 'label'


def clusters(values, gap):
    """value -> the median of the run it belongs to (a run: neighbours closer than gap)."""
    out, run = {}, []
    for v in sorted(values) + [None]:
        if run and (v is None or v - run[-1] > gap):
            for r in run:
                out[r] = round(st.median(run), 2)
            run = []
        if v is not None:
            run.append(v)
    return out


def straighten(p):
    for t in p['print']:
        t['group'] = group(t)
        t['foot'] = round(t['box'][1] + t['box'][3], 2) if 'foot' not in t else t['foot']
    for g in CAPS:
        ts = [t for t in p['print'] if t['group'] == g]
        # rows: the left block, the middle and the right apart, as they're separate pieces of artwork
        for lo, hi in ((0, 64), (64, 320), (320, 337), (337, 430)):
            part = [t for t in ts if lo <= t['box'][0] < hi]
            feet = clusters([t['foot'] for t in part], 0.45)
            for t in part:
                t['foot'] = feet[t['foot']]
        lefts = clusters([t['box'][0] for t in ts if t['align'] == 'left'], 1.0)
        for t in ts:
            x = lefts[t['box'][0]] if t['align'] == 'left' else t['box'][0]
            t['cap'] = CAPS[g]
            t['box'] = [x, round(t['foot'] - CAPS[g], 2), t['box'][2], CAPS[g]]
            if g == 'label' and t['text'][-2:] == ' 1':
                t['glyphs'] = t['text'][:-1] + 'I'  # its 1 is a plain bar
    centres = [k['box'][0] + k['box'][2] / 2 for k in p['keys'] + p['rockers']]
    for t in p['print']:
        if t['group'] in ('digit', 'strip'):
            c = t['box'][0] + t['box'][2] / 2
            near = min(centres, key=lambda v: abs(v - c))
            t['box'][0] = round((near if abs(near - c) < 1.2 else c) - t['box'][2] / 2, 2)
    lines = []
    for x0, y0, x1, y1, w, c in p['lines']:
        y = round((y0 + y1) / 2, 2)
        if x0 < 45 and x1 > 300:
            lines += [[41.2, y, 62.9, y, 0.25, c], [64.8, y, 310.4, y, 0.25, c]]
        elif x0 < 45:
            lines.append([41.2, y, 62.9, y, 0.25, c])
        elif x0 < 70:
            lines.append([64.8, y, 310.4, y, 0.4 if c == 'print_orange' else 0.25, c])
        else:
            lines.append([338.8, y, 403.6, y, 0.25, c])
    p['lines'] = lines
    for l in p['leds']:
        l['c'][0] = 43.2 if l['c'][0] < 60 else 322.9 if l['c'][0] < 330 else l['c'][0]
    for k in p['keys']:
        if k['box'][0] < 30:
            k['box'][0] = 23.6
    for n in p['note_symbols']:
        pad = next(q for q in p['pads'] if q['pad'] == n['pad'])
        n['box'][0] = round(pad['box'][0] + pad['box'][2] / 2 - n['box'][2] / 2, 2)
        n['box'][1], n['box'][3] = (253.6, 7.0) if n['symbol'].startswith('triplet') else (247.3, 3.3)
    p['colours'].update(COLOURS)
    p['colours']['about'] = ('measure.py COLOURS are the faces as each photo shows them; the case, keys, strip and START/STOP here are '
                             'front.py\'s, away from the glare. key_ink: none; no key carries print, every legend is on the panel.')
    for f in p['faces']:
        if 'lip' not in f['face']:
            f['colour'] = COLOURS['case']
    return p


if __name__ == '__main__':
    path = os.path.join(os.path.dirname(os.path.abspath(__file__)), '..', '..', 'docs', 'panel.json')
    with open(path) as f:
        p = straighten(json.load(f))
    if '--write' in sys.argv:
        with open(path, 'w') as f:
            f.write(json.dumps(p, indent=1) + '\n')
    for t in p['print']:
        print(t['group'], t['text'], t['box'])
