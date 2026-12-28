"""Measures the RY30's top panel from the owner's manual's drawing (p. 7, "The Controls &
Connectors", rendered at 300 dpi: private/ry30/docs/front_panel_p7_300dpi-014.png) and writes the
geometry of docs/panel.json (keys, pads, sliders, the wheel, the LCD, the LEDs), keeping the rest of
the file (colours, print) as it is.

The scale: the case's footprint in the drawing (its outline, 343-2105 px) is the unit's width,
370 mm (owner's manual, specifications): 4.762 px/mm. Its depth then comes out 252 mm against the
printed 254. The shapes are found as the drawing's closed outlines (OpenCV contours).

    .venv/bin/python -I machines/ry30/tools/panel/measure.py DRAWING machines/ry30/docs/panel.json
"""
import json
import sys

import cv2
import numpy as np

X0, Y0 = 343, 590          # the footprint's top-left corner, px
PX = (2105 - 343) / 370.0  # px/mm


def mm(v, o):
    return round((v - o) / PX, 2)


def boxes(img):
    b = (img < 160).astype(np.uint8) * 255
    cnts, hier = cv2.findContours(b, cv2.RETR_CCOMP, cv2.CHAIN_APPROX_SIMPLE)
    out = []
    for i, c in enumerate(cnts):
        x, y, w, h = cv2.boundingRect(c)
        if hier[0][i][3] != -1 or w < 25 or h < 20 or w > 1500:
            continue
        out.append((x, y, w, h))
    return out


def near(bs, x, y, tol=12):
    for b in bs:
        if abs(b[0] - x) <= tol and abs(b[1] - y) <= tol:
            return b
    raise SystemExit(f'no outline near {x},{y}')


def rect(b):
    x, y, w, h = b
    return [mm(x, X0), mm(y, Y0), round(w / PX, 2), round(h / PX, 2)]


def ink(img, box):
    """The ink's box (mm) inside box (x, y, w, h, mm): the dark strokes at least 0.6 mm tall or wide
    (a letter, a dash); the drawing's dither specks and the controls' outlines (long strokes from the
    box's edge) are left out."""
    x0, y0 = int(round(X0 + box[0] * PX)), int(round(Y0 + box[1] * PX))
    x1, y1 = int(round(X0 + (box[0] + box[2]) * PX)), int(round(Y0 + (box[1] + box[3]) * PX))
    b = (img[y0:y1, x0:x1] < 128).astype(np.uint8)
    n, lab, st, _ = cv2.connectedComponentsWithStats(b, connectivity=8)
    big = 0.6 * PX
    edge = lambda i: st[i][0] == 0 or st[i][1] == 0 or st[i][0] + st[i][2] == b.shape[1] or st[i][1] + st[i][3] == b.shape[0]
    outline = lambda i: edge(i) and (st[i][2] > 0.5 * b.shape[1] or st[i][3] > 0.8 * b.shape[0])
    keep = np.isin(lab, [i for i in range(1, n) if (st[i][2] >= big or st[i][3] >= big) and st[i][4] >= 4 and not outline(i)])
    ys, xs = np.where(keep)
    if len(ys) == 0:
        return None
    # the cap height: the rows holding at least a third of the fullest row's ink (the scan's ink
    # spread and the round letters' overshoot left out)
    prof = keep.sum(1)
    rows = np.where(prof >= prof.max() / 3)[0]
    return (round((x0 + xs.min() - X0) / PX, 2), round((y0 + rows.min() - Y0) / PX, 2),
            round((xs.max() - xs.min() + 1) / PX, 2), round((rows.max() - rows.min() + 1) / PX, 2))


def measure_print(img, panel):
    """The print's sizes and places, from the drawing: the legends' cap heights and gaps, the
    selector's names and dashes, the sliders' names and scales, the tagline, the pads' letters and
    names, the rear band's text and rules."""
    geo, pr = panel["geometry"], panel["print"]
    keys = {k["name"]: k["box"] for k in geo["keys"]}
    med = lambda v: round(float(np.median(v)), 2)
    # over and under the keys: the gap from the key's edge to the legend's centre line
    caps, above, below = [], [], []
    for name in pr["above"]:
        b = keys[name]
        r = ink(img, (b[0] - 3, b[1] - 4.4, b[2] + 6, 4.4))
        caps.append(r[3]); above.append(b[1] - (r[1] + r[3] / 2))
    for name in pr["below"]:
        b = keys[name]
        r = ink(img, (b[0] - 3, b[1] + b[3], b[2] + 6, 4.4))
        caps.append(r[3]); below.append(r[1] + r[3] / 2 - (b[1] + b[3]))
    pr["label_cap"], pr["above_gap"], pr["below_gap"] = med(caps), med(above), med(below)
    # the keys' own legends: one word, or a digit and its letters
    one, digit, letters, digit_x, letters_x = [], [], [], [], []
    for k in geo["keys"]:
        b, legend = k["box"], panel["legends"].get(k["name"], [])
        inner = (b[0] + 1.4, b[1] + b[3] / 2 - 2.2, b[2] - 2.8, 4.4)
        if len(legend) == 1 and k["name"] not in ("<", ">"):
            one.append(ink(img, inner)[3])
        elif len(legend) == 2 and len(legend[0]) == 1:
            d = ink(img, (inner[0], inner[1], inner[2] * 0.42, inner[3]))
            e = ink(img, (inner[0] + inner[2] * 0.48, inner[1], inner[2] * 0.52, inner[3]))
            digit.append(d[3]); letters.append(e[3])
            digit_x.append((d[0] + d[2] / 2 - b[0]) / b[2]); letters_x.append((e[0] + e[2] / 2 - b[0]) / b[2])
    pr["key_cap"], pr["digit_cap"], pr["letters_cap"] = med(one), med(digit), med(letters)
    pr["digit_x"], pr["letters_x"] = med(digit_x), med(letters_x)  # centres, as a share of the key's width
    # the selector: a dash from the slot's outline, then the name
    s = geo["selector"]
    xs, ys, dash = [], [], []
    for y in pr["selector"]["y"]:
        name = ink(img, (s[0] + s[2] + 1.0, y - 2.4, 14.5, 4.8))
        xs.append(name[0]); ys.append(round(name[1] + name[3] / 2, 2)); caps.append(name[3])
        left = int(X0 + (s[0] + s[2] / 2) * PX)
        right = int(X0 + name[0] * PX) - 2

        def last_ink(row_mm):
            row = img[int(Y0 + row_mm * PX), left:right] < 128
            return (left + np.where(row)[0].max() + 1 - X0) / PX

        dash.append((last_ink(y - 1.5), last_ink(name[1] + name[3] / 2)))
    pr["selector"]["x"] = med(xs)
    pr["selector"]["y"] = ys
    pr["selector"]["dash"] = [med([d[0] for d in dash]), med([d[1] for d in dash])]
    # the sliders: their names, and the scale beside each
    names, scale = [], []
    for sid in ("volume", "data"):
        b = geo[sid]
        names.append(ink(img, (b[0] + b[2] / 2 - 8, b[1] + b[3] + 2.0, 16, 6)))
        x0, x1 = int(X0 + (b[0] + b[2] + 0.3) * PX), int(X0 + (b[0] + b[2] + 7) * PX)
        roi = (img[int(Y0 + b[1] * PX):int(Y0 + (b[1] + b[3]) * PX), x0:x1] < 128)
        rows = np.where(roi.sum(1) >= 0.5 * roi.sum(1).max())[0]
        runs = np.split(rows, np.where(np.diff(rows) > 1)[0] + 1)
        cols = np.where(roi[rows].any(0))[0]
        scale.append((len(runs), b[1] + np.mean(runs[0]) / PX, b[1] + np.mean(runs[-1]) / PX,
                      (x0 + cols.min() - X0) / PX - (b[0] + b[2]), (cols.max() - cols.min() + 1) / PX))
    pr["sliders"]["y"] = med([n[1] + n[3] / 2 for n in names])
    pr["scale"] = {"count": int(np.median([c[0] for c in scale])),
                   "y": [med([c[1] - geo[sid][1] for c, sid in zip(scale, ("volume", "data"))]),
                         med([c[2] - geo[sid][1] for c, sid in zip(scale, ("volume", "data"))])],
                   "dx": med([c[3] for c in scale]), "len": med([c[4] for c in scale])}
    # the tagline
    t = ink(img, (40, 66.5, 50, 3.6))
    pr["tagline"]["box"] = list(t)
    # the pads: the letter at the top left, the name above the middle
    lc, lx, ly, nc, ny = [], [], [], [], []
    for d in geo["pads"]:
        b = d["box"]
        r = ink(img, (b[0] + 1.2, b[1] + 1.2, 5.0, 4.0))
        lc.append(r[3]); lx.append(r[0] + r[2] / 2 - b[0]); ly.append(r[1] + r[3] / 2 - b[1])
        r = ink(img, (b[0] + 6, b[1] + 3.5, b[2] - 12, b[3] - 7))
        if r:
            nc.append(r[3]); ny.append(r[1] + r[3] / 2 - b[1])
    pr["letter_cap"], pr["letter_at"] = med(lc), [med(lx), med(ly)]
    pr["pad_cap"], pr["pad_name_y"] = med(nc), med(ny)
    # the rear band: the jacks' names in two lines, rules over the groups
    band = geo["rear_band"]
    caps, lines = [], {0: [], 1: []}
    for t in pr["rear_band"]:
        if "mark" in t:  # the ON/OFF and polarity marks: their ends as measured (panel.json, "rear_band_marks_about")
            continue
        half = 0.9 * len(t["text"]) + 1.5
        top = band[1] + (3.3, 8.3)[t["line"]]  # each line's rows, clear of the rules (9.5 mm)
        r = ink(img, (t["x"] - half, top, 2 * half, 3.5))
        t["x"] = round(r[0] + r[2] / 2, 2)
        caps.append(r[3]); lines[t["line"]].append(r[1] + r[3] / 2 - band[1])
        if "rule" in t:
            y0 = int(Y0 + (r[1] + r[3] + 0.2) * PX)
            roi = img[y0:y0 + int(1.5 * PX), int(X0 + (t["x"] - 25) * PX):int(X0 + (t["x"] + 25) * PX)] < 128
            row = int(np.argmax(roi.sum(1)))
            cols = np.where(roi[row])[0]
            runs = np.split(cols, np.where(np.diff(cols) > 8)[0] + 1)  # dither breaks a rule for a few px
            mid = int(25 * PX)
            run = min(runs, key=lambda c: 0 if c.min() <= mid <= c.max() else min(abs(c.min() - mid), abs(c.max() - mid)))
            x0 = t["x"] - 25
            t["rule"] = [round(x0 + run.min() / PX, 2), round(x0 + (run.max() + 1) / PX, 2)]
            t["rule_y"] = round((y0 + row - Y0) / PX - band[1], 2)
    pr["rear_cap"] = med(caps)
    pr["rear_band_y"] = [med(lines[0]), med(lines[1])]
    return scale


def main():
    img = cv2.imread(sys.argv[1], 0)
    bs = boxes(img)
    with open(sys.argv[2]) as f:
        panel = json.load(f)
    # the keys by the drawing's columns and rows (px of each outline's corner) and their place in the
    # key matrix (core/board.h)
    cols = [1001, 1121, 1239, 1388, 1506, 1627]
    rows = [1106, 1161, 1218, 1274]
    grid = [["PATTERN", "SONG", "UTILITY", "7", "8", "9"],
            ["TEMPO", "PAD BANK", "VOICE EDIT", "4", "5", "6"],
            ["MACRO REC", "PAGE-", "PAGE+", "1", "2", "3"],
            ["MACRO", "EXIT", "ENTER", "PAGE", "0", "-"]]
    keys = []
    for r, y in enumerate(rows):
        for c, x in enumerate(cols):
            keys.append({"name": grid[r][c], "box": rect(near(bs, x, y))})
    for name, x, y in [("REC", 1775, 1107), ("STOP/CONTINUE", 1777, 1182), ("START", 1777, 1259),
                       ("DEC", 543, 1385), ("INC", 654, 1387), ("<", 543, 1475), (">", 654, 1475),
                       ("SENSE", 543, 1565), ("CLEAR", 654, 1565)]:
        keys.append({"name": name, "box": rect(near(bs, x, y))})
    pads = []
    for i, (letter, name, x, y) in enumerate([
            ("A", "TOM1", 807, 1387), ("B", "TOM2", 1001, 1387), ("C", "TOM3", 1193, 1388),
            ("D", "HH OPEN", 1388, 1390), ("E", "RIDE", 1580, 1390), ("F", "PERC1", 1775, 1391),
            ("G", "BD", 807, 1528), ("H", "SD", 1001, 1529), ("I", "TOM4", 1193, 1529),
            ("J", "HH CLOSE", 1388, 1531), ("K", "CRASH", 1580, 1531), ("L", "PERC2", 1775, 1532)]):
        pads.append({"letter": letter, "name": name, "box": rect(near(bs, x, y))})
    geo = panel.setdefault("geometry", {})
    geo["keys"] = keys
    geo["pads"] = pads
    geo["selector"] = rect(near(bs, 693, 1101))
    geo["volume"] = rect(near(bs, 805, 1101))
    geo["data"] = rect(near(bs, 896, 1103))
    # the wheel's cut-out in the case and the cheek either side of it: the drawing's lines run into the
    # wheel's, so no closed outline to find (px read off the drawing)
    geo["wheel_recess"] = rect((542, 1087, 90, 234))
    geo["wheel_humps"] = [rect((503, 1144, 39, 120)), rect((632, 1144, 19, 120))]
    geo["wheel"] = rect(near(bs, 544, 1128))
    geo["lcd_bezel"] = [mm(1002, X0), mm(838, Y0), round((1722 - 1002) / PX, 2), round((1006 - 838) / PX, 2)]
    geo["lcd_window"] = [mm(1167, X0), mm(879, Y0), round((1555 - 1167) / PX, 2), round((965 - 879) / PX, 2)]
    geo["top_face"] = [mm(379, X0), mm(792, Y0), round((2079 - 379) / PX, 2), round((1776 - 792) / PX, 2)]
    geo["rear_band"] = [mm(379, X0), mm(600, Y0), round((2079 - 379) / PX, 2), round((777 - 600) / PX, 2)]
    geo["size"] = [370.0, mm(1791, Y0)]
    panel["scale"] = f"{PX:.3f} px/mm: the drawing's footprint (343-2105 px at 300 dpi) = 370 mm"
    measure_print(img, panel)
    with open(sys.argv[2], "w") as f:
        json.dump(panel, f, indent=1)
        f.write("\n")


if __name__ == "__main__":
    main()
