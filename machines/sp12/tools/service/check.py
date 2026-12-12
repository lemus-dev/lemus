#!/usr/bin/env python3
"""The service manual's checks (section 6, the debug EPROM's tests) on the emulated unit: runs
sp12service (the debug EPROM in IC114's place) and compares each test's display and measurement
with what the manual says a working unit shows.

    tools/service/check.py [path/to/sp12service]
"""
import re
import subprocess
import sys

RUN = sys.argv[1] if len(sys.argv) > 1 else 'build/sp12/sp12service'


def main():
    out = subprocess.run([RUN], check=True, capture_output=True, text=True).stdout
    lines = [l.split(' | ') for l in out.splitlines() if l.strip()]
    by = {}
    for l in lines:
        by.setdefault(l[0][:2], []).append(l)
    checks = []

    def check(ok, what):
        checks.append((ok, what))
        print(('ok    ' if ok else 'FAIL  ') + what)

    def lcd(test, i=0):
        rows = by.get(test, [])
        return rows[i] if i < len(rows) else ['', '', '', '']

    check('Diagnostic' in lcd('00')[1], 'sign-on: "Diagnostic 1.x / Enter Test #" after the memory test')
    check(lcd('01')[2].strip() == 'record', '01 buttons: RECORD/EDIT held shows "record"')
    check(re.fullmatch(r'\s*0\s+0\s+0\s+0', lcd('02', 0)[1]) is not None and re.fullmatch(r'\s*0\s+0\s+0\s+0', lcd('02', 0)[2]) is not None,
          '02 sliders: all at the bottom read 0')
    check(re.fullmatch(r'\s*255\s+255\s+255\s+255', lcd('02', 1)[1]) is not None, '02 sliders: all at the top read 255')
    check(lcd('05', 0)[1].strip() == 'CTC R/W Test: OK', '05 CTC: "CTC R/W Test: OK"')
    check(lcd('05', 1)[1].strip() == 'CTC Int Test: OK', '05 CTC: "CTC Int Test: OK" (interrupts and counting)')
    check(lcd('06')[1].strip() == 'SIO R/W Test: OK', '06 SIO: "SIO R/W Test: OK"')
    check(lcd('07')[1].strip() == 'Sound Mem: OK', '07 sound memory (Turbo, banks 6 and 7): "Sound Mem: OK"')
    check([r[2].strip() for r in by.get('09', [])] == ['TAP', 'STEP', 'RUN'], '09 footswitches: TAP, STEP, RUN')
    check(lcd('10')[1].strip() == 'MIDI: OK', '10 MIDI, out looped to in: "MIDI: OK"')
    check(lcd('14', 1)[1].strip() == 'NV RAM Test: OK', '14 NV RAM across a power cycle: "NV RAM Test: OK"')
    check('RT1 = 800' in lcd('15')[2], '15 DAC trim: the sampling ADC reads 800 with nothing at the input')
    hard = int(lcd('16', 0)[2] or 0)
    soft = int(lcd('16', 1)[2] or 0)
    check(195 <= hard <= 205, f'16 dynamic buttons: a hard hit reads 200 (the trim target): {hard}')
    check(20 <= soft < hard, f'16 dynamic buttons: a soft hit reads less, within 20-200: {soft}')
    for r in by.get('13', []):
        m = re.match(r'([\d.]+) Hz, ([\d.]+) V \(sine\)', r[3])
        ch = int(r[0].split()[-1])
        f, v = float(m.group(1)), float(m.group(2))
        ok_f = abs(f - 26041.67 / 26) < 0.2
        if ch >= 3:
            check(ok_f and 4.5 < v < 5.0, f'13 sound test, channel {ch}: 1 kHz (26 samples a cycle, {f:.2f} Hz), {v:.2f} V, inside the DAC\'s +-5 V')
        else:
            check(ok_f, f'13 sound test, channel {ch} (dynamic filter): {f:.2f} Hz, {v:.2f} V')
    m = re.search(r'every ([\d.]+) ms', lcd('08')[3] if len(lcd('08')) > 3 else '')
    check(m is not None and abs(float(m.group(1)) - 600) < 10, '08 metronome: a click every 600 ms' + (f' ({m.group(1)} ms)' if m else ''))
    # the dynamic filters' trim (RT5, RT6): Q forced from +15 V through R111 4.7k, GAIN high: 1.3 kHz
    trim = subprocess.run([RUN.replace('sp12service', 'sp12circuitrun'), 'trim'], check=True, capture_output=True, text=True).stdout
    m = re.search(r'trim oscillation ([\d.]+) Hz', trim)
    check(m is not None and abs(float(m.group(1)) - 1300) < 6.5, 'RT5/RT6 trim: the Q-forced dynamic filters oscillate at 1.3 kHz' + (f' ({m.group(1)} Hz)' if m else ''))
    bad = sum(1 for ok, _ in checks if not ok)
    print(f'{len(checks) - bad}/{len(checks)} service checks pass')
    return 1 if bad else 0


if __name__ == '__main__':
    sys.exit(main())
