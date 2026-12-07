#!/usr/bin/env python3
"""Measure every element of the Minimoog front panel on the rectified master (docs/panel.md, "Method").

Usage: measure_panel.py MASTER_RECT_PNG OUT_JSON

Approximate positions (read off gridded zooms of the rectified master, +-1 mm) are refined
automatically:
  * knobs: the centre of the printed tick ring (measure_lib.fit_knob): every visible tick's outer end
    on a circle at its scale angle, its axis through the centre.  The leaning knob bodies hide part of
    each ring; the fit uses what shows.  The tick angles of the regular scales are design values the
    fit confirms; the time scale's and the large knobs' end ticks are pooled from the master itself.
  * text: the ink box (50 % level) of the print components whose centroids fall in the search box;
    the knobs' scale numerals are searched at their scale angle and radius.
  * lines: sub-pixel peak per row/column, extents by a run along the line.
  * rockers, lamps, jack, knob caps: colour or brightness blobs (as seen: these stand proud of the
    panel and lean with the camera; crosscheck.py measures them on the close straight photos).
Everything is mm in the panel frame (mm_common.py)."""
import json, math, os, sys
import numpy as np
import cv2

sys.path.insert(0, os.path.dirname(os.path.abspath(__file__)))
import mm_common as C
import measure_lib as L
from measure_lib import P

# id, function, param hint, knob style, scale, approximate centre (mm), section
KNOBS = [
    ('knob_tune', 'TUNE', 'tune', 'small', 'tune', (56.19, 86.65), 'controllers'),
    ('knob_glide', 'GLIDE', 'glide', 'small', 'n10', (33.61, 130.5), 'controllers'),
    ('knob_mod_mix', 'MODULATION MIX', 'mod_mix', 'small', 'n10', (78.77, 130.9), 'controllers'),
    ('knob_osc1_range', 'OSCILLATOR-1 RANGE', 'osc1_range', 'pointer', 'range', (141.66, 65.98), 'oscillator_bank'),
    ('knob_osc2_range', 'OSCILLATOR-2 RANGE', 'osc2_range', 'pointer', 'range', (141.76, 110.24), 'oscillator_bank'),
    ('knob_osc3_range', 'OSCILLATOR-3 RANGE', 'osc3_range', 'pointer', 'range', (141.76, 153.87), 'oscillator_bank'),
    ('knob_osc2_freq', 'OSCILLATOR-2 FREQUENCY', 'osc2_freq', 'large', 'large', (186.22, 109.13), 'oscillator_bank'),
    ('knob_osc3_freq', 'OSCILLATOR-3 FREQUENCY', 'osc3_freq', 'large', 'large', (186.12, 152.67), 'oscillator_bank'),
    ('knob_osc1_wave', 'OSCILLATOR-1 WAVEFORM', 'osc1_waveform', 'pointer', 'wave', (230.06, 66.08), 'oscillator_bank'),
    ('knob_osc2_wave', 'OSCILLATOR-2 WAVEFORM', 'osc2_waveform', 'pointer', 'wave', (230.16, 109.83), 'oscillator_bank'),
    ('knob_osc3_wave', 'OSCILLATOR-3 WAVEFORM', 'osc3_waveform', 'pointer', 'wave', (230.16, 153.47), 'oscillator_bank'),
    ('knob_osc1_volume', 'OSCILLATOR-1 VOLUME', 'osc1_volume', 'small', 'n10', (274.11, 65.58), 'mixer'),
    ('knob_osc2_volume', 'OSCILLATOR-2 VOLUME', 'osc2_volume', 'small', 'n10', (274.11, 109.63), 'mixer'),
    ('knob_osc3_volume', 'OSCILLATOR-3 VOLUME', 'osc3_volume', 'small', 'n10', (274.11, 152.72), 'mixer'),
    ('knob_ext_volume', 'EXTERNAL INPUT VOLUME', 'ext_volume', 'small', 'n10', (362.3, 87.86), 'mixer'),
    ('knob_noise_volume', 'NOISE VOLUME', 'noise_volume', 'small', 'n10', (362.3, 131.51), 'mixer'),
    ('knob_cutoff', 'CUTOFF FREQUENCY', 'cutoff', 'small', 'cutoff', (462.62, 66.08), 'modifiers'),
    ('knob_emphasis', 'EMPHASIS', 'emphasis', 'small', 'n10', (506.57, 65.98), 'modifiers'),
    ('knob_contour_amount', 'AMOUNT OF CONTOUR', 'contour_amount', 'small', 'n10', (550.31, 66.08), 'modifiers'),
    ('knob_filter_attack', 'FILTER ATTACK TIME', 'filter_attack', 'small', 'time', (462.52, 106.62), 'modifiers'),
    ('knob_filter_decay', 'FILTER DECAY TIME', 'filter_decay', 'small', 'time', (506.37, 106.87), 'modifiers'),
    ('knob_filter_sustain', 'FILTER SUSTAIN LEVEL', 'filter_sustain', 'small', 'n10', (550.36, 106.47), 'modifiers'),
    ('knob_loudness_attack', 'LOUDNESS ATTACK TIME', 'loudness_attack', 'small', 'time', (462.42, 152.87), 'modifiers'),
    ('knob_loudness_decay', 'LOUDNESS DECAY TIME', 'loudness_decay', 'small', 'time', (506.37, 152.87), 'modifiers'),
    ('knob_loudness_sustain', 'LOUDNESS SUSTAIN LEVEL', 'loudness_sustain', 'small', 'n10', (550.41, 152.72), 'modifiers'),
    ('knob_main_volume', 'MAIN OUTPUT VOLUME', 'main_volume', 'small', 'n10', (593.3, 65.98), 'output'),
    ('knob_phones_volume', 'PHONES VOLUME', 'phones_volume', 'small', 'n10', (593.3, 152.77), 'output'),
]
R0 = dict(n10=15.0, tune=15.0, cutoff=15.0, time=14.9, large=18.0, range=16.8, wave=16.6)

# legends: id, text, approximate ink box (mm), font class, group
TITLE, LABEL, SMALL = 'title', 'label', 'small'
TEXTS = [
    ('txt_tune', 'TUNE', (50.37, 60.97, 62.01, 64.79), LABEL, 'controllers'),
    ('txt_osc_mod_1', 'OSCILLATOR', (89.3, 71.6, 117.09, 75.71), LABEL, 'osc_mod'),
    ('txt_osc_mod_2', 'MODULATION', (87.89, 75.92, 118.79, 80.04), LABEL, 'osc_mod'),
    ('txt_osc_mod_on', 'ON', (110.47, 93.48, 116.99, 96.99), SMALL, 'osc_mod'),
    ('txt_glide', 'GLIDE', (26.69, 107.22, 40.13, 111.34), LABEL, 'controllers'),
    ('txt_mod_mix', 'MODULATION MIX', (57.49, 107.22, 100.04, 111.34), LABEL, 'controllers'),
    ('txt_mod_mix_osc3', 'OSC. 3', (61.0, 149.76, 74.95, 153.07), SMALL, 'controllers'),
    ('txt_mod_mix_noise', 'NOISE', (83.98, 149.76, 95.41, 153.07), SMALL, 'controllers'),
    ('txt_controllers', 'CONTROLLERS', (15.15, 173.84, 95.41, 183.48), TITLE, 'controllers'),
    ('txt_osc3_control_1', 'OSC. 3', (104.55, 130.8, 121.1, 135.01), SMALL, 'osc3_control'),
    ('txt_osc3_control_2', 'CONTROL', (104.35, 134.71, 121.6, 138.62), SMALL, 'osc3_control'),
    ('txt_range', 'RANGE', (133.44, 38.4, 149.19, 42.81), LABEL, 'oscillator_bank'),
    ('txt_osc1', 'OSCILLATOR - 1', (167.35, 38.4, 205.07, 43.32), LABEL, 'oscillator_bank'),
    ('txt_osc1_freq', 'FREQUENCY', (172.87, 44.02, 199.35, 48.33), SMALL, 'oscillator_bank'),
    ('txt_waveform', 'WAVEFORM', (217.02, 38.4, 243.4, 43.32), LABEL, 'oscillator_bank'),
    ('txt_osc2', 'OSCILLATOR - 2', (167.16, 81.64, 205.68, 86.55), LABEL, 'oscillator_bank'),
    ('txt_osc3', 'OSCILLATOR - 3', (167.16, 126.59, 206.08, 131.1), LABEL, 'oscillator_bank'),
    ('txt_oscillator_bank', 'OSCILLATOR  BANK', (122.7, 174.84, 232.47, 184.17), TITLE, 'oscillator_bank'),
    ('txt_mixer_volume', 'VOLUME', (264.58, 39.1, 283.74, 44.02), LABEL, 'mixer'),
    ('txt_ext_1', 'EXTERNAL', (350.55, 58.36, 372.83, 62.88), LABEL, 'mixer'),
    ('txt_ext_2', 'INPUT VOLUME', (344.83, 62.48, 379.04, 67.19), LABEL, 'mixer'),
    ('txt_overload', 'OVERLOAD', (381.36, 75.51, 406.44, 80.14), LABEL, 'mixer'),
    ('txt_noise_volume', 'NOISE VOLUME', (344.33, 108.63, 380.45, 113.54), LABEL, 'mixer'),
    ('txt_white', 'WHITE', (386.37, 113.34, 400.72, 117.96), LABEL, 'mixer'),
    ('txt_pink', 'PINK', (387.88, 145.65, 399.11, 150.06), LABEL, 'mixer'),
    ('txt_mix_on_1', 'ON', (324.27, 72.41, 331.8, 75.92), SMALL, 'mixer'),
    ('txt_mix_on_2', 'ON', (324.27, 94.58, 331.8, 98.19), SMALL, 'mixer'),
    ('txt_mix_on_3', 'ON', (324.27, 116.06, 331.8, 119.36), SMALL, 'mixer'),
    ('txt_mix_on_4', 'ON', (324.27, 138.02, 331.8, 141.44), SMALL, 'mixer'),
    ('txt_mix_on_5', 'ON', (324.27, 159.49, 331.8, 162.91), SMALL, 'mixer'),
    ('txt_mixer', 'MIXER', (321.75, 173.84, 355.87, 183.48), TITLE, 'mixer'),
    ('txt_filter_mod_1', 'FILTER', (417.98, 52.04, 432.12, 56.45), LABEL, 'filter_mod'),
    ('txt_filter_mod_2', 'MODULATION', (409.64, 56.15, 440.75, 60.77), LABEL, 'filter_mod'),
    ('txt_filter_mod_on', 'ON', (431.52, 71.6, 438.24, 75.51), SMALL, 'filter_mod'),
    ('txt_kbd_1_on', 'ON', (431.52, 77.12, 438.24, 80.93), SMALL, 'keyboard_control'),
    ('txt_kbd_1', '1', (407.44, 84.25, 410.65, 88.66), SMALL, 'keyboard_control'),
    ('txt_kbd_ctrl_1', 'KEYBOARD', (412.46, 93.18, 436.83, 97.39), LABEL, 'keyboard_control'),
    ('txt_kbd_ctrl_2', 'CONTROL', (413.97, 97.19, 435.43, 101.3), LABEL, 'keyboard_control'),
    ('txt_kbd_2', '2', (407.44, 104.62, 410.65, 108.93), SMALL, 'keyboard_control'),
    ('txt_kbd_2_on', 'ON', (431.82, 112.24, 438.24, 116.06), SMALL, 'keyboard_control'),
    ('txt_cutoff', 'CUTOFF  FREQUENCY', (439.15, 39.41, 486.1, 44.02), LABEL, 'modifiers'),
    ('txt_filter', 'FILTER', (496.73, 33.28, 516.4, 39.0), TITLE, 'modifiers'),
    ('txt_emphasis', 'EMPHASIS', (494.93, 39.7, 517.5, 44.02), LABEL, 'modifiers'),
    ('txt_amount_1', 'AMOUNT', (539.77, 35.08, 560.44, 39.3), LABEL, 'modifiers'),
    ('txt_amount_2', 'OF CONTOUR', (534.76, 39.41, 565.56, 44.02), LABEL, 'modifiers'),
    ('txt_f_attack', 'ATTACK TIME', (447.57, 84.85, 477.67, 89.17), LABEL, 'filter_contour'),
    ('txt_f_decay', 'DECAY TIME', (492.92, 84.65, 520.01, 89.17), LABEL, 'filter_contour'),
    ('txt_f_sustain', 'SUSTAIN LEVEL', (533.55, 84.65, 566.96, 89.17), LABEL, 'filter_contour'),
    ('txt_f_attack_msec', 'M-SEC.', (442.76, 119.36, 456.6, 123.57), SMALL, 'filter_contour'),
    ('txt_f_attack_sec', 'SEC.', (469.14, 119.36, 477.67, 123.57), SMALL, 'filter_contour'),
    ('txt_f_decay_msec', 'M-SEC.', (486.39, 119.36, 500.65, 123.57), SMALL, 'filter_contour'),
    ('txt_f_decay_sec', 'SEC.', (512.98, 119.36, 521.42, 123.57), SMALL, 'filter_contour'),
    ('txt_loudness_contour', 'LOUDNESS CONTOUR', (473.86, 125.08, 540.38, 130.8), LABEL, 'loudness_contour'),
    ('txt_l_attack', 'ATTACK TIME', (447.57, 130.1, 477.67, 134.71), LABEL, 'loudness_contour'),
    ('txt_l_decay', 'DECAY TIME', (492.41, 130.1, 520.01, 134.71), LABEL, 'loudness_contour'),
    ('txt_l_sustain', 'SUSTAIN LEVEL', (534.05, 130.1, 567.27, 134.71), LABEL, 'loudness_contour'),
    ('txt_l_attack_msec', 'M-SEC.', (442.76, 165.71, 456.6, 169.83), SMALL, 'loudness_contour'),
    ('txt_l_attack_sec', 'SEC.', (469.14, 165.71, 477.67, 169.83), SMALL, 'loudness_contour'),
    ('txt_l_decay_msec', 'M-SEC.', (486.39, 165.71, 500.65, 169.83), SMALL, 'loudness_contour'),
    ('txt_l_decay_sec', 'SEC.', (512.98, 165.71, 521.42, 169.83), SMALL, 'loudness_contour'),
    ('txt_modifiers', 'MODIFIERS', (468.14, 173.84, 528.53, 183.48), TITLE, 'modifiers'),
    ('txt_main_volume', 'VOLUME', (583.92, 39.1, 603.08, 44.02), LABEL, 'output'),
    ('txt_main_output', 'MAIN OUTPUT', (615.01, 39.1, 647.12, 44.02), LABEL, 'output'),
    ('txt_main_output_on', 'ON', (637.89, 71.2, 644.72, 74.82), SMALL, 'output'),
    ('txt_a440', 'A-440', (585.62, 99.9, 601.27, 103.91), LABEL, 'output'),
    ('txt_a440_on', 'ON', (600.37, 114.65, 606.99, 118.56), SMALL, 'output'),
    ('txt_phones_volume', 'VOLUME', (583.92, 130.1, 603.08, 134.81), LABEL, 'output'),
    ('txt_phones', 'PHONES', (621.74, 130.1, 640.41, 134.81), LABEL, 'output'),
    ('txt_output', 'OUTPUT', (589.93, 173.84, 634.69, 183.48), TITLE, 'output'),
    ('txt_power', 'POWER', (659.47, 126.98, 676.22, 131.41), LABEL, 'power'),
    ('txt_power_on', 'ON', (663.78, 134.41, 670.5, 138.02), SMALL, 'power'),
]

# rockers: id, function, param hint, colour class, orientation, approximate box as seen (mm), ON side
ROCKERS = [
    ('sw_osc_mod', 'OSCILLATOR MODULATION', 'osc_modulation', 'orange', 'h', (90.5, 80.54, 116.58, 91.07), 'right'),
    ('sw_osc3_control', 'OSC. 3 CONTROL', 'osc3_control', 'orange', 'v', (104.55, 138.72, 115.59, 166.32), 'top'),
    ('sw_mix_osc1', 'OSCILLATOR-1 ON', 'osc1_on', 'blue', 'h', (303.2, 57.96, 331.29, 70.01), 'right'),
    ('sw_mix_ext', 'EXTERNAL INPUT ON', 'ext_on', 'blue', 'h', (303.2, 80.04, 331.29, 92.07), 'right'),
    ('sw_mix_osc2', 'OSCILLATOR-2 ON', 'osc2_on', 'blue', 'h', (303.2, 102.1, 331.29, 114.15), 'right'),
    ('sw_mix_noise', 'NOISE ON', 'noise_on', 'blue', 'h', (303.2, 124.18, 331.29, 136.22), 'right'),
    ('sw_mix_osc3', 'OSCILLATOR-3 ON', 'osc3_on', 'blue', 'h', (303.2, 145.25, 331.29, 157.29), 'right'),
    ('sw_noise_color', 'WHITE / PINK', 'noise_color', 'blue', 'v', (386.47, 117.15, 399.51, 144.75), 'top'),
    ('sw_filter_mod', 'FILTER MODULATION', 'filter_modulation', 'orange', 'h', (408.55, 60.97, 437.64, 72.01), 'right'),
    ('sw_kbd_1', 'KEYBOARD CONTROL 1', 'keyboard_control_1', 'orange', 'h', (408.55, 81.03, 437.64, 92.07), 'right'),
    ('sw_kbd_2', 'KEYBOARD CONTROL 2', 'keyboard_control_2', 'orange', 'h', (408.55, 101.11, 437.64, 112.14), 'right'),
    ('sw_main_output', 'MAIN OUTPUT', 'main_output_on', 'blue', 'h', (616.22, 57.46, 643.31, 70.01), 'right'),
    ('sw_a440', 'A-440', 'a440', 'blue', 'h', (580.1, 105.12, 607.19, 114.65), 'right'),
    ('sw_power', 'POWER', 'power', 'black', 'v', (661.37, 139.23, 673.41, 166.32), 'top'),
]


def knob_scale_labels(img, k, c, scale):
    """The scale numerals of one knob: each searched round its scale angle at the label radius."""
    out = []
    labels = L.SCALES[scale]['labels']
    rl = L.LABEL_R.get(scale, 19.0)
    for txt, ang in labels:
        p = np.array(c) + rl * L.unit(ang)
        w = 1.5 * len(txt.replace("'", '')) + (0.7 if "'" in txt else 0) + 1.0
        box = (p[0] - w / 2 - 0.8, p[1] - 2.3, p[0] + w / 2 + 0.8, p[1] + 2.3)

        bb = img.ink_bbox(box, margin=0.2, keep=L.label_keep(c, scale, txt))
        out.append(dict(text=txt, angle=ang, bbox=bb, search=box))
    return out


# the waveform glyphs, in each WAVEFORM knob's detent order (-75 ... 75 deg); oscillator 3 has a
# reverse sawtooth in place of the sawtooth-triangle
GLYPHS = ['triangle', 'saw_triangle', 'sawtooth', 'square', 'wide_pulse', 'narrow_pulse']
GLYPHS_OSC3 = ['triangle', 'reverse_sawtooth', 'sawtooth', 'square', 'wide_pulse', 'narrow_pulse']


def wave_glyphs(img, kid, c):
    out = []
    names = GLYPHS_OSC3 if 'osc3' in kid else GLYPHS
    for name, ang in zip(names, L.SCALES['wave']['ticks']):
        p = np.array(c) + 20.4 * L.unit(ang)
        box = (p[0] - 2.6, p[1] - 2.4, p[0] + 2.6, p[1] + 2.4)

        def keep(xs, ys, c=c):
            rr = np.hypot(xs.mean() - c[0], ys.mean() - c[1])
            return rr > 18.0 and np.ptp(ys) < 4.5 and np.ptp(xs) < 5.0
        bb = img.ink_bbox(box, margin=0.3, keep=keep)
        out.append(dict(glyph=name, angle=ang, bbox=bb, search=box))
    return out


def measure_knobs(img):
    res = {}
    for kid, fn, param, style, scale, c0, sec in KNOBS:
        r = L.fit_knob(img, c0, L.SCALES[scale]['ticks'], R0[scale], short=scale in ('range', 'wave'))
        res[kid] = dict(r, function=fn, param=param, style=style, scale=scale, section=sec)
    # pool the measured tick angles per scale (the time scale and the large knobs' end ticks differ
    # from the reissue drawing), then refit with the pooled angles
    pooled = {}
    for kid, r in res.items():
        for t in r['ticks']:
            pooled.setdefault(r['scale'], {}).setdefault(t['nominal'], []).append(t['angle'])
    # a common rotation of the print (all regular rings)
    offs = [a - nom for s in ('n10', 'tune', 'cutoff') for nom, v in pooled.get(s, {}).items() for a in v]
    rot = float(np.median(offs))
    angle_table = {}
    for s, d in pooled.items():
        tab = []
        for nom in L.SCALES[s]['ticks']:
            v = d.get(nom, [])
            meas = float(np.median(v)) - rot if v else None
            tab.append(dict(nominal=nom, measured=None if meas is None else round(meas, 2), n=len(v),
                            sd=round(float(np.std(v)), 2) if len(v) > 1 else None))
        angle_table[s] = tab
    # adopted angles: regular scales and detents keep the design values (|measured - nominal| < 1 deg);
    # the others take the measured value rounded to 0.5 deg
    adopted = {}
    for s, tab in angle_table.items():
        a = []
        for t in tab:
            m = t['measured']
            if m is None or abs(m - t['nominal']) < 1.0:
                a.append(t['nominal'])
            else:
                a.append(round(m * 2) / 2)
        adopted[s] = a
    for kid, fn, param, style, scale, c0, sec in KNOBS:
        angs = [a + rot for a in adopted[scale]]
        r = L.fit_knob(img, res[kid]['c'], angs, res[kid]['R'], short=scale in ('range', 'wave'))
        for t in r['ticks']:
            t['nominal'] = round(t['nominal'] - rot, 2)
        res[kid].update(r)
    # ring radii per scale: outer ends (fit), the innermost visible tick start
    radii = {}
    for s in set(r['scale'] for r in res.values()):
        Rs = [r['R'] for r in res.values() if r['scale'] == s]
        rin = [t['r_in'] for r in res.values() if r['scale'] == s for t in r['ticks']]
        radii[s] = dict(r_outer=round(float(np.median(Rs)), 2), r_outer_sd=round(float(np.std(Rs)), 2),
                        r_inner_min=round(float(np.percentile(rin, 5)), 2) if rin else None,
                        tick_w=round(float(np.median([t['w'] for r in res.values() if r['scale'] == s for t in r['ticks']])), 2))
    # long ticks: per scale and angle, the outer radius against the ring's
    for kid, r in res.items():
        r['labels'] = knob_scale_labels(img, kid, r['c'], r['scale'])
        if r['scale'] == 'wave':
            r['glyphs'] = wave_glyphs(img, kid, r['c'])
        # the aluminium cap as seen (it leans with the camera)
        cap = L.bright_blob(img, (r['c'][0] - 14, r['c'][1] - 14, r['c'][0] + 14, r['c'][1] + 14))
        r['cap_seen'] = cap
    return res, dict(rotation_deg=round(rot, 3), angles=angle_table, adopted=adopted, radii=radii)


def measure_texts(img):
    out = {}
    for tid, txt, box, cls, grp in TEXTS:
        def keep(xs, ys):
            big = cls == TITLE
            return len(xs) < (8000 if big else 1500) and np.ptp(ys) < (12 if big else 4.2) and np.ptp(xs) < (14 if big else 8)
        bb = img.ink_bbox(box, margin=0.3, keep=keep)
        out[tid] = dict(text=txt, bbox=bb, search=box, cls=cls, group=grp)
    return out


def measure_lines(img):
    lines = {}
    # section dividers: runs of the thin white line from the top of the photo to the bottom edge
    for lid, x0 in (('div_controllers_osc', 103.57), ('div_osc_mixer', 252.64), ('div_mixer_modifiers', 425.03),
                    ('div_modifiers_output', 571.22), ('div_output_power', 653.15)):
        ys = np.arange(28.0, 196.9, 0.125)
        xs = [L.vline_x(img, x0, y, half=1.0, hh=0.06) for y in ys]
        on = np.array([x is not None for x in xs])
        segs = []
        i = 0
        while i < len(ys):
            if on[i]:
                j = i
                while j + 1 < len(ys) and (on[j + 1] or (j + 2 < len(ys) and on[j + 2])):
                    j += 1
                if ys[j] - ys[i] > 1.0:
                    segs.append([float(ys[i]), float(ys[j])])
                i = j + 1
            else:
                i += 1
        xv = np.array([x for x in xs if x is not None])
        w = np.median([L.line_width(img, x0, y) or np.nan for y in np.arange(50, 190, 5.0)])
        lines[lid] = dict(x=float(np.median(xv)), x_sd=float(np.std(xv)), segments=segs, stroke=float(w))
    # LOUDNESS CONTOUR line across MODIFIERS
    xs = np.arange(420.35, 576.05, 0.125)
    ys = [L.hline_y(img, x, 124.68, half=0.9, hw=0.06) for x in xs]
    on = [(x, y) for x, y in zip(xs, ys) if y is not None and not (472.75 < x < 542.12)]
    yv = np.array([y for x, y in on])
    xon = [x for x, y in zip(xs, ys) if y is not None]
    lines['line_loudness'] = dict(y=float(np.median(yv)), y_sd=float(np.std(yv)), x0=float(min(xon)), x1=float(max(xon)),
                                  stroke=float(np.median([L.line_width(img, x, 124.68, vertical=False) or np.nan
                                                          for x in (441, 451, 461, 551, 561)])))
    # mixer connector lines: from a volume knob's 8 to its rocker, from rockers 2 and 4 to the 2 of
    # the EXTERNAL INPUT and NOISE knobs
    for lid, y0, xa, xb in (('line_mix_osc1', 65.69, 290.11, 310.17), ('line_mix_osc2', 109.73, 290.11, 310.17),
                            ('line_mix_osc3', 152.87, 290.11, 310.17), ('line_mix_ext', 87.88, 325.24, 346.3),
                            ('line_mix_noise', 131.58, 325.24, 346.3)):
        xs = np.arange(xa, xb, 0.125)
        ys = [L.hline_y(img, x, y0, half=0.8, hw=0.06, contrast=20) for x in xs]
        pts = [(x, y) for x, y in zip(xs, ys) if y is not None]
        # longest run
        runs, cur = [], []
        for x, y in pts:
            if cur and x - cur[-1][0] > 0.5:
                runs.append(cur)
                cur = []
            cur.append((x, y))
        if cur:
            runs.append(cur)
        best = max(runs, key=len)
        bx = np.array(best)
        lines[lid] = dict(y=float(np.median(bx[:, 1])), x0=float(bx[0, 0]), x1=float(bx[-1, 0]),
                          stroke=float(np.median([L.line_width(img, x, y0, vertical=False) or np.nan
                                                  for x in np.linspace(bx[0, 0] + 0.5, bx[-1, 0] - 0.5, 5)])))
    return lines


def colour_mask(img, cls):
    r, g, b = img.rgb[..., 0], img.rgb[..., 1], img.rgb[..., 2]
    if cls == 'orange':
        return ((r > 120) & (r - b > 60) & (r - g > 35)).astype(np.uint8)
    if cls == 'blue':
        return ((b > 70) & (b - r > 35) & (b >= g)).astype(np.uint8)
    raise ValueError(cls)


def measure_rockers(img):
    out = {}
    for rid, fn, param, cls, ori, box, on in ROCKERS:
        x0, y0, x1, y1 = box
        if cls == 'black':
            # the black power rocker in its frame: bright frame edges round a dark paddle
            sub = img.crop(x0, y0, x1, y1)
            prof_x = sub.mean(axis=0)
            prof_y = sub.mean(axis=1)
            out[rid] = dict(function=fn, param=param, cls=cls, orient=ori, on_side=on, seen_bbox=None,
                            profile_x=prof_x.tolist(), profile_y=prof_y.tolist(), search=box)
            continue
        m = colour_mask(img, cls)
        X0, Y0, X1, Y1 = int(x0 * P), int(y0 * P), int(x1 * P), int(y1 * P)
        sub = m[Y0:Y1, X0:X1]
        n, lab, st, cen = cv2.connectedComponentsWithStats(sub, 8)
        if n < 2:
            out[rid] = None
            continue
        i = 1 + int(np.argmax(st[1:, 4]))
        mm = (lab == i).astype(np.uint8)
        mm = cv2.morphologyEx(mm, cv2.MORPH_CLOSE, np.ones((5, 5), np.uint8))
        ys, xs = np.nonzero(mm)
        bb = [x0 + xs.min() / P, y0 + ys.min() / P, x0 + (xs.max() + 1) / P, y0 + (ys.max() + 1) / P]
        # robust extents: the 2nd/98th percentile of the filled rows/columns
        colsum = mm.sum(axis=0)
        rowsum = mm.sum(axis=1)
        cx = np.nonzero(colsum > 0.4 * colsum.max())[0]
        cy = np.nonzero(rowsum > 0.4 * rowsum.max())[0]
        core = [x0 + cx.min() / P, y0 + cy.min() / P, x0 + (cx.max() + 1) / P, y0 + (cy.max() + 1) / P]
        # brightness profile along the paddle (the step between its two halves)
        g = img.gray[Y0:Y1, X0:X1]
        if ori == 'h':
            prof = [float(g[:, j][mm[:, j] > 0].mean()) if mm[:, j].sum() > 3 else np.nan for j in range(mm.shape[1])]
        else:
            prof = [float(g[j, :][mm[j, :] > 0].mean()) if mm[j, :].sum() > 3 else np.nan for j in range(mm.shape[0])]
        rgbm = img.rgb[Y0:Y1, X0:X1][mm > 0]
        out[rid] = dict(function=fn, param=param, cls=cls, orient=ori, on_side=on, seen_bbox=bb, core_bbox=core,
                        profile=prof, rgb_median=np.median(rgbm, axis=0).tolist(),
                        rgb_light=np.percentile(rgbm, 80, axis=0).tolist(), search=box)
    return out


def measure_round_parts(img):
    """Lamps and the jack, as seen: centroid and size of their bright/coloured parts."""
    out = {}
    # POWER: red jewel
    r, g, b = img.rgb[..., 0], img.rgb[..., 1], img.rgb[..., 2]
    red = ((r > 110) & (r - g > 60) & (r - b > 50)).astype(np.uint8)
    for pid, box in (('lamp_power', (658.39, 111.15, 674.36, 127.21)),):
        X0, Y0 = int(box[0] * P), int(box[1] * P)
        sub = red[Y0:int(box[3] * P), X0:int(box[2] * P)]
        ys, xs = np.nonzero(sub)
        out[pid] = dict(c=[box[0] + (xs.mean() + 0.5) / P, box[1] + (ys.mean() + 0.5) / P],
                        bbox=[box[0] + xs.min() / P, box[1] + ys.min() / P, box[0] + (xs.max() + 1) / P,
                              box[1] + (ys.max() + 1) / P], rgb=np.median(img.rgb[Y0:int(box[3] * P), X0:int(box[2] * P)][sub > 0], axis=0).tolist())
    # the PHONES jack nut: a circle fitted to its brightest pixels.
    # The OVERLOAD bezel (black on black) defeats a fit: its centre and size were read off a gridded
    # zoom of the master (lemus_panel.py LAMP_OVERLOAD); here it only masks the cross-check's patches
    out['lamp_overload'] = dict(c=[394.6, 87.0], r_out=7.6, note='read off a zoom of the master')
    for pid, c0, rr in (('jack_phones', (630.84, 152.66), 8.0),):
        sub = img.crop(c0[0] - rr, c0[1] - rr, c0[0] + rr, c0[1] + rr)
        thr = np.percentile(sub, 90)
        ys, xs = np.nonzero(sub > thr)
        X = (xs + 0.5) / P + c0[0] - rr
        Y = (ys + 0.5) / P + c0[1] - rr
        A = np.c_[2 * X, 2 * Y, np.ones_like(X)]
        sol, *_ = np.linalg.lstsq(A, X ** 2 + Y ** 2, rcond=None)
        cx, cy = sol[0], sol[1]
        rad = math.sqrt(sol[2] + cx ** 2 + cy ** 2)
        d = np.hypot(X - cx, Y - cy)
        out[pid] = dict(c=[float(cx), float(cy)], r_ring=float(rad), r_out=float(np.percentile(d, 97)),
                        r_in=float(np.percentile(d, 3)))
    return out


def measure_faceplate(img, rect):
    """The faceplate's bottom edge and corners, the end plates as far as the master shows them."""
    out = {}
    fb = rect['lines']['fp_bottom']['at']
    out['bottom_y'] = fb
    out['left_x'] = rect['lines']['fp_left']['at']
    out['right_x'] = rect['lines']['fp_right']['at']
    # bottom corners: where the bottom edge starts to curve up (row-wise edge x near the corners)
    for side, xe, sgn in (('left', out['left_x'], -1), ('right', out['right_x'], +1)):
        pts = []
        for y in np.arange(fb - 6.0, fb - 0.05, 0.125):
            # faceplate dark vs the bright end plate / background beyond the corner
            x = L.edge(img, None, y, xe, sgn, half=2.5, hw=0.06)
            if x is not None:
                pts.append((float(y), x))
        out[side + '_corner_profile'] = pts
    # the master's visible top: the photo was cropped just under the trim strip
    col = img.gray[:, int(300 * P):int(320 * P)].mean(axis=1)
    nz = np.nonzero(col > 5)[0]
    out['photo_top_y'] = float(nz.min() / P) if len(nz) else None
    return out


def colours(img, knobs, rockers):
    fp = img.crop(15, 35, 670, 189)
    ink = img.white()
    g = img.gray
    rgb = img.rgb
    mask = np.zeros(g.shape, bool)
    mask[int(35 * P):int(189 * P), int(15 * P):int(670 * P)] = True
    ground = rgb[mask & (g < np.percentile(fp, 40))]
    titles = []
    for tid, bb in (('c', (15.14, 173.82, 95.38, 183.51)), ('m', (468.16, 173.82, 528.54, 183.51))):
        sub = rgb[int(bb[1] * P):int(bb[3] * P), int(bb[0] * P):int(bb[2] * P)]
        gg = sub.mean(axis=2)
        titles.append(sub[gg > np.percentile(gg, 85)])
    titles = np.concatenate(titles)
    out = dict(faceplate=np.median(ground, axis=0).tolist(), print_white=np.median(titles, axis=0).tolist())
    for cls in ('orange', 'blue'):
        v = [r['rgb_median'] for r in rockers.values() if r and r.get('cls') == cls]
        vl = [r['rgb_light'] for r in rockers.values() if r and r.get('cls') == cls]
        out['rocker_' + cls] = np.median(v, axis=0).tolist()
        out['rocker_' + cls + '_light'] = np.median(vl, axis=0).tolist()
    caps = []
    for r in knobs.values():
        if r.get('cap_seen'):
            c, d = r['cap_seen']['c'], r['cap_seen']['d']
            sub = rgb[int((c[1] - d / 4) * P):int((c[1] + d / 4) * P), int((c[0] - d / 4) * P):int((c[0] + d / 4) * P)]
            caps.append(np.median(sub.reshape(-1, 3), axis=0))
    out['knob_cap'] = np.median(caps, axis=0).tolist()
    # end plate (right, the master shows it best)
    sub = rgb[int(49 * P):int(179 * P), int(681.6 * P):int(683.6 * P)].reshape(-1, 3)
    out['end_plate'] = np.median(sub, axis=0).tolist()
    return out


def main():
    master, out = sys.argv[1:3]
    img = L.Img(master)
    img.white()
    rect = json.load(open(os.path.join(os.path.dirname(master), 'master_rect.json')))
    knobs, scales = measure_knobs(img)
    texts = measure_texts(img)
    lines = measure_lines(img)
    rockers = measure_rockers(img)
    rounds = measure_round_parts(img)
    face = measure_faceplate(img, rect)
    cols = colours(img, knobs, rockers)
    # parallax as seen: cap centre minus ring centre
    for k, r in knobs.items():
        if r.get('cap_seen'):
            r['cap_offset'] = [r['cap_seen']['c'][0] - r['c'][0], r['cap_seen']['c'][1] - r['c'][1]]
    res = dict(master=os.path.relpath(master, C.ROOT), ink_threshold=dict(ground=img.ground, ink=img.ink, level=img.white_lo),
               knobs=knobs, scales=scales, texts=texts, lines=lines, rockers=rockers, round_parts=rounds,
               faceplate=face, colours=cols)
    json.dump(res, open(out, 'w'), indent=1, default=lambda o: float(o) if isinstance(o, np.floating) else str(o))
    # report
    print('ink: ground %.1f ink %.1f level %.1f' % (img.ground, img.ink, img.white_lo))
    print('print rotation %.3f deg' % scales['rotation_deg'])
    for s, tab in scales['angles'].items():
        print(s, ' '.join('%g:%s' % (t['nominal'], '-' if t['measured'] is None else '%.2f' % t['measured']) for t in tab))
    print('radii', scales['radii'])
    for k, r in knobs.items():
        miss = [l['text'] for l in r['labels'] if l['bbox'] is None]
        print('%-22s c=(%7.2f,%7.2f) R=%.2f n=%2d rms=%.3f  cap off %s  missing labels %s' % (
            k, r['c'][0], r['c'][1], r['R'], r['n'], r['rms'],
            None if not r.get('cap_offset') else '(%.2f,%.2f)' % tuple(r['cap_offset']), miss))
    for t, v in texts.items():
        if v['bbox'] is None:
            print('TEXT NOT FOUND', t)
    for k, v in lines.items():
        print(k, {a: (round(b, 2) if isinstance(b, float) else b) for a, b in v.items()})
    for k, v in rockers.items():
        if v and v.get('seen_bbox'):
            print(k, 'seen', [round(a, 2) for a in v['seen_bbox']], 'core', [round(a, 2) for a in v['core_bbox']])
    for k, v in rounds.items():
        print(k, {a: (np.round(b, 2).tolist() if isinstance(b, (list, float)) else b) for a, b in v.items()})
    print('colours', {k: C.hexc(v) for k, v in cols.items()})


if __name__ == '__main__':
    main()
