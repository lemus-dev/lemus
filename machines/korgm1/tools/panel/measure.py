"""The M1's top surface as measured from a photo, written to docs/panel.json in millimetres.

Source: Wikimedia Commons, "Korg M1 (2017-02-10 22.06.29 by deepsonic).jpg" (2048 x 723 px,
CC BY 2.0), a near-orthographic top view of a whole unit. Scale from the body's outline found in
the image (x 24-2020 px, y 25-688 px) against the specification's 1058 x 356 mm: 1.887 px/mm across,
1.862 px/mm deep (the depth slightly foreshortened). Every position below is that photo's pixel
coordinate read off zoomed crops with a 5-px grid (tools in the private notes), about +-1 px
(+-0.6 mm). Round keys from a Hough transform of the key domes; the keyboard from its edges (36
white keys over 1569 px: 23.1 mm each). Colours are the photo's medians over each surface.

The rear panel: Commons, "Korg M1 - backside (2017-02-15 18.29.28 by deepsonic).jpg" (2048 x 866,
CC BY 2.0), contrast-enhanced to read it. Across, 1.852 px/mm from the rear face's width at the
jacks' height (x 40.7-1999.6 px for 1058 mm); down, 0.955 of that (the DIN sockets are 27.5 px wide
and 26.3 px tall: the photo looks slightly down on the face), from the face's top edge (y 397 px).
About +-2 mm (the face's ends converge a little in the photo). Seen from behind, as a user does.

  python3 measure.py > ../../docs/panel.json
"""
import json

SX, SY, OX, OY = 1.887, 1.862, 24.0, 25.0


def X(px):
    return round((px - OX) / SX, 1)


def Y(px):
    return round((px - OY) / SY, 1)


def box(x0, y0, x1, y1):
    return [X(x0), Y(y0), round((x1 - x0) / SX, 1), round((y1 - y0) / SY, 1)]


def pt(x, y):
    return [X(x), Y(y)]


KEY_D = round(20.5 / SX, 1)   # the round keys' domes
CAP = 1.9                      # legend cap height (mm)

# the switch matrix (row, column) and the lamp (port C row value, bit), from the OS (docs/panel.md)
round_keys = [
    # mode keys: two columns, four rows; the lamp is in the key
    ('INT', 571.5, 210.5, (0, 2), None), ('CARD', 605, 210.5, (0, 3), None),
    ('COMBI', 571.5, 244.5, (0, 4), (0xE, 4)), ('EDIT COMBI', 605, 244.5, (0, 5), (0x5, 4)),
    ('PROG', 571.5, 277.5, (1, 2), (0xE, 5)), ('EDIT PROG', 605, 277.5, (1, 3), (0x5, 5)),
    ('SEQ', 571.5, 313, (1, 4), (0xE, 6)), ('GLOBAL', 605, 313, (1, 5), (0x5, 6)),
    # the numeric pad
    ('7', 1258, 208, (5, 2), None), ('8', 1293, 208, (5, 3), None), ('9', 1327.5, 208, (5, 4), None),
    ('4', 1258, 242.5, (4, 4), None), ('5', 1293, 242.5, (5, 0), None), ('6', 1327.5, 242.5, (5, 1), None),
    ('1', 1258, 277, (4, 1), None), ('2', 1293, 277, (4, 2), None), ('3', 1327.5, 277, (4, 3), None),
    ('BANK HOLD', 1258, 312, (3, 0), (0x3, 4)), ('0', 1293, 312, (4, 0), None), ('COMPARE', 1327.5, 312, (3, 1), (0x3, 5)),
    ('REC', 1362, 277, (3, 2), (0x3, 6)), ('START/STOP', 1362, 312, (3, 3), (0x3, 7)),
]
# legend positions: mode keys above (centred), the pad's digits above, REC and START/STOP to the right
mode_label_y = {210.5: 192, 244.5: 227, 277.5: 261, 313: 296}
pad_label_y = {208: 190, 242.5: 225, 277: 259.5, 312: 295}

keys = []
for name, x, y, sw, led in round_keys:
    k = {'id': name, 'c': pt(x, y), 'd': KEY_D, 'switch': list(sw)}
    if led:
        k['lamp'] = [led[0], led[1]]
    if name in ('REC', 'START/STOP'):
        k['label'] = {'text': name, 'at': pt(1376, y + 0.5), 'align': 'left'}
    elif x < 700:
        k['label'] = {'text': name, 'at': pt(x, mode_label_y[y])}
    else:
        k['label'] = {'text': name, 'at': pt(x, pad_label_y[y])}
    keys.append(k)

# rectangular keys: UP/DOWN, PAGE+/-, the cursor keys A-H
rect_keys = [
    {'id': 'UP', 'box': box(731, 215, 760, 227), 'switch': [2, 0], 'label': {'text': 'UP', 'at': pt(745.5, 209)}},
    {'id': 'DOWN', 'box': box(731, 240, 760, 253), 'switch': [2, 1], 'label': {'text': 'DOWN', 'at': pt(745.5, 236.5)}},
    {'id': 'PAGE+', 'box': box(1143, 215, 1174, 227), 'switch': [6, 5], 'label': {'text': 'PAGE +', 'at': pt(1158.5, 207)}},
    {'id': 'PAGE-', 'box': box(1143, 241, 1174, 254), 'switch': [6, 4], 'label': {'text': 'PAGE −', 'at': pt(1158.5, 234.5)}},
]
cursor_sw = [(2, 2), (2, 3), (2, 4), (2, 5), (6, 0), (6, 1), (6, 2), (6, 3)]
for i, letter in enumerate('ABCDEFGH'):
    cx = 825 + 36.4 * i
    rect_keys.append({'id': letter, 'box': box(cx - 17, 291, cx + 17, 299), 'switch': list(cursor_sw[i]),
                      'label': {'text': letter, 'at': pt(cx, 285)}})

panel = {
    'source': __doc__.strip().split('\n\n')[1].replace('\n', ' '),
    'units': 'mm from the body\'s top left corner, x to the right, y towards the player',
    'width': 1058.0, 'height': 356.0,
    'colours': {
        'body': '#24232b', 'cheek': '#1f1e25', 'legend': '#9da0aa', 'bezel': '#0b0a08',
        'lcd_frame': '#3a3a3e', 'lcd_glass': '#1f1d17', 'lcd_ink': '#b8d040', 'lcd_unlit': '#2a2c18',
        'key': '#212228', 'key_rim': '#3d3e46', 'lamp': '#ff4a2a', 'rect_key': '#16161a',
        'white_key': '#e6e6e5', 'black_key': '#1e1e27', 'ridge': '#34343c', 'slot': '#020204',
        'slider_cap': '#18181c', 'slider_mark': '#7aa8e8', 'scale': '#8a8c94',
    },
    'legend_cap': CAP,
    'body': {'corner': 9.0},
    'ridges': [Y(361.7), Y(371.7), Y(381.7), Y(390)],
    'keyboard': {'box': box(390, 400, 1959, 673), 'opening': box(385, 398, 1962, 688), 'white': 36, 'first_note': 36,
                 'black_length': round((585 - 400) / SY, 1), 'black_width_of_white': 0.58},
    'joystick': {'housing': box(128, 462, 315, 592), 'centre': pt(222, 527), 'travel': 9.0, 'adc_x': 0, 'adc_y': 1},
    'sliders': [
        {'id': 'MASTER VOLUME', 'param': 'volume', 'slot': box(276, 187, 299, 314), 'cap': [round(17 / SX, 1), round(45 / SY, 1)],
         'travel': [Y(209.5), Y(291.5)], 'scale_x': [X(268), X(275)], 'bars': [[Y(205), Y(228)], [Y(287), Y(313)]],
         'ticks': [Y(233 + 6.25 * i) for i in range(9)],
         'label': [{'text': 'MASTER', 'at': pt(287.5, 190)}, {'text': 'VOLUME', 'at': pt(287.5, 197)}]},
        {'id': 'VALUE', 'adc': 5, 'slot': box(690, 204, 708, 313), 'cap': [round(15 / SX, 1), round(45 / SY, 1)],
         'travel': [Y(226.5), Y(290.5)], 'scale_x': [X(679), X(686)], 'bars': [[Y(204), Y(229)], [Y(287), Y(313)]],
         'ticks': [Y(234 + 6.2 * i) for i in range(9)],
         'label': [{'text': 'VALUE', 'at': pt(697.5, 200)}]},
    ],
    'round_keys': keys,
    'rect_keys': rect_keys,
    'arrows': [{'dir': 'up', 'box': box(766, 216, 771, 227)}, {'dir': 'down', 'box': box(766, 242, 771, 252)}],
    'lcd': {'bezel': box(669, 188, 1195, 324), 'frame': box(788, 203, 1116, 255), 'glass': box(805, 211, 1099, 250),
            'text': box(808, 219, 1089, 241), 'columns': 40, 'rows': 2},
    'card_slot': {'box': box(1379, 104, 1490, 119), 'label': {'text': 'PROG/SEQ DATA', 'at': pt(1437, 98.5)}},
    'texts': [
        {'text': 'CURSOR POSITION', 'at': pt(953, 309), 'cap': 1.6},
        {'text': 'SEQ', 'at': pt(1428, 295.7), 'align': 'left'},
        {'text': 'AI SYNTHESIS SYSTEM', 'at': pt(1965, 296.7), 'align': 'right', 'cap': 1.6},
        {'text': 'VARIABLE DIGITAL FILTER', 'at': pt(1965, 305), 'align': 'right', 'cap': 1.6},
        {'text': 'MULTI DIGITAL EFFECTOR', 'at': pt(1965, 314.3), 'align': 'right', 'cap': 1.6},
        {'text': '8 TRACK SEQUENCER', 'at': pt(1965, 323.3), 'align': 'right', 'cap': 1.6},
    ],
    'lines': [
        {'from': pt(1390, 277.7), 'to': pt(1421.7, 277.7)}, {'from': pt(1421.7, 277.7), 'to': pt(1421.7, 312.3)},
        {'from': pt(1413, 312.3), 'to': pt(1421.7, 312.3)},
    ],
    'line_width': 0.4,
    'logos': [
        {'place': 'maker', 'mark': 'korg', 'label': 'KORG logo', 'box': box(1905, 87.7, 1965, 108.3)},
        {'place': 'name', 'mark': 'm1', 'label': 'M1 logo', 'box': box(1871.7, 190, 1965.7, 248.3)},
        {'place': 'badge', 'mark': 'music_workstation', 'label': 'MUSIC WORKSTATION badge', 'box': box(1815, 257.7, 1965.7, 281.7)},
    ],
}
RX, RY, ROX, ROY = 1.852, 1.852 * 0.955, 40.7, 397.0


def rpt(x, y):
    return [round((x - ROX) / RX, 1), round((y - ROY) / RY, 1)]


def rbox(x0, y0, x1, y1):
    return [round((x0 - ROX) / RX, 1), round((y0 - ROY) / RY, 1), round((x1 - x0) / RX, 1), round((y1 - y0) / RY, 1)]


def jack(name, x, y, label, lx, ly, kind='jack', d=19.0, tip=''):
    return {'id': name, 'kind': kind, 'c': rpt(x, y), 'd': round(d / RX, 1), 'label': {'text': label, 'at': rpt(lx, ly)}, 'tip': tip}


panel['rear'] = {
    'width': 1058.0, 'height': round((570 - ROY) / RY, 1),
    'colour': '#1f1e24',
    'ac_inlet': rbox(121.7, 471.7, 218.3, 515.0), 'ac_label': {'text': '~ACV', 'at': rpt(173.3, 463.3)},
    'power': {'box': rbox(232, 486, 262, 503), 'label': {'text': 'POWER', 'at': rpt(248.3, 474.3)},
              'on_off': {'text': 'ON  OFF', 'at': rpt(249, 480.7)}},
    'plate': rbox(343.3, 468.3, 448.3, 523.3),
    'screws': [rpt(316.7, 493.3), rpt(472.7, 492.7), rpt(1351.3, 468.8), rpt(1487, 468.8), rpt(1519, 477.5),
               rpt(1632.5, 476), rpt(1758.8, 476), rpt(1907.5, 475)],
    'card_slot': {'box': rbox(778, 497, 886, 507), 'label': {'text': 'PCM DATA', 'at': rpt(829, 481)}},
    'jacks': [
        jack('MIDI THRU', 1377.5, 467.5, 'THRU', 1377.5, 490.8, 'din', 27.5, 'MIDI THRU: not connected'),
        jack('MIDI OUT', 1418.8, 467.5, 'OUT', 1418.8, 490.8, 'din', 27.5, "MIDI OUT: the plugin's MIDI output"),
        jack('MIDI IN', 1459.5, 467.5, 'IN', 1459.5, 490.8, 'din', 27.5, "MIDI IN: your DAW's MIDI, along with the 61 keys"),
        jack('DAMPER', 1650, 475, 'DAMPER', 1647.5, 460, tip='DAMPER: not connected (MIDI CC 64 does it)'),
        jack('ASSIGNABLE PEDAL/SW 2', 1687.5, 475, '2', 1690, 458.8, tip='ASSIGNABLE PEDAL/SW 2: not connected'),
        jack('ASSIGNABLE PEDAL/SW 1', 1725, 475, '1', 1726, 458.8, tip='ASSIGNABLE PEDAL/SW 1: not connected'),
        jack('OUTPUT 4', 1777.5, 475, '4', 1778.8, 458.8, tip="OUTPUT 4: the plugin's Out 4 bus"),
        jack('OUTPUT 3', 1815, 475, '3', 1816.8, 458.8, tip="OUTPUT 3: the plugin's Out 3 bus"),
        jack('OUTPUT 2/R', 1851.3, 475, '2/R', 1854, 458.8, tip="OUTPUT 2/R: the plugin's main output, right"),
        jack('OUTPUT 1/L', 1888.8, 475, '1/L', 1890.8, 458.8, tip="OUTPUT 1/L: the plugin's main output, left"),
        jack('PHONES', 1925, 475, 'PHONES', 1927.5, 458.8, tip='PHONES: not connected'),
    ],
    'contrast': {'c': rpt(1576, 476), 'd': round(10 / RX, 1), 'label': {'text': 'CONTRAST', 'at': rpt(1576.3, 460.5)}},
    'texts': [{'text': 'MIDI', 'at': rpt(1418.8, 496.5)}, {'text': 'ASS.PEDAL/SW', 'at': rpt(1705, 491.3)},
              {'text': 'OUTPUT', 'at': rpt(1831.3, 488.8)}],
    'lines': [[rpt(1376, 496.5), rpt(1408.8, 496.5)], [rpt(1427.5, 496.5), rpt(1460, 496.5)],
              [rpt(1775, 488.8), rpt(1818, 488.8)], [rpt(1845, 488.8), rpt(1888, 488.8)]],
    'logos': [
        {'place': 'rear_name', 'mark': 'rear_m1', 'label': 'M1 (rear)', 'box': rbox(522, 461, 717, 558)},
        {'place': 'rear_maker', 'mark': 'rear_korg', 'label': 'KORG logo (rear)', 'box': rbox(950, 461, 1300, 558)},
    ],
}
print(json.dumps(panel, indent=1, ensure_ascii=False))
