"""The 3630's front panel from Alesis's straight-on press photo (docs/sources.md: 3630compressor_front_lg.jpg,
1200 x 750; private/a3630/docs/photos/alesis-3630compressor_front_lg.jpg). docs/panel.md says how.

The 19 in panel spans x 17-1183 px (1167 px for 482.6 mm: 2.418 px/mm; its 1U height, 107 px, gives 2.41).
Readings below are "photo mm": (px - 17) / 2.418 across, (px - 324) / 2.418 down. The camera stood a
little off to the left: the right channel's LEDs, separators and knobs come out 1.7 % closer together than
the left's. A perspective map with the panel's two ends fixed, x = p u / (1 + q u), fitted so channel B's
separators and LEDs are channel A's moved by one offset, takes that out (0.47 mm rms left over). The knob
tops stand some 15 mm proud of the panel and come out 1.3 % further from the photo's middle than the print
under them: a knob is drawn at its scale's centre (its ticks are symmetric about it), not where its top
shows.

Prints the corrected values PanelData.h holds (channel A; channel B is A + kChannelB).
"""
import numpy as np
from scipy.optimize import least_squares

W = 482.6
sepA = np.array([46.7, 71.1, 95.5, 119.5, 143.9, 167.9, 195.2, 219.2, 243.2])
sepB = np.array([258.1, 281.6, 306.0, 329.6, 353.6, 377.2, 404.1, 428.0, 451.6])
ioA = np.array([111.45, 116.06, 120.56, 125.15, 129.71, 134.16, 138.75, 143.49, 148.06])  # lit LEDs, centroids
ioB = np.array([322.56, 327.07, 331.68, 336.08, 340.58, 345.02, 349.56, 354.05, 358.56])
grA = np.array([70.58, 75.07, 79.62, 84.25, 88.77, 93.34, 97.87, 102.54])  # GR -12 .. -1


def F(u, q):
    p = 1 + W * q
    return p * u / (1 + q * u)


fit = least_squares(lambda v: F(np.r_[sepB, ioB], v[0]) - F(np.r_[sepA, ioA], v[0]) - v[1], [0, 211])
q, D = fit.x
sep = (F(sepA, q) + F(sepB, q) - D) / 2
io = (F(ioA, q) + F(ioB, q) - D) / 2
ioPitch = np.polyfit(np.arange(9), io, 1)
gr = F(grA, q)
grPitch = np.polyfit(np.arange(8), gr, 1)
pitch = (ioPitch[0] + grPitch[0]) / 2


def c(u):
    return float(F(u, q))


out = {
    "q": q, "D": D, "rms": float(np.sqrt(np.mean(fit.fun ** 2))),
    "separators": [round(float(v), 2) for v in sep],
    "knobs": [round(float((sep[i] + sep[i + 1]) / 2), 2) for i in range(5)] + [round(float((sep[6] + sep[7]) / 2), 2), round(float((sep[7] + sep[8]) / 2), 2)],
    "ledPitch": round(float(pitch), 3),
    "grFirst": round(float(grPitch[1] - 4 * grPitch[0]), 2),
    "ioFirst": round(float(ioPitch[1]), 2),
    "gateLeds": [round(c(202.74), 2), round(c(211.66), 2)],
    "ear": [round(c(26.1), 2), round(c(457.0), 2)],
    "slot": [round(c(2.1), 2), round(c(17.2), 2)],
    "logo": [round(c(47.0), 2), round(c(71.0), 2)],
    "title": [round(c(74.44), 2), round(c(116.5), 2), round(c(119.6), 2), round(c(243.18), 2)],  # bright columns at y 2.5-5.3 mm
    "power": [round(c(30.19), 2), round(c(40.53), 2)],
    "rocker": [round(c(32.1), 2), round(c(38.7), 2)],
    "channelA": [round(c(173.28), 2), round(c(189.83), 2)],
    "switchX": [round(c(175.05), 2), round(c(189.15), 2)],
    "switchMarkers": [round(c(169.4), 2), round(c(180.6), 2), round(c(183.4), 2)],
    "switchText": [round(c(171.3), 2), round(c(182.4), 2), round(c(185.5), 2)],
    "link": [round(c(244.5), 2), round(c(246.1), 2), round(c(250.85), 2)],
    "grWindow": [round(c(49.5), 2), round(c(105.6), 2)],
    "ioWindow": [round(c(109.0), 2), round(c(165.0), 2)],
    "gateWindow": [round(c(199.0), 2), round(c(215.8), 2)],
    "grBracket": [round(c(49.5), 2), round(c(106.9), 2), round(c(59.97), 2), round(c(95.95), 2)],
    "ioBracket": [round(c(109.0), 2), round(c(179.5), 2), round(c(117.5), 2), round(c(155.2), 2)],
    "gateBracket": [round(c(195.4), 2), round(c(243.8), 2), round(c(216.0), 2), round(c(222.5), 2)],
}
for k, v in out.items():
    print(k, v)


# ---- docs/panel.json: what the hardware view draws (mm from the panel's top-left, x right, y down) ----
import json
import os

S = out["separators"]
K = out["knobs"]
p = out["ledPitch"]
panel = {
    "source": "Alesis press photo 3630compressor_front_lg.jpg, 2.418 px/mm, perspective-corrected (tools/panel/measure.py)",
    "size": [482.6, 44.45],
    "channel_b": round(D, 2),
    "colours": {
        "face": "#343642", "ear": "#17171b", "slot": "#0b0b0d", "legend": "#e4e4e8", "box": "#8f8fa0", "box_ink": "#1b1a28",
        "rule": "#8e8e96", "knob": "#0c0c0e", "window": "#1c1e21", "rocker": "#101012",
        "led_red": "#e8302c", "led_yellow": "#ece23a", "led_green": "#b8e63a",
    },
    "ears": {"left": [0, out["ear"][0]], "right": [out["ear"][1], 482.6], "slot_x": [2.0, 17.0], "slot_y": [[2.1, 10.3], [32.5, 40.7]]},
    "logo": {"mark": "maker", "box": [out["logo"][0], 1.0, round(out["logo"][1] - out["logo"][0], 2), 4.2]},
    # 3630 COMPRESSOR, not drawn: an artwork place, the ink's box (the letters' strokes 0.14 mm past the measured ends)
    "name": {"mark": "name", "box": [round(out["title"][0] - 0.14, 2), 2.7, round(out["title"][1] - out["title"][0] + 0.31, 2), 2.45]},
    "texts": [
        {"text": "RMS/PEAK DUAL CHANNEL COMPRESSOR LIMITER WITH GATE", "x0": out["title"][2], "x1": out["title"][3], "y": 3.93, "cap": 2.07},
        {"text": "POWER", "x0": out["power"][0], "x1": out["power"][1], "y": 7.86, "cap": 1.65},
    ],
    "power": {"rocker": [out["rocker"][0], 18.0, round(out["rocker"][1] - out["rocker"][0], 2), 15.1]},
    # channel A; channel B is the same + channel_b
    "separators": {"x": S, "y": [10.5, 30.0], "w": 0.3},
    "boxes": {"y": [6.6, 9.1], "cap": 1.45, "gap": 0.35,
              "items": [{"text": t, "from": S[i], "to": S[i + 1]} for i, t in
                        [(0, "THRESHOLD"), (1, "RATIO"), (2, "ATTACK"), (3, "RELEASE"), (4, "OUTPUT"), (6, "THRESHOLD"), (7, "RATE")]]},
    "channel_title": {"text": "CHANNEL", "x": round((out["channelA"][0] + out["channelA"][1]) / 2, 2), "y": 8.06, "cap": 1.24},
    "knob": {"y": 20.5, "d": 10.9, "tick": [6.1, 7.7], "tick_w": 0.3, "label_cap": 1.05, "pointer_w": 0.45},
    "knobs": [
        {"name": "threshold", "x": K[0], "marks": [[-150, "-40"], [-100, "-30"], [-50, "-20"], [0, "-10"], [50, "0dB"], [100, "+10"], [150, "+20"]]},
        {"name": "ratio", "x": K[1], "marks": [[-150, "1:1"], [-50, "2:1"], [0, "4:1"], [50, "6:1"], [100, "10:1"], [150, "∞:1"]]},
        {"name": "attack", "x": K[2], "marks": [[-150, "0.1ms"], [-80, "5\nms"], [0, "50 ms"], [80, "150\nms"], [150, "200 ms"]]},
        {"name": "release", "x": K[3], "marks": [[-150, "50 ms"], [-80, "150\nms"], [0, "500 ms"], [80, "2 s"], [150, "3 s"]]},
        {"name": "output", "x": K[4], "marks": [[-150, "-20"], [-80, "-10"], [0, "0dB"], [80, "+10"], [150, "+20"]]},
        {"name": "gate", "x": K[5], "marks": [[-150, "OFF"], [-95, "-45"], [-35, "-30"], [0, ""], [35, "-25"], [95, "-15"], [150, "-10dB"]]},
        {"name": "rate", "x": K[6], "marks": [[-150, "20 ms"], [-80, "100\nms"], [0, "300 ms"], [80, "1.5\ns"], [150, "2 s"]]},
    ],
    "switch_cap": [8.8, 3.9],
    "switch_legend_cap": 1.24,
    "switches": [
        {"name": "peak", "x": out["switchX"][0], "y": 18.5, "lines": ["PEAK", "RMS"], "lines_y": [11.9, 13.7], "text_x": out["switchText"][0], "mark_x": out["switchMarkers"][0]},
        {"name": "knee", "x": out["switchX"][1], "y": 18.5, "lines": ["HARD KNEE", "SOFT KNEE"], "lines_y": [11.9, 13.7], "text_x": out["switchText"][1], "mark_x": out["switchMarkers"][1]},
        {"name": "meter", "x": out["switchX"][0], "y": 34.0, "lines": ["INPUT", "OUTPUT"], "lines_y": [27.3, 29.0], "text_x": out["switchText"][0], "mark_x": out["switchMarkers"][0]},
        {"name": "bypass", "x": out["switchX"][1], "y": 34.0, "lines": ["BYPASS", "COMP"], "lines_y": [27.3, 29.0], "text_x": out["switchText"][2], "mark_x": out["switchMarkers"][2]},
    ],
    "link": {"x": out["link"][2], "y": 18.9, "text_x": out["link"][1], "mark_x": out["link"][0],
             "lines": ["STEREO", "LINK", "CHA", "MASTER"], "lines_y": [10.8, 12.25, 13.7, 15.3], "mark_line": 1,
             "below": ["DUAL", "MONO"], "below_y": [24.4, 25.75], "below_mark_line": 1},
    "leds": {"y": 33.7, "d": 3.0, "pitch": p, "gr_first": out["grFirst"], "io_first": out["ioFirst"], "gate": out["gateLeds"],
             "io_colours": ["led_green"] * 6 + ["led_yellow"] * 3 + ["led_red"] * 3},
    "windows": {"gr": [out["grWindow"][0], 31.2, round(out["grWindow"][1] - out["grWindow"][0], 2), 5.6],
                "io": [out["ioWindow"][0], 31.2, round(out["ioWindow"][1] - out["ioWindow"][0], 2), 5.6],
                "gate": [out["gateWindow"][0], 31.5, round(out["gateWindow"][1] - out["gateWindow"][0], 2), 5.1]},
    "numbers": {"y": 39.08, "cap": 1.24,
                "gr": ["-30", "-25", "-20", "-15", "-12", "-9", "-6", "-5", "-4", "-3", "-2", "-1"],
                "io": ["-30", "-25", "-20", "-15", "-10", "-6", "-4", "-2", "0", "+2", "+4", "+6"],
                "gate": ["OPEN", "CLOSE"]},
    "brackets": {"y": 41.98, "hook": 1.0, "cap": 1.24, "w": 0.3, "items": [
        {"text": "GAIN REDUCTION dB", "x": out["grBracket"][:2], "text_x": out["grBracket"][2:]},
        {"text": "INPUT/OUTPUT DISPLAY dB", "x": out["ioBracket"][:2], "text_x": out["ioBracket"][2:]},
        {"text": "GATE", "x": out["gateBracket"][:2], "text_x": out["gateBracket"][2:]}]},
    # The rear, from Alesis's rear photo (3630compressor_back_large.jpg: the chassis spans x 78-1100 px,
    # y 316-417, for the 430.9 mm between the front's ears: 2.372 px/mm), mm from the chassis' left
    # edge as seen from behind, where channel B is on the left. Ink boxes thresholded at 165; the
    # photo is turned about 0.2 degrees, so each row's y is channel A's and B's mean. Caps are the ink
    # height less the blur (0.3 mm). The legends are a condensed bold sans (Nimbus Sans Narrow Bold
    # stands in, fitted to each box). Left out: the maker's name and "Made in China" under the logo
    # (the logo place covers the logo alone) and the serial sticker.
    "rear": {
        "chassis": [out["ear"][0], 0.9, round(out["ear"][1] - out["ear"][0], 2), 42.6],
        "jack_y": 15.6, "jack_d": 15.5, "jack_hole": 6.6,
        "jacks": [{"x": 64.86, "channel": 1, "kind": "output"}, {"x": 103.39, "channel": 1, "kind": "sidechain"}, {"x": 141.49, "channel": 1, "kind": "input"},
                  {"x": 249.5, "channel": 0, "kind": "output"}, {"x": 286.3, "channel": 0, "kind": "sidechain"}, {"x": 323.7, "channel": 0, "kind": "input"}],
        "switches": [{"x": 41.6, "channel": 1}, {"x": 225.6, "channel": 0}],
        "switch_y": 13.9, "switch_box": [11.0, 5.0],
        "brackets": [{"x": [41.69, 141.61], "text_x": [90.0, 112.77]}, {"x": [225.1, 324.6], "text_x": [277.22, 296.19]}],
        "bracket_y": 4.6, "bracket_hook": 1.8,
        "texts": [
            {"text": "CHANNEL B", "x0": 90.0, "x1": 112.77, "y": 5.6, "cap": 2.8},
            {"text": "CHANNEL A", "x0": 277.22, "x1": 296.19, "y": 5.6, "cap": 2.8},
            {"text": "-10dBV", "x0": 30.84, "x1": 38.85, "y": 20.7, "cap": 2.2},
            {"text": "+4dBu", "x0": 43.61, "x1": 52.04, "y": 20.7, "cap": 2.2},
            {"text": "IN/OUT LEVEL", "x0": 32.64, "x1": 50.77, "y": 24.7, "cap": 2.2},
            {"text": "-10dBV", "x0": 214.42, "x1": 224.12, "y": 20.7, "cap": 2.2},
            {"text": "+4dBu", "x0": 228.19, "x1": 236.2, "y": 20.7, "cap": 2.2},
            {"text": "IN/OUT LEVEL", "x0": 217.48, "x1": 235.61, "y": 24.7, "cap": 2.2},
            {"text": "OUTPUT", "x0": 58.32, "x1": 71.39, "y": 31.0, "cap": 2.9},
            {"text": "SIDE CHAIN", "x0": 93.48, "x1": 113.3, "y": 31.0, "cap": 2.7},
            {"text": "TIP=RETURN", "x0": 94.75, "x1": 112.45, "y": 34.4, "cap": 2.2},
            {"text": "RING=SEND", "x0": 95.17, "x1": 112.03, "y": 38.0, "cap": 2.2},
            {"text": "INPUT", "x0": 136.43, "x1": 146.55, "y": 31.0, "cap": 2.9},
            {"text": "OUTPUT", "x0": 242.75, "x1": 256.24, "y": 31.0, "cap": 2.9},
            {"text": "SIDE CHAIN", "x0": 276.64, "x1": 296.03, "y": 31.0, "cap": 2.7},
            {"text": "TIP=RETURN", "x0": 277.06, "x1": 296.03, "y": 34.4, "cap": 2.2},
            {"text": "RING=SEND", "x0": 277.9, "x1": 295.61, "y": 38.0, "cap": 2.2},
            {"text": "INPUT", "x0": 318.85, "x1": 328.55, "y": 31.0, "cap": 2.9},
            {"text": "POWER", "x0": 389.59, "x1": 401.39, "y": 24.74, "cap": 2.7},
            {"text": "9V AC", "x0": 392.54, "x1": 399.29, "y": 28.48, "cap": 1.9},
            {"text": "CAUTION:  TO PREVENT ELECTRICAL SHOCK DO NOT REMOVE COVERS.", "x0": 341.26, "x1": 418.84, "y": 34.05, "cap": 1.7},
            {"text": "NO USER SERVICEABLE PARTS INSIDE.", "x0": 358.13, "x1": 400.29, "y": 36.65, "cap": 1.7},
            {"text": "REFER SERVICING TO QUALIFIED SERVICE PERSONNEL.", "x0": 348.85, "x1": 409.57, "y": 39.7, "cap": 1.7},
        ],
        "logo": {"mark": "maker", "box": [159.0, 12.4, 48.1, 8.8]},
        "power": {"box": [390.5, 9.8, 8.5, 9.7], "hole": 3.6},
    },
}
path = os.path.join(os.path.dirname(__file__), "..", "..", "docs", "panel.json")
with open(path, "w") as f:
    json.dump(panel, f, indent=1, ensure_ascii=False)
    f.write("\n")
print("wrote", os.path.normpath(path))
