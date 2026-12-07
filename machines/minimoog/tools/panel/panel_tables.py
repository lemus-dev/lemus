#!/usr/bin/env python3
"""Print the appendix tables of docs/panel.md from docs/panel.json.

Usage: panel_tables.py PANEL_JSON"""
import json, sys
from collections import Counter


def main():
    d = json.load(open(sys.argv[1]))
    els = d['elements']
    print('### Element counts\n')
    print('| Frame | Type | Count |\n|---|---|---|')
    for (f, t), n in sorted(Counter((e['frame'], e['type']) for e in els).items()):
        print('| %s | %s | %d |' % (f, t, n))
    print('\n### Knobs (panel frame)\n')
    print('| id | param | function | centre x, y | style | cap / skirt Ø | scale | ticks (deg) | r in–out |')
    print('|---|---|---|---|---|---|---|---|---|')
    for e in els:
        if e['type'] != 'knob':
            continue
        sc = e['scale']
        angs = sc['angles_deg']
        rng = '%g … %g (%d)' % (angs[0], angs[-1], len(angs))
        lbl = ' '.join(m['label'] for m in sc['marks']) if sc['marks'] else 'waveform glyphs'
        print('| %s | `%s` | %s | %.2f, %.2f | %s | %.1f / %.1f | %s | %s | %.1f–%.2f |' % (
            e['id'], e['param'], e['label'], e['x'], e['y'], e['knob_style'], e['knob_d'], e['base_d'], lbl, rng,
            sc['r_inner'], sc['r_outer']))
    print('\n### Rockers, lamps, jacks\n')
    print('| id | frame | param | function | box [x0, y0, x1, y1] | colour | on side |')
    print('|---|---|---|---|---|---|---|')
    for e in els:
        if e['type'] in ('rocker',):
            print('| %s | %s | `%s` | %s | %s | %s | %s |' % (e['id'], e['frame'], e['param'], e['label'], e['bbox'], e['colour'], e['on_side']))
        elif e['type'] in ('led', 'jack'):
            print('| %s | %s | %s | %s | centre %.2f, %.2f | %s | |' % (e['id'], e['frame'], e.get('led', ''), e['label'], e['x'], e['y'], e['colour']))
    print('\n### Regions, wheels and slots\n')
    print('| id | frame | box | colour |\n|---|---|---|---|')
    for e in els:
        if e['type'] in ('case', 'region', 'wheel', 'logo'):
            print('| %s | %s | %s | %s |' % (e['id'], e['frame'], e['bbox'], e['colour']))


if __name__ == '__main__':
    main()
