#!/usr/bin/env python3
"""The R-100's rear, in mm, for docs/panel.json ("rear"). `rear.py --write` puts it there.

Measured by a fit (private/r100/docs/photos/rear-fit/fit3.py): three photos of two units fitted to one flat plane through the 18 jacks, whose
places come from the service manual's SY-100 and PA-100 layouts (printed 1:1; the jacks 18.0 mm apart).
Here the origin is jack 8's centre, x to the right seen from behind, y down; rear() moves it to the
shell's foot (left) and top edge. Labels: the mean of the two photos that show them, each row level.
"""
import json
import os
import sys

ORIGIN = (-259.6, -37.3)  # the shell's foot at the POWER end, its top edge
WIDTH, HEIGHT = 434.5, 53.6  # foot to foot; top edge to the foot's underside

JACK_D, DIN_D = 11.6, 16.2  # the holes
PITCH, UPPER, DIN_Y = 18.0, -19.06, -23.0
UPPER_ROW = ['TAPE/CLK IN', 'TAPE OUT', 'CLK OUT', 'HH', 'START/STOP', 'TRIG.OUT', 'METRO.']
LOWER_ROW = ['8', '7', '6', '5', '4', '3', '2', '1']
LOWER_LEFT = {'PHONES': -84.8, 'R': -62.9, 'L(MONO)': -45.2}
DINS = {'THRU': -106.9, 'OUT': -84.9, 'IN': -63.0, 'SYNC IN/OUT': -33.3}

# text: centre x, printed width; the row's middle y; the cap height
ROWS = [
    (-21.7, 2.2, {'ON': (-235.0, 4.2), 'OFF': (-202.2, 6.3)}),
    (-10.3, 2.4, {'POWER': (-219.3, 11.9)}),
    (-10.2, 2.35, {'MIDI': (-126.1, 7.2), 'THRU': (-106.4, 9.25), 'OUT': (-84.6, 6.8), 'IN': (-62.5, 3.1), 'SYNC IN/OUT': (-33.0, 22.0)}),
    (-9.3, 2.35, {'TAPE/CLK IN': (14.6, 21.3), 'TAPE OUT': (36.2, 16.7), 'CLK OUT': (54.9, 14.8), 'HH': (72.1, 4.5),
                  'START/STOP': (89.2, 21.3), 'TRIG.OUT': (110.2, 15.5), 'METRO.': (127.0, 12.0)}),
    (9.9, 2.35, {'PHONES': (-84.6, 14.0), 'R': (-62.7, 2.0), 'L(MONO)': (-45.2, 13.2), 'OUTPUTS': (-20.4, 16.1), '8': (0.0, 2.1), '7': (17.9, 2.0),
                 '6': (36.0, 2.1), '5': (54.2, 2.0), '4': (72.1, 2.1), '3': (90.3, 2.1), '2': (108.2, 2.1), '1': (126.0, 0.5)}),
]
DASH_W = 0.36
DASHES = [(-121.3, -112.2, -10.2), (-100.7, -89.2, -10.2), (-80.0, -65.2, -10.2),  # MIDI -- THRU -- OUT -- IN
          (-96.4, -93.2, 9.9), (-36.4, -29.8, 9.9), (-11.1, -3.6, 9.9), (129.1, 132.3, 9.9)]
SCREWS = [(-120.9, -22.4, 6.2), (-49.0, -22.4, 6.2)]
POWER = {'bezel': (-230.3, -30.1, 21.6, 15.4), 'opening': (-226.9, -27.1, 14.1, 10.1)}
NOTICE = {'box': (-248.9, -4.7, 142.8, 16.1), 'r': 1.6, 'w': 0.45}
# text, left and right ends, the caps' foot (y), the cap height
NOTICE_LINES = [
    ('CAUTION:', -246.2, -230.4, 0.05, 2.9), ('TO REDUCE THE RISK OF', -229.4, -201.8, 0.05, 1.85),
    ('ELECTRIC SHOCK, DO NOT REMOVE COVER.', -246.3, -199.0, 3.45, 1.95),
    ('NO USER-SERVICEABLE PARTS INSIDE. REFER', -246.3, -196.3, 6.55, 1.95),
    ('SERVICING TO QUALIFIED SERVICE PERSONNEL.', -246.3, -194.2, 9.6, 1.95),
    ('AVIS: RISQUE DE CHOC ELECTRIQUE-', -191.9, -126.4, 0.3, 2.9), ('NE PAS OUVRIR.', -126.2, -108.7, 0.3, 1.85),
    ('WARNING:', -191.8, -175.4, 6.5, 2.9), ('TO REDUCE THE RISK OF FIRE OR ELECTRIC SHOCK', -174.4, -116.2, 6.5, 1.85),
    ('DO NOT EXPOSE THIS PRODUCT TO RAIN OR EXTREME MOISTURE.', -191.9, -119.6, 9.6, 1.95),
]


def rear():
    ox, oy = ORIGIN
    r1 = lambda v: round(v, 2)
    at = lambda x, y: [r1(x - ox), r1(y - oy)]
    jacks = [{'name': n, 'kind': 'jack6.3', 'c': at(PITCH * (i + 1), UPPER), 'd': JACK_D} for i, n in enumerate(UPPER_ROW)]
    jacks += [{'name': n, 'kind': 'jack6.3', 'c': at(x, 0), 'd': JACK_D} for n, x in LOWER_LEFT.items()]
    jacks += [{'name': n, 'kind': 'jack6.3', 'c': at(PITCH * i, 0), 'd': JACK_D} for i, n in enumerate(LOWER_ROW)]
    jacks += [{'name': n, 'kind': 'din5', 'c': at(x, DIN_Y), 'd': DIN_D} for n, x in DINS.items()]
    b = POWER['bezel']
    jacks.append({'name': 'POWER', 'kind': 'power', 'box': at(b[0], b[1]) + [b[2], b[3]],
                  'opening': at(POWER['opening'][0], POWER['opening'][1]) + list(POWER['opening'][2:])})
    n = NOTICE['box']
    return {
        'about': 'Seen from behind, straight on, drawn flat; origin the shell\'s foot (POWER end) and its top edge. '
                 'tools/panel/rear.py; docs/panel.md, "The rear". A label\'s w is its printed width.',
        'size': [WIDTH, HEIGHT],
        'shell': {'top_inset': 2.2, 'r': 8.5},
        'face': {'top': 3.4, 'bottom': 51.4, 'inset': [5.5, 2.8], 'r': 4.5},
        'tray': {'inset': [9.0, 17.0], 'bottom': 68.0},
        'cord': {'c': at(-214.5, 24.1), 'd': 11.0, 'cable': 4.8, 'screw': at(-224.1, 22.9) + [4.6]},
        'jacks': jacks,
        'screws': [{'c': at(x, y), 'd': d} for x, y, d in SCREWS],
        'labels': [{'text': t, 'c': at(x, y), 'w': w, 'cap': cap} for y, cap, row in ROWS for t, (x, w) in row.items()],
        'dash_w': DASH_W,
        'lines': [at(x0, y) + at(x1, y) for x0, x1, y in DASHES],
        'notice': {'box': at(n[0], n[1]) + [n[2], n[3]], 'r': NOTICE['r'], 'w': NOTICE['w'],
                   'lines': [{'text': t, 'x': r1(x0 - ox), 'w': r1(x1 - x0), 'foot': r1(y - oy), 'cap': cap} for t, x0, x1, y, cap in NOTICE_LINES]},
    }


if __name__ == '__main__':
    if '--write' in sys.argv:
        path = os.path.join(os.path.dirname(os.path.abspath(__file__)), '..', '..', 'docs', 'panel.json')
        with open(path) as f:
            p = json.load(f)
        p['rear'] = rear()
        with open(path, 'w') as f:
            f.write(json.dumps(p, indent=1) + '\n')
    else:
        print(json.dumps(rear(), indent=1))
