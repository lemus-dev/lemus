#!/usr/bin/env python3
"""Write docs/panel.json for the Minimoog Model D from the measurements (docs/panel.md, "Method").

Usage: lemus_panel.py BUILD_DIR OUT_JSON

BUILD_DIR holds what the other tools wrote: master_rect.json (rectify.py), measured.json
(measure_panel.py), crosscheck/crosscheck.json (crosscheck.py) and deck/deck_measured.json
(measure_deck.py).  A few small parts were read off gridded zooms of the rectified images (the
left-hand controller's screws, legends and wheel slots, the nameplate's lettering, the lamps'
bezels, the power rocker); they are the constants below, each with where it was read.  The
waveform glyphs' stroke shapes and some scale details come from Moog's own vector drawing in the
2016 reissue manual (pp. 8-9); each such element says so in its note.

Two frames, each element tagged with its frame (mm_common.py): "panel" (the front panel face seen
straight-on) and "deck" (the lower deck from above).  Brand marks are slots only."""
import json, math, os, sys
from collections import defaultdict
import numpy as np

sys.path.insert(0, os.path.dirname(os.path.abspath(__file__)))
import mm_common as C
import measure_lib as L

R = C.r2


def nrm(e, W, H):
    if 'bbox' in e and 'x' not in e:
        b = e['bbox']
        e['x'], e['y'] = R((b[0] + b[2]) / 2), R((b[1] + b[3]) / 2)
    if 'bbox' in e:
        b = e['bbox']
        e.setdefault('w', R(b[2] - b[0]))
        e.setdefault('h', R(b[3] - b[1]))
    e['nx'] = round(e['x'] / W, 4)
    e['ny'] = round(e['y'] / H, 4)
    return e


def box(c, w, h):
    return R([c[0] - w / 2, c[1] - h / 2, c[0] + w / 2, c[1] + h / 2])


# ---------------------------------------------------------------------------------------- colours
def colour_table(meas, cc, deck):
    def hx(v):
        return C.hexc(v)
    cm = meas['colours']
    trim = [v['extras'].get('trim_rgb') for v in cc.values() if v['extras'].get('trim_rgb')]
    plates = [v['extras'].get(k) for v in cc.values() for k in ('endplate_rgb_left', 'endplate_rgb_right') if v['extras'].get(k)]
    fps = {k: hx(v['extras']['faceplate_rgb']) for k, v in cc.items() if v['extras'].get('faceplate_rgb')}
    dc = deck['colours']
    return {
        'faceplate': dict(hex='#1E1C1B', note='black faceplate, satin. Master (Buffalo unit, smooth finish) %s; the units with the '
                          'leather-grain vinyl overlay photograph dark grey (%s)' % (hx(cm['faceplate']), ', '.join('%s %s' % kv for kv in fps.items()))),
        'faceplate_grain': dict(hex='#2B2A29', note='optional: the leather-grain overlay of many 1972-76 units (d060224, SN 3725, SN 8034) as its lighter flecks; '
                                'the Buffalo unit (master) is smooth'),
        'print_white': dict(hex='#F2EFE4', note='all panel print: section titles, legends, scale ticks and numerals, dividers, lines. '
                            'Master %s (clipped highlights); cream on aged units' % hx(cm['print_white'])),
        'walnut': dict(hex='#6E4428', note='walnut trim strip, name board, cheeks and rail: dark reddish-brown early units. Trim strip measured %s; '
                       'SN 1453E deck %s (lighter, honey); later units range to light honey/maple' % (
                           ', '.join(hx(t) for t in trim), hx(dc['walnut']))),
        'walnut_dark': dict(hex='#4A2C1A', note='shaded wood: edges, seams, the gap at the keybed ends'),
        'aluminium': dict(hex='#C4C6C5', note='brushed / clear-anodised aluminium: end plates, hinge, the left-hand panel sides. Master %s, '
                          'others %s' % (hx(cm['end_plate']), ', '.join(hx(p) for p in plates))),
        'knob': dict(hex='#0E0E10', note='glossy black knob body (fluted skirt)'),
        'knob_shade': dict(hex='#050506', note='knob skirt flutes and shadow side'),
        'knob_cap': dict(hex='#D9DADB', note='spun aluminium insert on the knob top (master caps %s, clipped: render a radial brushed grey)' % hx(cm['knob_cap'])),
        'knob_index': dict(hex='#F2EFE4', note='white index dot / pointer line on the knobs'),
        'rocker_orange': dict(hex='#F0381C', note='orange rockers (OSCILLATOR MODULATION, OSC. 3 CONTROL, FILTER MODULATION, KEYBOARD CONTROL 1 and 2): '
                              'measured %s, lit face %s; photographs red-orange to vermilion' % (hx(cm['rocker_orange']), hx(cm['rocker_orange_light']))),
        'rocker_blue': dict(hex='#4F8DBE', note='blue rockers (5 mixer, WHITE/PINK, A-440, MAIN OUTPUT): Buffalo unit %s, lit face %s; on other units '
                            'light sky blue to teal / grey-green (yellowed plastic)' % (hx(cm['rocker_blue']), hx(cm['rocker_blue_light']))),
        'rocker_black': dict(hex='#0B0B0C', note='POWER rocker, glossy black, in a chrome-edged frame'),
        'rocker_cream': dict(hex='#F2D98A', note='GLIDE / DECAY rockers on the left-hand panel: cream, yellowed on old units (SN 1453E %s)' %
                             hx(deck['left_panel']['rockers'][0]['rgb'])),
        'bezel_chrome': dict(hex='#D6D6D2', note='chrome lamp bezels, jack nuts'),
        'bezel_black': dict(hex='#121212', note='OVERLOAD lamp bezel'),
        'lamp_red': dict(hex='#9A1A1C', note='POWER jewel, unlit (measured %s)' % hx(meas['round_parts']['lamp_power']['rgb'])),
        'lamp_red_lit': dict(hex='#FF3A2A', note='POWER jewel lit: add a glow'),
        'lamp_amber': dict(hex='#6B4A22', note='OVERLOAD jewel, unlit (clear/amber with a visible filament)'),
        'lamp_amber_lit': dict(hex='#FFC060', note='OVERLOAD lit'),
        'jack_hole': dict(hex='#060606', note='jack socket'),
        'screw': dict(hex='#2A2826', note='black Phillips screw heads'),
        'lh_plate': dict(hex='#3A3E48', note='left-hand controller plate: dark blue-grey (SN 1453E %s)' % hx(dc['lh_plate'])),
        'wheel': dict(hex='#5A5C5E', note='wheels as on SN 1453E: smoky grey plastic, ribbed edge; cream/ivory on many units, clear perspex on some early ones'),
        'slot': dict(hex='#0A0A0B', note='wheel slots'),
        'key_white': dict(hex='#F3F0E6', note='white keys (SN 1453E %s); ivory/yellowed on old units' % hx(dc['key_white'])),
        'key_black': dict(hex='#141618', note='black keys (SN 1453E %s)' % hx(dc['key_black'])),
        'key_black_top': dict(hex='#24272A', note='black keys: the flat top between the sloped sides'),
        'key_gap': dict(hex='#2A1E16', note='gaps between keys'),
        'nameplate': dict(hex='#101010', note='black nameplate on the name board'),
        'logo_white': dict(hex='#F2F0EA', note='the nameplate lettering (artwork pack)'),
    }


# ---------------------------------------------------------------------------------------- panel
FONT_TITLE = 'Futura Medium, caps'
FONT_LABEL = 'Futura Bold, caps'
SCALE_FONT = 'Futura Bold'

WAVE_GLYPHS = {   # unit box, x right, y down; shapes from the reissue drawing (pp. 8-9), checked on the photos
    'triangle': [[[0, 1], [0.5, 0], [1, 1]]],
    'saw_triangle': [[[0, 1], [0.42, 0], [0.42, 0.58], [1, 1]]],
    'reverse_sawtooth': [[[0, 1], [0, 0], [1, 0.82]]],
    'sawtooth': [[[0, 1], [1, 0], [1, 0.82]]],
    'square': [[[0, 1], [0, 0], [0.5, 0], [0.5, 1], [1, 1]]],
    'wide_pulse': [[[0, 1], [0, 0], [0.4, 0], [0.4, 1], [1, 1]]],
    'narrow_pulse': [[[0, 1], [0, 0], [0.28, 0], [0.28, 1], [1, 1]]],
}

KNOB_PHYS = {   # cap = the aluminium insert seen from the front (master, median); skirt and height: estimates
    'small': dict(cap_style='insert', base_d=22.6, height=20.0, index=dict(kind='dot', r=9.4, d=1.0),
                  part='Knob, Small (915-041916-001)'),
    'large': dict(cap_style='insert', base_d=28.6, height=22.0, index=dict(kind='dot', r=12.2, d=1.2),
                  part='Knob, Large (915-041916-002)'),
    'pointer': dict(cap_style='insert', base_d=24.5, height=19.0, index=dict(kind='line', r0=6.4, r1=13.0, w=0.7),
                    pointer=dict(length=13.2, root_w=8.0, tip_w=3.2),
                    part='Knob, Pointer (915-041917-001)'),
}

# read off gridded zooms (frame mm, +-0.5 unless noted)
POWER_ROCKER = [662.55, 140.53, 671.67, 165.61]       # z_655 zoom of the master: chrome-edged frame, paddle inside
LAMP_POWER = dict(c=[667.6, 122.4], bezel_d=9.3, lens_d=6.8)   # chrome ring seen round the red jewel (the jewel leans up)
LAMP_OVERLOAD = dict(c=[394.6, 87.0], bezel_d=13.0, lens_d=4.8)   # the bezel's dark ring, which stops just under OVERLOAD
JACK_PHONES_D = dict(nut_d=15.0, sleeve_d=8.0, hole_d=6.4)


MEASURED_SCALES = ('time', 'large')   # the regular scales keep their design angles (the reissue drawing has them to 0.2 deg)


def scale_angles(meas):
    """Tick angles per scale: the design values (regular steps, as in the reissue drawing) unless, for the
    time scale and the large knobs' scale, the master says otherwise (n >= 2 knobs, sd < 0.5 deg, off by
    >= 0.8 deg): then the measured value.  The regular scales' few left-hand ticks that measure up to
    0.9 deg off are taken as the leaning knob bodies' doing (docs/panel.md)."""
    out = {}
    notes = {}
    for s, tab in meas['scales']['angles'].items():
        a = []
        for t in tab:
            m, n, sd = t['measured'], t['n'], t['sd']
            if s in MEASURED_SCALES and m is not None and n >= 2 and (sd or 0) < 0.5 and abs(m - t['nominal']) >= 0.8:
                a.append(round(m, 1))
                notes.setdefault(s, []).append('%g -> %.1f (%d knobs, sd %.2f)' % (t['nominal'], m, n, sd))
            else:
                a.append(t['nominal'])
        out[s] = a
    # the large knobs' end ticks: the master puts them at +-155 (the reissue drawing at +-160)
    if out['large'][-1] != 160:
        out['large'][0] = -out['large'][-1]
    return out, notes


SCALE_DEF = {   # radii from measure_panel.py (r_outer median of the fitted rings); inner end: where the ticks start
    'n10': dict(r_inner=11.8), 'tune': dict(r_inner=11.8), 'cutoff': dict(r_inner=11.8), 'time': dict(r_inner=12.0),
    'large': dict(r_inner=14.8), 'range': dict(r_inner=14.4), 'wave': dict(r_inner=14.2),
}


def knob_elements(meas, angles, cc):
    els = []
    radii = meas['scales']['radii']
    rot = meas['scales']['rotation_deg']
    for kid, k in meas['knobs'].items():
        s = k['scale']
        st = k['style']
        caps = [kk['cap_seen']['d'] for kk in meas['knobs'].values() if kk['style'] == st and kk.get('cap_seen') and kk['cap_seen']['d'] > 5]
        cap_d = round(float(np.median(caps)), 1)
        ph = KNOB_PHYS[st]
        ang = angles[s]
        sc = dict(type='ticks', angles_deg=ang, r_inner=SCALE_DEF[s]['r_inner'], r_outer=radii[s]['r_outer'],
                  tick_w=0.65, colour='print_white')
        if s == 'large':
            sc['long_at_deg'] = [0]
            sc['r_outer_long'] = 22.4
        if s == 'time':
            sc['long_at_deg'] = [angles['time'][3]]
            sc['r_outer_long'] = 17.0
            sc['long_note'] = 'the 200 tick runs out into a dash before its numeral ("200-"), as on the reissue drawing'
        marks = []
        for lab in k['labels']:
            i = L.SCALES[s]['ticks'].index(lab['angle']) if lab['angle'] in L.SCALES[s]['ticks'] else None
            marks.append(dict(label=lab['text'], angle_deg=ang[i] if i is not None else lab['angle']))
        if s in ('range', 'wave'):
            sc['kind'] = 'detent_marks'
        sc['marks'] = marks
        e = dict(id=kid, type='knob', frame='panel', label=k['function'], x=R(k['c'][0]), y=R(k['c'][1]),
                 knob_style=st, knob_d=cap_d, base_d=ph['base_d'], height=ph['height'], colour='knob',
                 cap_colour='knob_cap', index=dict(ph['index'], colour='knob_index'), section=k['section'], param=k['param'],
                 scale=sc)
        if st == 'pointer':
            e['pointer'] = ph['pointer']
            e['rotation'] = dict(kind='detent', detents_deg=ang, zero='top', clockwise_positive=True,
                                 values=[m['label'] for m in marks] if s == 'range' else
                                 ['triangle', 'reverse_sawtooth' if 'osc3' in kid else 'saw_triangle', 'sawtooth', 'square',
                                  'wide_pulse', 'narrow_pulse'])
        else:
            lo, hi = ang[0], ang[-1]
            e['rotation'] = dict(min_deg=lo, max_deg=hi, zero='top', clockwise_positive=True)
        cx = [v['elements']['knobs'][kid]['d'] for v in cc.values() if kid in v['elements']['knobs']]
        e['note'] = ('%s. Centre = the centre of the printed tick ring (%d ticks fitted, rms %.2f mm; %d other photos: %s). '
                     'Cap (aluminium insert) from the master; skirt and height are estimates (the skirt just inside the ticks).' % (
                         ph['part'], k['n'], k['rms'], len(cx),
                         'max offset %.2f mm' % max(math.hypot(*d) for d in cx) if cx else 'not seen'))
        e['bbox'] = box((e['x'], e['y']), ph['base_d'], ph['base_d'])
        els.append(e)
    return els


def text_el(tid, label, bb, font, group, colour='print_white', note=None, cap=None):
    e = dict(id=tid, type='text', frame='panel', label=label, bbox=R(bb), cap_h=R(cap if cap else bb[3] - bb[1]),
             font=font, colour=colour, group=group)
    if note:
        e['note'] = note
    return e


def panel_elements(meas, cc, rect, angles):
    els = []
    fp_x0, fp_x1, fp_y1 = C.FP_X0, round(C.FP_X0 + C.FP_W, 2), meas['faceplate']['bottom_y']
    # wood trim strip, its screws
    els.append(dict(id='trim_strip', type='region', frame='panel', bbox=[0.0, 0.0, C.PANEL_W, C.TRIM_H], colour='walnut',
                    corner_r=2.5, edge_colour='walnut_dark',
                    note='walnut top trim strip, 27 1/8 x 1 1/4 in (Riesenman drawings p. 10; forum measurement); its front face seen '
                         'straight-on. The master photo is cropped just under it: its ends and edges are measured on Ville Hyvonen\'s photo '
                         'and Soundgas d060224 -5/-6 (crosscheck.py): ends at -0.6/0.4 and 688.9/689.5, bottom edge 31.3-32.1, face 29.8-31.4 '
                         'tall (the 1 1/4 in part drawn). Rounded top corners.'))
    sc = defaultdict(list)
    for v in cc.values():
        for i, s in enumerate(v['extras'].get('screws') or []):
            if s:
                sc[i].append(s[:2])
    for i in range(4):
        pts = np.array(sc[i])
        c = np.median(pts, axis=0)
        near = pts[np.hypot(*(pts - c).T) < 3.0]
        c = near.mean(axis=0)
        els.append(dict(id='screw_trim_%d' % (i + 1), type='symbol', frame='panel', label='screw', x=R(c[0]), y=R(c[1]), d=3.8,
                        bbox=box(c, 3.8, 3.8), colour='screw',
                        note='black Phillips wood screw through the faceplate\'s top lip into the trim strip (one of four); mean of the %d of %d photos '
                             'within 3 mm of their median (spread %.1f mm); head size read off the d060224 close-ups' % (
                                 len(near), len(pts), float(np.max(np.ptp(near, axis=0))) if len(near) > 1 else 0.0)))
    els.append(dict(id='end_plate_left', type='region', frame='panel', bbox=[5.06, C.TRIM_H, fp_x0, round(fp_y1 + 0.5, 2)], colour='aluminium',
                    note='front edge of the module\'s left aluminium end plate, as seen straight-on (+-1 mm: each photo sees some of its side)'))
    els.append(dict(id='end_plate_right', type='region', frame='panel', bbox=[fp_x1, C.TRIM_H, 684.55, round(fp_y1 + 0.5, 2)], colour='aluminium',
                    note='right aluminium end plate (as left)'))
    els.append(dict(id='faceplate', type='region', frame='panel', bbox=[fp_x0, C.TRIM_H, fp_x1, fp_y1], colour='faceplate',
                    corner_r_bottom=2.0,
                    note='black faceplate between the end plates, its top under the trim strip. Width = 0.9723 x the trim (the photos that '
                         'show both), sides and bottom edge fitted on the master (rms 0.06-0.17 mm)'))
    els.append(dict(id='hinge', type='region', frame='panel', bbox=[fp_x0, fp_y1, fp_x1, C.PANEL_H], colour='aluminium',
                    note='the piano hinge along the faceplate\'s bottom edge, seen as a bright strip (SN 1453E, d060224); about 1.5 mm'))
    # dividers
    for lid, v in meas['lines'].items():
        if not lid.startswith('div_'):
            continue
        segs = [s for s in v['segments'] if s[1] - s[0] > 3.0]
        segs[0][0] = C.TRIM_H
        segs[-1][1] = fp_y1
        for i, (a, b) in enumerate(segs):
            els.append(dict(id=lid + ('' if len(segs) == 1 else '_%d' % (i + 1)), type='line', frame='panel',
                            points=R([[v['x'], a], [v['x'], b]]), stroke=0.7, colour='print_white', x=R(v['x']), y=R((a + b) / 2),
                            bbox=R([v['x'] - 0.3, a, v['x'] + 0.3, b]),
                            note='section divider (x sd %.2f mm along its length); it runs up under the trim and stops for the legends and '
                                 'switches that sit on it' % v['x_sd']))
    v = meas['lines']['line_loudness']
    els.append(dict(id='line_loudness', type='line', frame='panel', points=R([[v['x0'], v['y']], [v['x1'], v['y']]]), stroke=0.7,
                    colour='print_white', x=R((v['x0'] + v['x1']) / 2), y=R(v['y']), bbox=R([v['x0'], v['y'] - 0.3, v['x1'], v['y'] + 0.3]),
                    note='the full-width line in MODIFIERS over LOUDNESS CONTOUR, divider to divider'))
    for lid in ('line_mix_osc1', 'line_mix_ext', 'line_mix_osc2', 'line_mix_noise', 'line_mix_osc3'):
        v = meas['lines'][lid]
        els.append(dict(id=lid, type='line', frame='panel', points=R([[v['x0'], v['y']], [v['x1'], v['y']]]), stroke=0.7,
                        colour='print_white', x=R((v['x0'] + v['x1']) / 2), y=R(v['y']), bbox=R([v['x0'], v['y'] - 0.3, v['x1'], v['y'] + 0.3]),
                        note='mixer connector: from the volume knob\'s 8 to its rocker' if 'ext' not in lid and 'noise' not in lid else
                        'mixer connector: from the rocker to the 2 of the volume knob'))
    # legends
    for tid, t in meas['texts'].items():
        if t['bbox'] is None:
            continue
        font = FONT_TITLE if t['cls'] == 'title' else FONT_LABEL
        els.append(text_el(tid, t['text'], t['bbox'], font, t['group']))
    # knob scales: numerals and glyphs
    for kid, k in meas['knobs'].items():
        raws = {}
        for v in cc.values():
            for key, bb in v['elements'].get('raw', {}).items():
                if bb and key.startswith(kid + ':'):
                    raws.setdefault(key, []).append(bb)
        for lab in k['labels']:
            key = kid + ':' + lab['text'] + '@%g' % lab['angle']
            bb = lab['bbox']
            note = None
            n_ch = len(lab['text'].replace("'", ''))

            def good(b):
                return b is not None and (b[2] - b[0]) < 2.3 * n_ch + 0.8 and 2.2 < b[3] - b[1] < 3.0
            if not good(bb):
                cand = [b for b in raws.get(key, []) if good(b)]
                if cand:
                    bb = list(np.median(np.array(cand), axis=0))
                    note = 'hidden or merged on the master (glare, a knob in front): median of %d other photos' % len(cand)
                else:
                    # mirror the numeral on the other side of the same scale (the scales are symmetric)
                    mate = [l2 for l2 in k['labels'] if abs(l2['angle'] + lab['angle']) < 0.01 and good(l2['bbox'])]
                    if mate:
                        m = mate[0]['bbox']
                        w2 = (m[2] - m[0]) + (1.3 if lab['text'].startswith('-') and not mate[0]['text'].startswith('-') else 0)
                        cx = 2 * k['c'][0] - (m[0] + m[2]) / 2 - (0.65 if lab['text'].startswith('-') else 0)
                        bb = [cx - w2 / 2, m[1], cx + w2 / 2, m[3]]
                        note = 'hidden on the master and not found on the others: placed as the mirror of "%s" (+-0.5 mm)' % mate[0]['text']
                    else:
                        note = 'kept from the master; partly hidden there'
            if bb is None:
                continue
            els.append(text_el('txt_%s_%s' % (kid[5:], lab['text'].replace("'", 'ft').replace('-', 'm')), lab['text'], bb, SCALE_FONT,
                               'scale:' + kid, note=note))
        for gl in k.get('glyphs', []):
            bb = gl['bbox']
            if bb is None:
                continue
            pts = [[[R(bb[0] + px * (bb[2] - bb[0])), R(bb[1] + py * (bb[3] - bb[1]))] for px, py in pl] for pl in WAVE_GLYPHS[gl['glyph']]]
            els.append(dict(id='glyph_%s_%s' % (kid[5:], gl['glyph']), type='symbol', frame='panel', label=gl['glyph'], bbox=R(bb),
                            paths=pts, stroke=0.55, colour='print_white', group='scale:' + kid,
                            note='waveform glyph: box measured on the master (ink box); stroke shape from the reissue drawing'))
    return els


def rocker_elements(meas, cc):
    els = []
    for rid, r in meas['rockers'].items():
        if r is None:
            continue
        if r['cls'] == 'black':
            bb = POWER_ROCKER
            n_ok, spread = 1, None
            src = 'read off a gridded zoom of the master: the chrome-edged frame (+-0.5 mm)'
        else:
            b = np.array(r['core_bbox'])
            sz = b[2:] - b[:2]
            cs = [(b[:2] + b[2:]) / 2]
            sizes = [sz]
            for v in cc.values():
                rr = v['elements']['rockers'].get(rid)
                if rr:
                    bb_ = np.array(rr['core_bbox'])
                    s2 = bb_[2:] - bb_[:2]
                    if np.all(np.abs(s2 - sz) < 1.6):
                        cs.append((bb_[:2] + bb_[2:]) / 2)
                        sizes.append(s2)
            c = np.median(np.array(cs), axis=0)
            s = np.median(np.array(sizes), axis=0)
            bb = R([c[0] - s[0] / 2, c[1] - s[1] / 2, c[0] + s[0] / 2, c[1] + s[1] / 2])
            n_ok = len(cs)
            spread = float(np.max(np.ptp(np.array(cs), axis=0))) if len(cs) > 1 else 0.0
            src = 'the coloured paddle as seen; median of %d photos (spread %.1f mm: the paddle stands about 8 mm proud and leans with each camera)' % (n_ok, spread)
        colour = 'rocker_' + r['cls']
        e = dict(id=rid, type='rocker', frame='panel', label=r['function'], bbox=bb, orientation=r['orient'], colour=colour,
                 on_side=r['on_side'], split=0.6 if r['orient'] == 'h' else 0.5, param=r['param'], states=['off', 'on'],
                 note='rocker switch. ' + src + '. The paddle has two faces meeting at "split" (from the left or the top); the ON end '
                      'is "on_side" (ON printed beside it), pressed in when on.')
        if rid == 'sw_noise_color':
            e['states'] = ['white', 'pink']
            e['on_side'] = 'top'
            e['note'] += ' WHITE above, PINK below: top pressed = white.'
        if rid == 'sw_osc3_control':
            e['note'] += ' No ON legend: top pressed = oscillator 3 under keyboard control (operation manual).'
        if rid == 'sw_power':
            e['states'] = ['off', 'on']
            e['frame_colour'] = 'bezel_chrome'
            e['note'] += ' ON printed above it.'
        els.append(e)
    return els


def lamp_jack_elements(meas):
    els = []
    lp = LAMP_POWER
    els.append(dict(id='lamp_power', type='led', frame='panel', shape='jewel', label='POWER', x=lp['c'][0], y=lp['c'][1],
                    d=lp['lens_d'], bezel_d=lp['bezel_d'], bbox=box(lp['c'], lp['bezel_d'], lp['bezel_d']), colour='lamp_red',
                    colour_lit='lamp_red_lit', bezel_colour='bezel_chrome', led='power',
                    note='red jewel pilot lamp B2 in a chrome bezel; the jewel stands proud (in the master its dome shows %.1f mm higher). '
                         'Bezel read off a zoom of the master, +-0.5 mm' % (lp['c'][1] - meas['round_parts']['lamp_power']['c'][1])))
    lo = LAMP_OVERLOAD
    els.append(dict(id='lamp_overload', type='led', frame='panel', shape='jewel', label='OVERLOAD', x=lo['c'][0], y=lo['c'][1],
                    d=lo['lens_d'], bezel_d=lo['bezel_d'], bbox=box(lo['c'], lo['bezel_d'], lo['bezel_d']), colour='lamp_amber',
                    colour_lit='lamp_amber_lit', bezel_colour='bezel_black', led='overload',
                    note='OVERLOAD lamp B1: small clear/amber jewel in a round black bezel; read off a zoom of the master, +-0.8 mm'))
    j = meas['round_parts']['jack_phones']
    els.append(dict(id='jack_phones', type='jack', frame='panel', label='PHONES', x=R(j['c'][0]), y=R(j['c'][1]),
                    bbox=box(j['c'], JACK_PHONES_D['nut_d'], JACK_PHONES_D['nut_d']), colour='bezel_chrome', hole_colour='jack_hole',
                    **JACK_PHONES_D, note='1/4 in phones jack J7: chrome nut and washer; centre from a circle fit to the nut on the master'))
    return els


# ---------------------------------------------------------------------------------------- deck
# read off gridded zooms of the rectified deck (deck mm, +-0.5)
LH_SCREWS = [((48.0, 96.6), 3.2), ((81.8, 96.4), 3.2), ((47.7, 117.8), 3.2), ((81.8, 118.0), 3.2),
             ((24.1, 137.6), 3.2), ((58.6, 137.6), 3.2), ((24.4, 187.8), 3.2), ((59.7, 188.1), 3.2),
             ((20.8, 206.1), 5.0), ((77.4, 206.1), 5.0)]
LH_TEXTS = [('txt_lh_glide', 'GLIDE', [35.3, 89.4, 45.5, 92.3]), ('txt_lh_decay', 'DECAY', [34.2, 112.1, 45.3, 114.8]),
            ('txt_lh_glide_on', 'on', [74.2, 102.6, 78.0, 104.4]), ('txt_lh_decay_on', 'on', [74.6, 124.6, 78.5, 126.4]),
            ('txt_lh_pitch', 'PITCH', [37.4, 195.6, 47.4, 198.1]), ('txt_lh_mod', 'MOD.', [73.0, 195.6, 80.4, 198.1])]
WHEEL_SLOTS = [('wheel_pitch', 'PITCH', 'pitch_bend', [35.1, 133.3, 46.3, 193.7], True),
               ('wheel_mod', 'MOD.', 'mod_wheel', [70.9, 133.3, 82.1, 193.7], False)]
NAMEPLATE_SLOTS = [('logo_moog', 'moog', 'moog', [603.0, 25.0, 654.5, 41.5]),
                   ('logo_music_inc', 'MUSIC INC.', 'music_inc', [618.5, 38.8, 641.5, 42.2]),
                   ('logo_minimoog', 'minimoog', 'minimoog', [618.5, 45.0, 665.0, 53.5])]


def deck_elements(deck):
    els = []
    k = deck['keys']
    w = deck['wood']
    lp = deck['left_panel']
    P = deck['pitch_mm']
    X0 = deck['first_key_x']
    W = round(w['cheek_right_outer'][0], 2)
    Hd = round(w['rail_front'][0], 2)
    nb = round(w['nameboard_front'][0], 2)
    wf = round(float(np.median([x['front'] for x in k['white'] if abs(x['front'] - 217) < 3])), 2)
    bf = round(float(np.median([b['front'] for b in k['black']])), 2)
    bw = round(float(np.median([b['right'] - b['left'] for b in k['black']])), 2)
    gap = round(k['gap_w'], 2)
    key_end = round(w['key_end_right'][0], 2)
    lh_l0, lh_l1 = round(lp['alu_left_outer'][0], 2), round(lp['alu_left_inner'][0], 2)
    lh_r0, lh_r1 = round(lp['alu_right_inner'][0], 2), round(lp['alu_right_outer'][0], 2)
    lh_bottom = 214.2
    els.append(dict(id='deck_case', type='case', frame='deck', label='lower deck, top view', bbox=[0.0, 0.0, W, Hd], colour='walnut',
                    corner_r_front=6.0,
                    note='the wooden case seen from above, from the hinge line (y 0) to the front rail\'s edge; x over the cheeks\' outer faces '
                         'at the front (%.1f mm: the original spec says 28 1/4 in = 717.6, the Riesenman drawings 28 1/2 in, the reissue 727). '
                         'Rounded front corners.' % W))
    els.append(dict(id='cheek_left', type='region', frame='deck', bbox=[0.0, 0.0, lh_l0, Hd], colour='walnut_dark', corner_r_front=6.0,
                    note='top of the left cheek as seen (5/8 in walnut; the wheel box covers its inner edge). The cheeks stand above the key '
                         'plane: their edges carry parallax (+-2 mm).'))
    els.append(dict(id='cheek_right', type='region', frame='deck', bbox=[710.75, 0.0, W, Hd], colour='walnut_dark', corner_r_front=6.0,
                    note='top of the right cheek as seen, from the seam at the name board\'s end'))
    els.append(dict(id='keybed_end_right', type='region', frame='deck', bbox=[key_end, nb, 710.75, wf], colour='key_gap',
                    note='the dark gap and wood block between the top C and the right cheek'))
    els.append(dict(id='name_board', type='region', frame='deck', bbox=[lh_l0, 0.0, 710.75, nb], colour='walnut',
                    note='the walnut name board (Riesenman part 5: 3 1/4 in deep, measured %.2f) between the cheeks, from the hinge to '
                         'its front edge over the keys and the wheel box' % nb))
    els.append(dict(id='front_rail', type='region', frame='deck', bbox=[lh_l0, wf, 710.75, Hd], colour='walnut',
                    note='the front rail in front of the keys (the white keys overhang it to y %.2f)' % wf))
    # nameplate
    np_ = w['nameplate']
    els.append(dict(id='nameplate', type='region', frame='deck', bbox=R(np_['bbox']), colour='nameplate', corner_r=1.2,
                    note='black nameplate on the name board (axis-aligned box of the plate as seen; on SN 1453E it sits %.1f deg off level)' %
                         (abs(90 + np_['rect'][2]) if np_['rect'][2] < -45 else abs(np_['rect'][2]))))
    for lid, label, lg, bb in NAMEPLATE_SLOTS:
        els.append(dict(id=lid, type='logo', frame='deck', label=label, logo=lg, bbox=bb, colour='logo_white',
                        note='brand-mark slot, not drawn: filled from the artwork pack (id %s). Box read off a zoom of the rectified deck, +-0.5 mm' % lg))
    # left-hand controller
    els.append(dict(id='lh_side_left', type='region', frame='deck', bbox=[lh_l0, nb, lh_l1, lh_bottom], colour='aluminium',
                    note='aluminium side of the wheel box (left-hand controller)'))
    els.append(dict(id='lh_side_right', type='region', frame='deck', bbox=[lh_r0, nb, lh_r1, lh_bottom], colour='aluminium',
                    note='aluminium side of the wheel box; the platen is 3 1/8 in wide (Riesenman part 8): %.1f mm measured over the sides' % (lh_r1 - lh_l0)))
    els.append(dict(id='lh_plate', type='region', frame='deck', bbox=[lh_l1, nb, lh_r0, lh_bottom], colour='lh_plate',
                    note='the left-hand controller\'s plate, dark blue-grey'))
    for i, (jid, lab) in enumerate((('jack_lh_glide', 'GLIDE'), ('jack_lh_decay', 'DECAY'))):
        j = lp['jacks'][i]
        els.append(dict(id=jid, type='jack', frame='deck', label=lab + ' (foot switch)', x=R(j['c'][0]), y=R(j['c'][1]),
                        bbox=box(j['c'], 14.4, 14.4), nut_d=14.4, sleeve_d=8.0, hole_d=6.2, colour='bezel_chrome', hole_colour='jack_hole',
                        note='1/4 in jack (J1401/J1402) for a foot switch; circle fit to the nut on the rectified deck'))
    for i, (rid, lab, param) in enumerate((('sw_lh_glide', 'GLIDE', 'glide_on'), ('sw_lh_decay', 'DECAY', 'decay_on'))):
        bb = lp['rockers'][i]['bbox']
        els.append(dict(id=rid, type='rocker', frame='deck', label=lab, bbox=R(bb), orientation='h', colour='rocker_cream',
                        on_side='right', split=0.5, param=param, states=['off', 'on'], frame_colour='knob',
                        note='cream rocker (S1401/S1402) seen from above, in a black frame about 1 mm wide; "on" under its right end'))
    for i, ((c, d)) in enumerate(LH_SCREWS):
        els.append(dict(id='screw_lh_%d' % (i + 1), type='symbol', frame='deck', label='screw', x=c[0], y=c[1], d=d, bbox=box(c, d, d),
                        colour='screw', note='black screw head (rocker mounting, plate fixing; the two at the bottom larger); read off a zoom, +-0.5 mm'))
    for tid, lab, bb in LH_TEXTS:
        e = dict(id=tid, type='text', frame='deck', label=lab, bbox=bb, cap_h=R(bb[3] - bb[1]), font=FONT_LABEL if lab != 'on' else 'Futura Bold, lower case',
                 colour='print_white', group='left_hand')
        if lab == 'on':
            e['note'] = 'lower-case "on" (the left-hand panel keeps the early style); x-height box'
        els.append(e)
    for wid, lab, param, op, detent in WHEEL_SLOTS:
        cx = (op[0] + op[2]) / 2
        face = R([cx - 3.0, op[1] + 1.0, cx + 3.0, op[3] - 1.0])
        els.append(dict(id=wid, type='wheel', frame='deck', label=lab, param=param, bbox=op,
                        opening=dict(bbox=op, colour='slot'), face=dict(bbox=face, colour='wheel', ribbed=True),
                        travel=dict(top_y=R(op[1] + 3.0), bottom_y=R(op[3] - 3.0), rest_y=R((op[1] + op[3]) / 2) if detent else None,
                                    detent_centre=detent, spring_return=False),
                        orientation='vertical', colour='wheel',
                        note='wheel in its slot (R1403 PITCH / R1402 MOD.). The slot from profiles across the rectified deck (+-0.5 mm); the '
                             'wheel, 6 mm across its ribbed rim, drawn centred in it (the photo leans its top 2.5 mm left). ' +
                             ('A detent holds it at the centre (operation manual); the reissue\'s springs back.' if detent else
                              'It stays where it is left.')))
    # keys
    blacks = defaultdict(list)
    for b in k['black']:
        blacks[b['pc']].append(b['offset'])
    off = {pc: float(np.mean(v)) for pc, v in blacks.items()}
    names = ['C', 'C#', 'D', 'D#', 'E', 'F', 'F#', 'G', 'G#', 'A', 'A#', 'B']
    wi = 0
    bl_x = {}
    key_list = []
    for n in range(44):
        midi = 41 + n
        pc = midi % 12
        if pc in (1, 3, 6, 8, 10):
            c = X0 + P * wi + off[pc] * P
            bl_x[n] = (c - bw / 2, c + bw / 2)
            key_list.append((n, midi, pc, None))
        else:
            key_list.append((n, midi, pc, wi))
            wi += 1
    hg = gap / 2
    for n, midi, pc, w_i in key_list:
        name = '%s%d' % (names[pc], midi // 12 - 1)
        if w_i is None:
            l, r = bl_x[n]
            pts = R([[l, nb], [r, nb], [r, bf], [l, bf]])
            els.append(dict(id='key_%s' % name.replace('#', 's'), type='key', frame='deck', label=name, param='note_%d' % midi,
                            white=False, midi=midi, points=pts, closed=True, bbox=R([l, nb, r, bf]), colour='key_black',
                            top_colour='key_black_top', top_inset=2.0, front_bevel=3.0))
            continue
        x0, x1 = X0 + P * w_i + hg, X0 + P * (w_i + 1) - hg
        left = bl_x.get(n - 1)
        right = bl_x.get(n + 1)
        yb = bf + hg
        pts = [[left[1] + hg if left else x0, nb], [right[0] - hg if right else x1, nb]]
        if right:
            pts += [[right[0] - hg, yb], [x1, yb]]
        pts += [[x1, wf], [x0, wf]]
        if left:
            pts += [[x0, yb], [left[1] + hg, yb]]
        els.append(dict(id='key_%s' % name, type='key', frame='deck', label=name, param='note_%d' % midi, white=True, midi=midi,
                        points=R(pts), closed=True, bbox=R([x0, nb, x1, wf]), colour='key_white', front_corner_r=0.8))
    return els, dict(width=W, depth=Hd, nameboard_front=nb, white_front=wf, black_front=bf, black_w=bw, gap=gap, key_pitch=round(P, 4),
                     first_key_x=R(X0), black_offsets={names[pc]: round(v, 3) for pc, v in sorted(off.items())},
                     black_offset_sd=round(float(np.mean([np.std(v) for v in blacks.values()])), 3), key_end_right=key_end)


# ---------------------------------------------------------------------------------------- accuracy
def accuracy(cc):
    rows = {}
    for name, v in cc.items():
        el = v['elements']
        for grp in ('knobs', 'texts', 'labels'):
            d = np.array([x['d'] for x in el[grp].values()]) if el[grp] else np.zeros((0, 2))
            if len(d) < 3:
                continue
            loc = d - d.mean(axis=0)
            rows.setdefault(grp, {})[name] = dict(n=len(d), rms=R(np.sqrt((d ** 2).mean(0))), local=R(np.sqrt((loc ** 2).mean(0))),
                                                  mean=R(d.mean(0)))
        d = np.array([x['d'] for x in el['lines'].values()]) if el['lines'] else np.zeros(0)
        if len(d):
            rows.setdefault('lines', {})[name] = dict(n=len(d), rms=R(float(np.sqrt((d ** 2).mean()))))
    return rows


def main():
    bdir, out = sys.argv[1:3]
    rect = json.load(open(os.path.join(bdir, 'master_rect.json')))
    meas = json.load(open(os.path.join(bdir, 'measured.json')))
    cc = json.load(open(os.path.join(bdir, 'crosscheck', 'crosscheck.json')))
    deck = json.load(open(os.path.join(bdir, 'deck', 'deck_measured.json')))
    angles, angle_notes = scale_angles(meas)
    els = panel_elements(meas, cc, rect, angles)
    els += knob_elements(meas, angles, cc)
    els += rocker_elements(meas, cc)
    els += lamp_jack_elements(meas)
    deck_els, deck_info = deck_elements(deck)
    PW, PH = C.PANEL_W, C.PANEL_H
    for e in els:
        nrm(e, PW, PH)
    for e in deck_els:
        nrm(e, deck_info['width'], deck_info['depth'])
    acc = accuracy(cc)
    reg = {k: dict(photo=v['photo'], size=v['size'], px_per_mm=v['px_per_mm'], **v['registration']) for k, v in cc.items()}
    trim = {k: dict(bottom=R(v['extras']['trim_bottom']['y_at_340']) if v['extras'].get('trim_bottom') else None,
                    face_h=R(v['extras']['trim_top']['height_median']) if v['extras'].get('trim_top') else None,
                    ends=R([e['x'] for e in v['extras'].get('trim_ends', {}).values()]))
            for k, v in cc.items()}
    doc = dict(
        machine='Moog Minimoog Model D (Moog Music Inc., bold-legend panel, c. 1972-81)',
        source_image='private/docs/photos/commons/commons_minimoog_panel_straight.jpg (front panel); '
                     'private/docs/photos/soundgas/sn1453e_Moog-MiniMoog-Model-D-Synthesizer-SN1453E-7.jpg (deck)',
        source_note='Front panel: Commons "Minimoog panel.jpg" (CC BY 2.0, Clusternote after Alex Harden; Buffalo Museum of Science unit), '
                    '3108 x 795, about 4.57 px/mm, itself perspective-corrected from an oblique photo; rectified by its own straight lines '
                    '(rectify.py) and measured (measure_panel.py); cross-checked on Commons "Minimoog Ville Hyvonen 2017" (CC BY-SA 2.0), Commons '
                    '"Minimoog Model D Synthesizer at SMEM Playroom" (CC BY 4.0), Soundgas SN 1453E -7 and d060224 -5 / -6 (reference only), '
                    'each mapped onto the master by SIFT + RANSAC and dense refinement with a radial lens term (crosscheck.py). Deck: the '
                    'Soundgas top view of SN 1453E, rectified on the key plane (measure_deck.py). Layout check and a few shapes: Moog\'s vector '
                    'drawing in the 2016 reissue manual, pp. 8-9. All photos are reference only unless a licence is given (photos/SOURCES.md).',
        units='mm',
        frames=dict(
            panel=dict(origin='top-left corner of the wood trim strip\'s front face; x to the right, y down the face (towards the player when '
                              'the panel is raised)', w=PW, h=PH,
                       note='the front panel (synth module) face seen straight-on, perpendicular to the faceplate. The panel tilts on its hinge: '
                            'flat for travel, or raised on the internal support (no angle found in any document); this frame is the face itself, '
                            'undistorted.'),
            deck=dict(origin='x = 0 at the outer face of the left cheek (at the front), y = 0 on the hinge line (the rear edge of the walnut name '
                             'board, where the front panel\'s bottom edge sits); x to the right, y towards the player', w=deck_info['width'],
                      h=deck_info['depth'], note='the lower deck seen from directly above, in the plane of the white keys\' tops'),
            placement=dict(panel_x0_in_deck=R((deck_info['width'] - PW) / 2), panel_bottom_on='deck y 0 (the hinge line)',
                           note='the editor draws the panel above the deck: the trim strip is centred over the case (SN 1453E top view: centred to '
                                '0.6 mm), and the panel\'s bottom edge (hinge) meets the deck\'s hinge line'),
        ),
        panel=dict(w=PW, h=PH, trim=dict(w=C.TRIM_W, h=C.TRIM_H), faceplate=dict(x0=C.FP_X0, x1=round(C.FP_X0 + C.FP_W, 2), y0=C.TRIM_H,
                                                                                   y1=meas['faceplate']['bottom_y'], w=C.FP_W),
                   official_dimensions_mm=dict(w=717.6, d=406.4, h=139.7, weight_kg=12.7,
                                               note='original spec, panel down: 28 1/4 x 16 x 5 1/2 in, 28 lb; reissue 727 x 435 x 146 mm, 14.5 kg')),
        deck=deck_info,
        design_grid=dict(
            note='the panel has no single pitch: knob columns in MODIFIERS and OUTPUT are 43.8-43.9 mm apart (about 1 3/4 in), the '
                 'oscillator bank\'s columns 44-45 mm, the knob rows 43.9-44.0 (OSC rows) and 40.5-46.4 (MODIFIERS). Positions are as '
                 'measured; the knobs\' rows are level to +-0.2 mm.',
            key_pitch=round(deck['pitch_mm'], 4), octave_mm=165.1),
        scale_angles=dict(adopted=angles, changed_from_design=angle_notes, print_rotation_removed_deg=meas['scales']['rotation_deg'],
                          radii=meas['scales']['radii']),
        registration=reg, trim_check=trim, accuracy_check=acc,
        accuracy='panel print (legends, scale numerals, lines) +-0.25 mm relative (5 other photos: 0.13-0.36 mm rms, mostly a common '
                 'shift); knob centres (tick rings) +-0.25 mm (0.15-0.26 mm rms against the others); frame width and placement of the '
                 'faceplate in the trim +-0.6 mm; rockers, lamps, jack (raised parts) +-0.8 mm; deck keys +-0.3 mm in x (key-plane fit 0.29 mm '
                 'rms), +-0.5 in y; deck wood edges and the left-hand controller +-0.5-1 mm, cheeks +-2 mm (parallax); knob skirts and heights '
                 'are estimates. See docs/panel.md.',
        colours=colour_table(meas, cc, deck),
        fonts=dict(
            panel_title='section titles (CONTROLLERS, OSCILLATOR BANK, MIXER, MODIFIERS, OUTPUT) and FILTER: a geometric sans, circular O '
                        'and C, pointed M: consistent with Futura Medium caps (no specimen compared). Cap height 8.4-8.75 mm (titles), 4.6 mm (FILTER).',
            panel_label='every other legend and the scale numerals: a bold geometric sans, consistent with Futura Bold / Demi caps; cap height '
                        '2.5-4.4 mm (labels, most 3.2-3.7), 2.25-2.9 mm (numerals, ON). The legends use the hyphen-minus ("OSCILLATOR - 1", "-2", "M-SEC.").',
            open_licence_stand_in='Futura is not free: Jost* (SIL OFL 1.1, a Futura revival) Medium and Bold set to each legend\'s measured box.',
            logos='the nameplate marks (moog, MUSIC INC., minimoog) are slots only: never drawn from the photos; fill them from the artwork pack.'),
        conventions=dict(
            frames='every element has frame "panel" or "deck"; x, y, bbox in that frame\'s mm; nx = x / frame w, ny = y / frame h',
            text='bbox = ink box at the 50 % level (caps: cap height to baseline); cap_h = its height; font = the class above',
            line='points = stroke centre line; stroke = printed width (0.7: the reissue drawing\'s 0.72 mm; the photos\' FWHM, 0.88 in the sharpest, includes their blur)',
            region='bbox, colour; corner_r (all corners), corner_r_bottom / corner_r_front (those corners only)',
            symbol='screws: d = head diameter; waveform glyphs: paths = stroke centre polylines, stroke = width',
            knob='x, y = centre of the printed tick ring (= the pot shaft); knob_d = the aluminium cap insert; base_d = the skirt; scale.angles_deg '
                 '(from 12 o\'clock, clockwise positive), r_inner / r_outer, long ticks; scale.marks = the numerals\' angles; rotation = '
                 'min/max angle, or the detents of the pointer knobs (range, waveform) with their values; index = the white dot or pointer line',
            rocker='bbox = the paddle seen straight-on; orientation h/v; on_side = the end pressed when on; split = where its two faces meet; '
                   'states; param',
            led='shape jewel: d = lens, bezel_d; led = what lights it',
            jack='nut_d, sleeve_d, hole_d',
            wheel='opening = the slot; face = the wheel\'s rim seen from above; travel (rest_y with the pitch wheel\'s centre detent)',
            key='points = outline of the visible top (white keys with their notches); midi = the reissue\'s numbering (low F = 41: the C above '
                'it is MIDI 48, reissue manual)',
            logo='brand-mark slot: bbox only, never traced; logo = the artwork pack\'s id',
            param='interactive elements carry a param hint (no driver yet: names follow the panel legends)'),
        elements=els + deck_els,
        ui_suggestions=[
            dict(id='ui_layout', type='note', note='Draw the panel above the deck (frames.placement): %.0f x %.0f mm and %.0f x %.0f mm, together '
                 'about 719 x 429 mm (1.68 : 1). At 2 px/mm the small legends (3.2 mm) are 6 px: offer a zoom.' % (PW, PH, deck_info['width'], deck_info['depth'])),
            dict(id='ui_tilt', type='note', note='The face is drawn undistorted (straight-on). The real panel leans back; a slight '
                 'vertical foreshortening of the panel frame (not of the deck) can suggest it, but keep x unscaled.'),
            dict(id='ui_brand_marks', type='note', note='The three nameplate logo elements are empty slots: draw the black plate, and the '
                 'marks only from the user\'s artwork pack.'),
        ],
    )
    json.dump(doc, open(out, 'w'), indent=1, ensure_ascii=False)
    cnt = defaultdict(int)
    for e in doc['elements']:
        cnt[(e['frame'], e['type'])] += 1
    print('wrote', out, len(doc['elements']), 'elements')
    for kk, n in sorted(cnt.items()):
        print('  ', kk, n)


if __name__ == '__main__':
    main()
