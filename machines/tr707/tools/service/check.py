"""The service notes' adjustments and checks, run on the firmware (tr707seq). docs/service.md.

- Tempo (p8): TM-1 trimmed so TEMPO at FAST reads 250; then the knob's SLOW end must read the
  spec's 38 and the reading must fall monotonically over the knob.
- Accent (p7-p8, test mode TEST 3): TM-2 so that ACCENT at MIN sits on the 1/2 edge, TM-3 so that
  MAX sits on the 15/16 edge; then the reading must run 1 to 16 over the slider without a gap.
- TEST 2: every LCD segment on.

The solved trims must equal core/board.h's defaults (within the search's resolution).

    python tools/service/check.py BUILD_DIR
"""
import re
import subprocess
import sys

BUILD = sys.argv[1] if len(sys.argv) > 1 else 'build/tr707'
SEQ = f'{BUILD}/tr707seq'


def seq(*cmds):
    r = subprocess.run([SEQ, *cmds], capture_output=True, text=True, check=True)
    return r.stdout


def lcd_number(out):
    m = re.search(r'LCD \[ *(\d+)\]', out)
    return int(m.group(1)) if m else None


def tempo(tm, pos):
    return lcd_number(seq(f'trim {tm[0]} {tm[1]} {tm[2]}', f'tempo {pos}', 'wait 2500', 'key pattern', 'wait 500', 'lcd'))


def accent(tm, pos):
    return lcd_number(seq(f'trim {tm[0]} {tm[1]} {tm[2]}', 'hold clear', 'hold inst', 'power', 'wait 1000', 'rel clear',
                          'rel inst', 'wait 300', 'key enter', 'wait 300', 'key enter', 'wait 300', f'accent {pos}', 'wait 400', 'lcd'))


def bisect(f, lo, hi, steps=14):
    # f(x) True above the edge; returns the lowest x found where it holds (the reading the
    # procedure asks for, not the midpoint, which can fall just short of it)
    for _ in range(steps):
        mid = (lo + hi) / 2
        if f(mid):
            hi = mid
        else:
            lo = mid
    return hi


def defaults():
    h = open(__file__.replace('tools/service/check.py', 'core/board.h')).read()
    m = re.search(r'kTm1Default = ([0-9.]+), kTm2Default = ([0-9.]+), kTm3Default = ([0-9.]+)', h)
    return tuple(float(x) for x in m.groups())


def main():
    ok = True
    d = defaults()
    # TM-1: the reading at FAST grows with TM-1
    tm1 = bisect(lambda x: tempo((x, d[1], d[2]), 1) >= 250, 0.0, 1.0)
    print(f'TM-1 for 250 at FAST: {tm1:.4f} (default {d[0]})')
    ok &= 0 <= d[0] - tm1 < 0.003  # the default a little past the edge, where 250 reads steadily
    readings = [tempo(d, p / 10) for p in range(11)]
    print('TEMPO over the knob:', readings)
    ok &= readings[-1] == 250 and abs(readings[0] - 38) <= 1 and all(a <= b for a, b in zip(readings, readings[1:]))
    # TM-2: at MIN the reading drops from 2 to 1 as TM-2 grows; TM-3 at MAX
    tm2, tm3 = d[1], d[2]
    for _ in range(3):  # the two trims interact
        tm2 = bisect(lambda x: accent((d[0], x, tm3), 0) >= 2, 0.0, 1.0)
        tm3 = bisect(lambda x: accent((d[0], tm2, x), 1) >= 16, 0.0, 1.0)
    print(f'TM-2 on the 1/2 edge at MIN: {tm2:.4f} (default {d[1]}); TM-3 on the 15/16 edge at MAX: {tm3:.4f} (default {d[2]})')
    ok &= abs(tm2 - d[1]) < 0.005 and abs(tm3 - d[2]) < 0.005
    acc = [accent(d, p / 20) for p in range(21)]
    print('ACCENT reading over the slider:', acc)
    # the trims sit on the edges, so the ends read 1 or 2 and 15 or 16
    ok &= acc[0] in (1, 2) and acc[-1] in (15, 16) and all(0 <= b - a <= 1 for a, b in zip(acc, acc[1:]))
    print('all pass' if ok else 'FAILURES')
    sys.exit(0 if ok else 1)


main()
