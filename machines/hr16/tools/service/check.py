"""The service manual's checks (SM 6.2, 6.3), run on the firmware through hr16seq, both models:

1. Self test (power up holding QUANT and MIDI/UTIL, MIDI OUT cabled to MIDI IN, TAPE OUT to TAPE IN):
   RAM, EPROM, the LEDs one by one, MIDI and tape all pass, then DAC adjust.
2. DAC adjust (hold PATT, press VOICE): a tom at a low level about once a second; STOP ends it.
3. Clear memory (power up holding ERASE, DELETE and RECORD): the firmware starts afresh.

    python tools/service/check.py BUILD_DIR
"""
import os
import re
import subprocess
import sys

FAILS = 0


def check(ok, what):
    global FAILS
    print('  [%s] %s' % ('ok' if ok else 'FAIL', what))
    FAILS += 0 if ok else 1


def seq(build, model, lines, cmds=False):
    args = [os.path.join(build, 'hr16seq'), '--model', model] + (['--cmds'] if cmds else []) + ['-'] + lines
    return subprocess.run(args, capture_output=True, text=True, check=True).stdout


def main():
    build = sys.argv[1] if len(sys.argv) > 1 else '../build/hr16'
    for model, name in [('hr16', 'HR-16'), ('hr16b', 'HR-16:B')]:
        print(name)
        out = seq(build, model, ['0 loop midi on', '0 loop tape inv', '0 power off', '0.1 down QUANT', '0.1 down MIDI', '0.2 power on',
                                 '1.5 up QUANT', '1.5 up MIDI', '26 end'])
        for text, what in [('ALL RAM OK', 'self test: RAM'), ('EPROM OK', 'self test: EPROM'), ('MIDI IN/OUT OK', 'self test: MIDI in and out'),
                           ('TAPE IN/OUT OK', 'self test: tape in and out'), ('DAC OFFSET CAL', 'self test ends in DAC adjust')]:
            check(text in out, what)
        leds = set()
        for l in out.splitlines():
            if 'LED TEST' in l:
                leds.update(l.split('|')[-1].split())
        check({'PLAY', 'RECORD', 'VOICE', 'TUNE', 'MIX', 'TEMPO', 'MIDI', 'PATT', 'SONG'} <= leds, 'self test: every LED lights')

        out = seq(build, model, ['2.5 down PATT', '2.6 press VOICE', '2.8 up PATT', '7.0 press STOP', '7.5 lcd', '7.6 end'], cmds=True)
        hits = [l for l in out.splitlines() if ' cmd ' in l and 'level F8' not in l]
        times = [float(l.split()[0]) for l in hits]
        levels = {re.search(r'level (\w\w)', l).group(1) for l in hits}
        addrs = {re.search(r'addr (\w+)', l).group(1) for l in hits}
        gaps = [b - a for a, b in zip(times, times[1:])]
        check(len(hits) >= 4 and len(addrs) == 1 and all(0.6 < g < 1.2 for g in gaps),
              'DAC adjust: one sound every %.2f s' % (sum(gaps) / max(1, len(gaps))))
        check(all(int(lv, 16) >> 4 >= 4 for lv in levels), 'DAC adjust: at a low level (%s)' % ', '.join(sorted(levels)))
        check('DAC OFFSET CAL' not in out.splitlines()[-1], 'STOP ends DAC adjust')

        out = seq(build, model, ['0 power off', '0.1 down ERASE', '0.1 down DELETE', '0.1 down RECORD', '0.2 power on', '1.5 up ERASE',
                                 '1.5 up DELETE', '1.5 up RECORD', '4 lcd', '4.1 end'])
        check('SELECT PATT 00' in out.splitlines()[-1], 'clear memory: the firmware starts afresh on SELECT PATT 00')
    print('PASS' if FAILS == 0 else 'FAIL (%d)' % FAILS)
    return 0 if FAILS == 0 else 1


if __name__ == '__main__':
    sys.exit(main())
