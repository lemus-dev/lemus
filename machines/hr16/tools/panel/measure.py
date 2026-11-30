"""The HR-16's panel measured from two straight-on photos (private/hr16/docs/photos, README there):
the museum photo (hr16-top-mess.png, nearly orthographic: its two pad rows line up to a pixel) for the
geometry, and a sharper one (hr16-top-afz6533805.jpg, some keystone) for the keys and LEDs, mapped
onto the museum photo by a homography fitted on the pads, the LCD opening and PLAY/RECORD.

Scale: the sharp photo's LCD (a standard 16 x 2 module) prints its characters at a 3.55 mm pitch and
seven 0.7 mm dot rows tall: 25.55 px a character and 35 px a character's height there, 7.20 px/mm
both ways. Carried to the museum photo through the homography's local scale at the LCD.

    measure.py PHOTOS_DIR     prints the boxes in mm, origin the case's top-left corner
"""
import json
import sys

import numpy as np

AFZ_MM = 7.20  # px/mm at the LCD in the sharp photo (3.55 mm character pitch)
MESS_ORIGIN = (615.0, 297.0)  # the case's top-left corner in the museum photo (its outline: x 615-1392, y 297-1240)

# Matched points (sharp photo -> museum photo), centres in px, from the segmentations (docs/panel.md).
PAIRS = [
    # pads, top row then bottom row, left to right
    *[((x, y), (mx, 1039.5)) for (x, y), mx in zip(
        [(355, 2020.5), (553.5, 2021.5), (752, 2024), (954.5, 2024.5), (1157.5, 2026.5), (1361, 2028.5), (1564.5, 2029.5), (1768.5, 2028.5)],
        [704.5, 790.5, 876, 962.5, 1047.5, 1133, 1218.5, 1303.5])],
    *[((x, y), (mx, 1165)) for (x, y), mx in zip(
        [(370, 2302), (564.5, 2303), (760.5, 2306), (957.5, 2308), (1155.5, 2309), (1355, 2311), (1555, 2308), (1753.5, 2307)],
        [705.5, 791.5, 877, 962, 1047.5, 1133, 1217.5, 1303])],
    ((1094.5, 1284.0), (1021.5, 722.5)),  # the LCD opening
    ((318.0, 1670.5), (694.5, 885.5)),    # PLAY
    ((670.0, 1671.0), (843.0, 886.5)),    # RECORD
]

# Keys and LEDs in the sharp photo: x, y, w, h (px), from its segmentation.
KEYS = {
    'QUANT': (229, 1190, 93, 52), 'LENGTH': (362, 1189, 93, 52), 'PATT': (496, 1189, 94, 52),
    'COPY': (236, 1282, 92, 53), 'OFFSET': (368, 1282, 91, 52), 'SWING': (500, 1282, 91, 52),
    'DELETE': (241, 1374, 91, 52), 'INSERT': (372, 1374, 91, 52), 'SONG': (504, 1373, 90, 52),
    'ERASE': (246, 1464, 91, 53), 'TAPE': (376, 1464, 90, 52), 'FILL': (507, 1464, 90, 52),
    '1': (836, 1462, 68, 53), '2': (948, 1462, 68, 53), '3': (1060, 1462, 68, 53), '4': (1173, 1463, 69, 53), '5': (1285, 1463, 71, 54),
    '6': (837, 1552, 68, 53), '7': (949, 1552, 67, 53), '8': (1061, 1552, 67, 54), '9': (1173, 1554, 68, 53), '0': (1285, 1555, 70, 53),
    'MINUS': (839, 1642, 178, 54), 'PLUS': (1173, 1644, 181, 57),
    'MIDI': (1617, 1281, 95, 53), 'TEMPO': (1614, 1374, 95, 54), 'MIX': (1612, 1466, 93, 54), 'TUNE': (1610, 1557, 93, 54), 'VOICE': (1608, 1648, 91, 54),
    'PLAY': (256, 1635, 124, 71), 'STOP': (432, 1634, 124, 71), 'RECORD': (607, 1634, 126, 74),
}
LEDS = {
    'PATT': (636, 1185, 56, 18), 'SONG': (636, 1370, 56, 18), 'PLAY': (292, 1586, 56, 17), 'RECORD': (642, 1587, 56, 15),
    'MIDI': (1516, 1277, 57, 19), 'TEMPO': (1514, 1370, 57, 19), 'MIX': (1512, 1463, 56, 18), 'TUNE': (1510, 1554, 56, 18), 'VOICE': (1508, 1644, 56, 17),
}


def homography(src, dst):
    a = []
    for (x, y), (u, v) in zip(src, dst):
        a.append([x, y, 1, 0, 0, 0, -u * x, -u * y, -u])
        a.append([0, 0, 0, x, y, 1, -v * x, -v * y, -v])
    _, _, vt = np.linalg.svd(np.array(a, float))
    h = vt[-1].reshape(3, 3)
    return h / h[2, 2]


def apply(h, x, y):
    p = h @ np.array([x, y, 1.0])
    return p[0] / p[2], p[1] / p[2]


def main():
    src = [p[0] for p in PAIRS]
    dst = [p[1] for p in PAIRS]
    h = homography(src, dst)
    err = [np.hypot(*(np.array(apply(h, *s)) - np.array(d))) for s, d in zip(src, dst)]
    # the museum photo's px/mm at the LCD: the sharp photo's 7.20 px/mm through the map's local scale
    cx, cy = 1094.5, 1284.0
    du = np.array(apply(h, cx + 50, cy)) - np.array(apply(h, cx - 50, cy))
    mess_mm = AFZ_MM * np.hypot(*du) / 100.0
    print('fit: rms %.2f px, max %.2f px (museum photo); museum photo %.3f px/mm' % (np.sqrt(np.mean(np.square(err))), max(err), mess_mm))

    def box(b):
        x, y, w, hh = b
        corners = [apply(h, x, y), apply(h, x + w, y), apply(h, x, y + hh), apply(h, x + w, y + hh)]
        xs = [c[0] for c in corners]
        ys = [c[1] for c in corners]
        mx0, my0 = (min(xs) - MESS_ORIGIN[0]) / mess_mm, (min(ys) - MESS_ORIGIN[1]) / mess_mm
        mx1, my1 = (max(xs) - MESS_ORIGIN[0]) / mess_mm, (max(ys) - MESS_ORIGIN[1]) / mess_mm
        return [round(mx0, 1), round(my0, 1), round(mx1 - mx0, 1), round(my1 - my0, 1)]

    out = {'px_per_mm': round(mess_mm, 3), 'keys': {k: box(b) for k, b in KEYS.items()}, 'leds': {k: box(b) for k, b in LEDS.items()}}
    m = lambda px, axis: round((px - MESS_ORIGIN[axis]) / mess_mm, 1)
    out['case'] = [0, 0, round(777 / mess_mm, 1), round(943 / mess_mm, 1)]
    out['pads'] = {'x': [m(x, 0) for x in [670, 756, 842, 928, 1013, 1099, 1184, 1269]], 'y': [m(1017, 1), m(1143, 1)],
                   'w': round(69 / mess_mm, 1), 'h': round(45 / mess_mm, 1)}
    out['strips'] = [[m(669, 0), m(977, 1), round(667 / mess_mm, 1), round(29 / mess_mm, 1)], [m(673, 0), m(1103, 1), round(667 / mess_mm, 1), round(30 / mess_mm, 1)]]
    out['lcd_opening'] = [m(912, 0), m(683, 1), round(219 / mess_mm, 1), round(79 / mess_mm, 1)]
    # the hood over the display, as wide as its opening: its lip (to y 640), the shadow under the lip (to
    # 653.5), its lit inner face (to 671)
    out['lcd_hood'] = [m(911, 0), m(629, 1), round(218 / mess_mm, 1), round(42 / mess_mm, 1)]
    out['hood_bands'] = [round(11.5 / mess_mm, 1), round(13 / mess_mm, 1)]
    out['slots'] = {'volume': [m(1320, 0), m(390, 1), m(592, 1)], 'select': [m(1320, 0), m(684, 1), m(885, 1)]}
    out['brackets_x'] = m(1292.5, 0)
    out['logo'] = [m(673, 0), m(343, 1), round(246 / mess_mm, 1), round(38 / mess_mm, 1)]
    out['tagline'] = [m(920, 0), m(363, 1), round(372 / mess_mm, 1), round(18 / mess_mm, 1)]
    out['badge'] = [m(670, 0), m(588, 1), round(140 / mess_mm, 1), round(32 / mess_mm, 1)]
    out['edges'] = {'vents_bottom': m(326, 1), 'top_plate': [m(665, 0), m(338, 1), m(1297, 0), m(589, 1)], 'step_y': m(638, 1),
                    'mid_plate': [m(665, 0), m(640, 1), m(1290, 0), m(935, 1)], 'pad_plate': [m(665, 0), m(940, 1), m(1339, 0), m(1235, 1)],
                    'rail_x': m(1343, 0)}
    print(json.dumps(out, indent=1))


if __name__ == '__main__':
    main()
