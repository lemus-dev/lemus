"""Measures the RY30's rear for docs/panel.json ("rear") from the owner's manual's drawing of it.

The manual draws the rear seen from behind across two pages ("Rear Panel", pp. 11-12): p. 12 from
the left end to INDIV OUT, p. 11 from CASSETTE to the right end. Render both at 300 dpi:

  pdftoppm -f 18 -l 19 -r 300 -png RY30_owners_manual_archive_synthmanual.pdf rear
  python rear.py rear-019.png rear-018.png PANEL_JSON [--rows]

The halves are joined where they overlap (FOOT SW, INDIV OUT 2 and 1 and the screw between: the
same x within 2 px), and the scale is the case's top section, end to end, = 370 mm (the spec's
width). Millimetres from the top section's top-left corner, x to the right as seen from behind.
The jacks, screws and slots are the drawing's closed outlines, the print its ink, word by word.
The case's outline (the sloped ends, the side brackets, the recessed jack panel, the feet) is read
off the rows `--rows` prints and written below as numbers.
"""
import json, sys
import numpy as np
from PIL import Image
from scipy import ndimage

left_png, right_png, panel_json = sys.argv[1:4]
L = np.array(Image.open(left_png).convert('L')) < 128   # p. 12
R = np.array(Image.open(right_png).convert('L')) < 128  # p. 11


def top_line(a):
    """The drawing's top edge: the first row in the figure with a long run of ink."""
    rows = a[800:1200, 400:2000].sum(1)
    return 800 + int(np.argmax(rows > 1000)) + 2


def runs(row):
    c = np.where(row)[0]
    if len(c) == 0:
        return []
    return [(s[0], s[-1]) for s in np.split(c, np.where(np.diff(c) > 1)[0] + 1)]


def shapes(a, top):
    """Closed outlines below the print (the jacks, screws, slots): bounding boxes, px."""
    sub = a[top + 285:top + 520]
    lab, _ = ndimage.label(sub)  # 4-connected: a ring touching another only at a corner stays apart
    out = []
    for sl in ndimage.find_objects(lab):
        x0, x1, y0, y1 = sl[1].start, sl[1].stop, sl[0].start + top + 285, sl[0].stop + top + 285
        if x1 - x0 > 25 and y1 - y0 > 25:
            out.append((x0, x1, y0, y1))
    return out


tl, tr = top_line(L), top_line(R)
sl, sr = shapes(L, tl), shapes(R, tr)


def nuts(ss):  # a 1/4" jack's hex nut, seen flat: about 116 x 103 px
    return sorted((x0 + x1) / 2 for x0, x1, y0, y1 in ss if 105 < x1 - x0 < 125 and 95 < y1 - y0 < 112)


nl, nr = nuts(sl), nuts(sr)
# the jacks both halves show: the last three on p. 12, the first three on p. 11
shift = float(np.median([a - b for a, b in zip(nl[-3:], nr[:3])]))
# the case's top section, end to end
# (its widest row, just over the ledge: its ends slope in towards the top)
x_left = min(runs(L[y, :700])[0][0] for y in range(tl + 230, tl + 250))
x_right = max(runs(R[y, 1500:2300])[-1][1] + 1500 for y in range(tr + 230, tr + 250))
K = (x_right + shift - x_left) / 370.0
ml = lambda x: (x - x_left) / K
mr = lambda x: (x + shift - x_left) / K

if '--rows' in sys.argv:
    for ymm in [0.3, 1, 3, 10, 28, 30, 31.5, 33, 34.5, 40, 46.5, 50, 52, 55, 60, 62.8, 63.4, 64, 65, 66, 66.5]:
        a = ' '.join('%.1f-%.1f' % (ml(p), ml(q)) for p, q in runs(L[int(tl + ymm * K), :]))
        b = ' '.join('%.1f-%.1f' % (mr(p), mr(q)) for p, q in runs(R[int(tr + ymm * K), :]))
        print('y %5.1f\n  p.12: %s\n  p.11: %s' % (ymm, a, b))
    sys.exit()

# every outline once, in mm: p. 12 up to the overlap, p. 11 after it
seam = (nl[-2] + nl[-1]) / 2  # between INDIV OUT 2 and 1, on p. 12
found = [(ml(x0), ml(x1), (y0 - tl) / K, (y1 - tl) / K) for x0, x1, y0, y1 in sl if (x0 + x1) / 2 < seam]
found += [(mr(x0), mr(x1), (y0 - tr) / K, (y1 - tr) / K) for x0, x1, y0, y1 in sr if mr((x0 + x1) / 2) > ml(seam)]
found = [f for f in found if (f[2] + f[3]) / 2 < 52]  # not the callout numbers under the jacks
found.sort()


def kind(f):
    w, h = f[1] - f[0], f[3] - f[2]
    if w > 50:
        return 'card'
    if 12 < w < 14.5 and 10.5 < h < 12.0:
        return 'nut'
    if 14.5 < w < 17 and 14.5 < h < 17:
        return 'din'
    if 11.5 < w < 13 and 11.5 < h < 13:
        return 'button'
    if 10 < w < 11.5 and h > 11.5:
        return 'dc'
    if 7.5 < w < 8.5 and 7.5 < h < 8.5:
        return 'mini'
    if 6.3 < w < 7.3 and 6.3 < h < 7.3:
        return 'screw'
    if 6 < w < 7.5 and 2.8 < h < 3.8:
        return 'slot'
    return None


# drop the shapes inside others (a nut's rings, a screw's head, the slot's opening)
outer = []
for f in found:
    k = kind(f)
    if k is None:
        continue
    if any(o[0] <= f[0] + 0.3 and f[1] <= o[1] + 0.3 and o[2] <= f[2] + 0.3 and f[3] <= o[3] + 0.3 and o != f for o in found if kind(o)):
        continue
    outer.append((k, f))
r1 = lambda v: round(float(v), 1)
c = lambda f: (r1((f[0] + f[1]) / 2), r1((f[2] + f[3]) / 2))
names = iter(['FOOT SW', 'INDIV OUT 2', 'INDIV OUT 1', 'OUTPUT R', 'OUTPUT L/MONO', 'PHONES'])
dins = iter(['MIDI OUT', 'MIDI IN'])
jacks, screws, slots, card, rings = [], [], [], None, []
if '--shapes' in sys.argv:
    for k, f in outer:
        print(k, [r1(v) for v in f])
for k, f in outer:
    x, y = c(f)
    w, h = r1(f[1] - f[0]), r1(f[3] - f[2])
    inside = sorted((g for g in found if g != f and f[0] <= g[0] and g[1] <= f[1] and f[2] <= g[2] and g[3] <= f[3]),
                    key=lambda g: -(g[1] - g[0]) * (g[3] - g[2]))
    if k == 'card':  # its frame, and the opening inside it
        card = {'x': x, 'y': y, 'w': w, 'h': h, 'opening': [r1(inside[0][1] - inside[0][0]), r1(inside[0][3] - inside[0][2])]}
    elif k == 'screw':
        screws.append([x, y])
        head = r1(inside[0][1] - inside[0][0])
    elif k == 'slot':
        slots.append([r1(f[0]), r1(f[2]), w, h])
    elif k == 'nut':
        jacks.append({'name': next(names), 'kind': 'phone', 'x': x, 'y': y, 'w': w, 'h': h})  # the hex nut
        if len(inside) >= 2:  # the ring and the hole in it, where the drawing doesn't join them to the nut
            rings.append([inside[0][1] - inside[0][0], inside[1][1] - inside[1][0]])
    elif k == 'din':
        jacks.append({'name': next(dins), 'kind': 'din', 'x': x, 'y': y, 'd': w})
    elif k == 'mini':
        jacks.append({'name': 'CASSETTE', 'kind': 'mini', 'x': x, 'y': y, 'd': w, 'hole': r1(inside[0][1] - inside[0][0])})
    elif k == 'dc':
        hole = inside[0]  # the round socket in its square frame
        jacks.append({'name': 'DC 15V IN', 'kind': 'dc', 'x': x, 'y': y, 'w': w, 'h': h,
                      'socket': [r1((hole[2] + hole[3]) / 2 - y), r1(hole[1] - hole[0])]})
    elif k == 'button':
        jacks.append({'name': 'POWER', 'kind': 'button', 'x': x, 'y': y, 'd': w})


for j in jacks:  # every 1/4" jack is the same part: the median of those the drawing shows apart
    if j['kind'] == 'phone':
        j['rings'] = [r1(np.median([r[0] for r in rings])), r1(np.median([r[1] for r in rings]))]


# what each does in the plug-in: the outputs' buses, the footswitch, the power switch
for j in jacks:
    if j['name'] in ('OUTPUT L/MONO', 'OUTPUT R', 'INDIV OUT 1', 'INDIV OUT 2'):
        j['out'] = ['OUTPUT L/MONO', 'OUTPUT R', 'INDIV OUT 1', 'INDIV OUT 2'].index(j['name'])
    j['foot'] = j['name'] == 'FOOT SW'
    j['power'] = j['name'] == 'POWER'


# the print: words in two lines over the jacks, and the rules between them
def words(a, top, m, keep):
    sub = a[top + int(17.5 * K):top + int(27 * K)]  # under the YAMAHA RY30
    lab, _ = ndimage.label(sub, structure=np.ones((3, 3)))
    boxes = []
    for s in ndimage.find_objects(lab):
        x0, x1, y0, y1 = s[1].start, s[1].stop, s[0].start, s[0].stop
        boxes.append([x0, x1, y0 + top + int(17.5 * K), y1 + top + int(17.5 * K)])
    boxes.sort()
    ws = []
    for b in boxes:
        for w in ws:
            if abs((b[2] + b[3]) / 2 - (w[2] + w[3]) / 2) < 14 and b[0] - w[1] < 24:
                w[1], w[2], w[3] = max(w[1], b[1]), min(w[2], b[2]), max(w[3], b[3])
                break
        else:
            ws.append(list(b))
    return [(m(w[0]), m(w[1]), (w[2] - top) / K, (w[3] - top) / K) for w in ws
            if keep(m((w[0] + w[1]) / 2)) and m(w[0]) > 5 and m(w[1]) < 365]  # not the case's ends


# each half's words that its page shows whole, once each (the halves agree within 0.2 mm)
cut_l = ml(np.where(L[tl:tl + 600].any(0))[0].max() - 5)  # where p. 12's drawing runs off the page
cut_r = mr(np.where(R[tr:tr + 600].any(0))[0].min() + 5)
ink = words(L, tl, ml, lambda x: True)
ink = [w for w in ink if w[1] < cut_l]
for w in words(R, tr, mr, lambda x: True):
    if w[0] > cut_r and not any(abs((w[0] + w[1]) / 2 - (v[0] + v[1]) / 2) < 1 and abs(w[2] - v[2]) < 1 for v in ink):
        ink.append(w)
rules = [[r1(w[0]), r1(w[1])] for w in ink if w[3] - w[2] < 1.0 and w[1] - w[0] > 20]
text = sorted([w for w in ink if w[3] - w[2] >= 1.0], key=lambda w: (round(w[2]), w[0]))
line0 = sorted([w for w in text if w[2] < 21], key=lambda w: w[0])
line1 = sorted([w for w in text if w[2] >= 21], key=lambda w: w[0])
TEXT0 = ['OUT', 'IN', 'CASSETTE', '2', '1', 'R', 'L/MONO', None, None]  # None: the DC and POWER marks
TEXT1 = ['WAVE CARD', 'MIDI', 'IN/OUT', 'FOOT SW', 'INDIV OUT', 'OUTPUT', 'PHONES', 'DC 15V IN', 'POWER']
assert len(line0) == len(TEXT0) and len(line1) == len(TEXT1), (len(line0), len(line1))
printed = []
for t, w in zip(TEXT0, line0):
    if t is None:
        printed.append({'mark': 'dc' if not any(p.get('mark') for p in printed) else 'power', 'x0': r1(w[0]), 'x1': r1(w[1]), 'line': 0})
    else:
        printed.append({'text': t, 'x': r1((w[0] + w[1]) / 2), 'line': 0})
for t, w in zip(TEXT1, line1):
    printed.append({'text': t, 'x': r1((w[0] + w[1]) / 2), 'line': 1})
caps = [w[3] - w[2] for w in text if not any(p.get('mark') and abs(p['x0'] - w[0]) < 0.2 for p in printed)]
label_y = [r1(np.median([(w[2] + w[3]) / 2 for w in line0[:7]])), r1(np.median([(w[2] + w[3]) / 2 for w in line1]))]
rule_y = r1(np.median([(w[2] + w[3]) / 2 for w in ink if w[3] - w[2] < 1.0 and w[1] - w[0] > 20]))

panel = json.load(open(panel_json))
panel['rear'] = {
    'about': ("Measured by tools/panel/rear.py from the owner's manual's drawing of the rear, seen from behind "
              "(\"Rear Panel\", pp. 11-12, 300 dpi; the halves overlap at FOOT SW and INDIV OUT and agree within 0.2 mm): "
              "%.3f px/mm, the case's top section 370 mm end to end. Millimetres from that section's top-left corner, "
              "seen from behind. The YAMAHA RY30 at the top left isn't drawn: a photo would show whether it is print "
              "or moulding." % K),
    'size': [370.0, 66.1],
    # read off the rows tools/panel/rear.py --rows prints
    'top': {'bottom': 29.0, 'inset': 4.3, 'radius': 2.5},  # the top section, its ends sloping in to 4.3 mm at the top
    'ledge': [29.0, 31.0],
    'bracket': {'outer': [[0.4, 31.0], [2.9, 47.0]], 'bottom': 52.0, 'inner': 16.2, 'corner': [8.9, 52.0]},
    'panel': [[16.9, 31.0], [353.1, 31.0], [348.4, 63.2], [21.9, 63.2]],
    'side_below': [[16.4, 52.0], [18.4, 63.2]],
    'bottom': 63.2,
    'feet': [[42.2, 52.2], [318.1, 328.2]],
    'feet_bottom': 66.1,
    'tab': [60.5, 80.7, 65.1],  # under the WAVE CARD slot
    'label_y': label_y,
    'label_cap': r1(np.median(caps)),
    'rule_y': rule_y,
    'rules': rules,
    'print': printed,
    'jacks': jacks,
    'screws': screws,
    'screw_d': r1(np.median([f[1] - f[0] for k, f in outer if k == 'screw'])),
    'screw_head': head,
    'slots': slots,
    'card': card,
}
with open(panel_json, 'w') as f:
    json.dump(panel, f, indent=1)
print('%.3f px/mm, %d jacks, %d screws, %d slots, %d words, %d rules' % (K, len(jacks), len(screws), len(slots), len(printed), len(rules)))
for j in jacks:
    print(' ', j)
