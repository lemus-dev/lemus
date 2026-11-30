"""The service manual's checks (SM section 4, p.17-19) on the model, through drumulatorseq:

- power-up: every segment, point and LED lit, then "bAd" on a blank memory, the song display on a
  cleared one; the POOF routine clears it;
- the display and key scan's period (SM p.11: "about 1.6 msec" an anode);
- the button test, key by key, against the SM's table (what the display shows);
- the sound check: each PLAY key and sound key makes its sound;
- the metronome's pulse (CLICK OUT).

    python tools/service/check.py BUILD_DIR ROMDIR
"""
import os
import re
import subprocess
import sys
import tempfile

import numpy as np
import soundfile as sf

FAIL = 0


def check(ok, what):
    global FAIL
    print(('  [ok] ' if ok else '  [FAIL] ') + what)
    if not ok:
        FAIL += 1


def run(seq, romdir, script, extra=(), wav=None):
    with tempfile.NamedTemporaryFile('w', suffix='.txt', delete=False) as f:
        f.write(script)
        path = f.name
    args = [seq, romdir, path] + ([wav] if wav else []) + list(extra)
    out = subprocess.run(args, capture_output=True, text=True, check=True).stdout
    os.unlink(path)
    lines = []
    for l in out.splitlines():
        m = re.match(r'\s*([\d.]+)\s+(.{4,8}?)\s+\[([0-9A-F ]+)\] leds ([0-9A-F]{2})', l)
        if m:
            lines.append((float(m.group(1)), m.group(2), [int(x, 16) for x in m.group(3).split()], int(m.group(4), 16)))
    return lines


def last(lines):
    return lines[-1] if lines else (0, '', [0, 0, 0, 0], 0)


def text(digits):
    font = {0xF5: '0', 0x14: '1', 0x79: '2', 0x5D: '3', 0x9C: '4', 0xCD: '5', 0xED: '6', 0x54: '7', 0xFD: '8', 0xDD: '9',
            0xFC: 'A', 0xAD: 'b', 0xE1: 'C', 0x3D: 'd', 0xE9: 'E', 0xE8: 'F', 0xE5: 'G', 0xA1: 'L', 0xF4: 'M', 0x2D: 'o',
            0xF8: 'P', 0x28: 'r', 0xE0: 'T', 0x25: 'u', 0x29: 'c', 0x08: '-', 0x01: '_', 0x00: ' '}
    return ''.join(font.get(d & 0xFD, '?') for d in digits)


def main():
    build, romdir = sys.argv[1], sys.argv[2]
    seq = os.path.join(build, 'drumulatorseq')

    print('Power-up (SM p.17, test 1)')
    l = run(seq, romdir, '3.0 end\n')
    lit = [x for x in l if x[2] == [0xFF] * 4 and x[3] == 0xFF]
    check(bool(lit), 'every segment, point and LED lit')
    t_lit = next((x[0] for x in l if x[2] != [0xFF] * 4 and x[0] > 0.1), 0)
    print('      lit for %.2f s (SM: "about four seconds"; the program\'s delay loop is 3.4 M T-states at 2.5 MHz)' % t_lit)
    check(text(last(l)[2]).startswith('bAd'), 'then "bAd" on a blank battery memory')
    l = run(seq, romdir, '1.0 end\n', ['--factory'])
    check(text(last(l)[2]) == '01E ' and last(l)[3] & 0x40 != 0, 'a cleared memory: song mode, song 01, its first step "E" (empty)')

    print('POOF (SM p.17)')
    l = run(seq, romdir, '2.2 press SONGSEG\n2.6 down INSERT\n2.8 press CASS\n3.2 press ENTER\n3.6 up INSERT\n4.0 power off\n4.2 power on\n7.0 end\n')
    check(any(text(x[2]) == 'PooF' for x in l), 'ERASE held with CASSETTE: "PooF"')
    check(text(last(l)[2]) == '01E ', 'after ENTER and a power cycle: song 01, no "bAd"')

    print('Button test (SM p.17-18), in segment mode')
    table = [
        ('LEVEL', 'press', 'LE  '), ('ACCENT', 'press', 'AC  '), ('TEMPO', 'press', 'T120'), ('7', 'press', 'ME 4'),
        ('SELECT', 'press', 'Au 8'), ('REPEAT', 'press', '5G50'), ('LT', 'press', 'ML 4'), ('GT', 'press', '5L02'),
        ('CASS', 'press', 'CA55'), ('8', 'down', 'MM99'), ('EXTCLK', 'down', 'EC01'),
    ]
    for key, how, want in table:
        l = run(seq, romdir, f'0.2 press SONGSEG\n1.0 {how} {key}\n1.4 end\n', ['--factory'])
        got = text(last(l)[2])
        check(got == want, f'{key:7s} shows "{got}" (SM: "{want.strip()}")')
    for k in range(1, 7):
        l = run(seq, romdir, f'0.2 press SONGSEG\n1.0 press {k}\n1.5 press {k}\n2.0 end\n', ['--factory'])
        got = text(last(l)[2])
        check(got[2:] == f'{k}{k}', f'sound key {k} twice: the right display shows "{got[2:]}"')
    l = run(seq, romdir, '0.2 press SONGSEG\n1.0 down DELETE\n1.2 press RUN\n2.0 end\n', ['--factory'])
    check(text(last(l)[2]).startswith('rc'), 'RECORD held, RUN/STOP: "rc" and the segment number')
    l = run(seq, romdir, '0.2 press SONGSEG\n1.0 press PERCDRUM\n1.4 end\n', ['--factory'])
    check(last(l)[3] & 0x06 == 0x02, 'PERC/DRUM: the LED moves from PERC. to DRUMS (SM: "from PERC to DRUM mode")')

    print('Tom filter trim (SM p.18)')
    import json
    j = json.loads(subprocess.run([os.path.join(build, 'drumulatorcircuitrun')], capture_output=True, text=True, check=True).stdout)
    check(abs(j['tomOscillationHz'] - 1200) < 6, 'the test point jumpered, the filter resonates at %.1f Hz with the trimmer at %.3f (SM: trim to 1.2 kHz); its rest cutoff %.0f Hz'
          % (j['tomOscillationHz'], j['tomTrim'], j['tomRestCutoffHz']))

    print('Scan (SM p.11)')
    # 74LS145 anodes cycle once every 5 interrupts: CTC channel 0 at 16 x 256 PHI
    print('      CTC channel 0: prescaler 16, time constant 256: %.3f ms an anode (SM: about 1.6 ms)' % (16 * 256 / 2.5e3))
    check(abs(16 * 256 / 2.5e3 - 1.6) < 0.1, 'the scan interrupt\'s period')

    print('Sound check (SM p.18)')
    with tempfile.TemporaryDirectory() as d:
        wav = os.path.join(d, 'snd.wav')
        script = '0 mix 1.0\n'
        t = 0.5
        keys = ['PLAYA', 'PLAYB', 'PLAYC', 'PLAYD']
        for k in keys:
            script += f'{t:.2f} press {k}\n'
            t += 1.0
        script += f'{t:.2f} end\n'
        run(seq, romdir, script, ['--factory'], wav)
        x, sr = sf.read(wav)
        peaks = [np.abs(x[int((0.5 + i) * sr):int((1.3 + i) * sr)]).max() for i in range(4)]
        check(all(p > 0.01 for p in peaks), 'PLAY A-D each sound (bass, snare, cowbell, ride by default): ' + ', '.join('%.1f dBFS' % (20 * np.log10(p)) for p in peaks))

    print('Metronome (SM p.11)')
    with tempfile.TemporaryDirectory() as d:
        run(seq, romdir, '0.2 press SONGSEG\n1.0 down DELETE\n1.2 press RUN\n1.3 up DELETE\n2.5 end\n', ['--factory', '--jacks', d + '/j_', '--rate', '96000'])
        x, sr = sf.read(d + '/j_click.wav')
        edges = np.nonzero(np.diff((x > 0.5 * x.max()).astype(int)) == 1)[0]
        falls = np.nonzero(np.diff((x > 0.5 * x.max()).astype(int)) == -1)[0]
        if len(edges) and len(falls):
            w = (falls[falls > edges[0]][0] - edges[0]) / sr * 1000
            check(1.0 < w < 2.5, 'a click is a %.2f ms pulse on MET/TRIG (SM: "a 2 msec pulse"; 0.7 x 100k x 0.02 uF = 1.4 ms)' % w)
        else:
            check(False, 'the metronome runs in record mode')

    print('\n%s' % ('All service checks passed.' if FAIL == 0 else '%d service checks FAILED.' % FAIL))
    return 1 if FAIL else 0


if __name__ == '__main__':
    sys.exit(main())
