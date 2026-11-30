"""Korg M1 MDE (MB87405) interpreter: the decoded instruction set (see docs/mde.md).

Instruction k = address A, operand select and coefficient from word k; op, write flag P and the T latch
flag F8 from word k+1.
  X:  src 0 = MR (data read by the previous instruction), 1 = ACC, 2 = T,
      3 = LFO unit (behavioural),
      4..7 = input buses A..D
  op: 0  ACC = c*X        1  ACC = X + c*X        2  ACC = ACC + c*X      3  ACC = T + c*X
      (one multiplier c*X; op picks the adder's other input: 0, X, ACC or T)
  F8: T = ACC after the instruction
  P:  the access at A is a write of ACC from before the instruction; otherwise a read into MR.
Delay RAM offsets move up by one each sample.
"""
import math
from fields import fields


def decode(prog):
    out = []
    for k in range(128):
        a = fields(prog[k]); b = fields(prog[(k + 1) % 128])
        c = a['C'] / 512.0
        if a['S']:
            c = -c
        lfoctx = a['H'] not in (0, 1) or a['src'] == 3
        out.append(dict(tri=(prog[k][5] >> 5) & 1, lfoctx=lfoctx, A_=0, A=a['A'], c=c, csign=a['S'], src=a['src'], op=b['op'], wr=b['P'] == 1, f8=b['F8'],
                        G=a['G'] | (a['b4_7'] << 3), H=a['H'], b10=a['b10'], gn=b['G'] | (b['b4_7'] << 3),
                        hn=b['H'], b10n=b['b10'], Q=a['Q']))
    return out


class MDE:
    def __init__(self, prog, opts=None):
        self.ins = decode(prog)
        self.mem = [0.0] * 65536
        self.base = 0
        self.acc = 0.0
        self.T = 0.0
        self.MR = 0.0
        self.opts = opts or {}
        self.MOD = 0.0      # modulation offset (fraction of full scale), latched by G bit 1 (next word)
        self.AR = 0         # base address of a modulated read, latched by G bit 2 (next word)
        self.modscale = self.opts.get('modscale', 256.0)
        self.WD = 0.0       # write-data latch (src 2)
        self.CR = 0.0       # coefficient register (b10), latched by G bit 0 (next word)
        self.PH = [0, 0]    # LFO phase accumulators, 20 bits (OS: f = A x 31250 / 2^20)
        self.prog = prog

    def sample(self, bus, words=range(128), watch=None):
        mem, base = self.mem, self.base
        acc, T, MR = self.acc, self.T, self.MR
        s2 = self.opts.get('s2', 0.0)
        MOD, AR, ms, CR = self.MOD, self.AR, self.modscale, self.CR
        WD = self.WD
        stepped = [False, False]
        lfo_off = [0, 0]
        lfo_sel = 0
        for k in words:
            i = self.ins[k]
            src = i['src']
            modread = (i['H'] & 0x1F) == 1
            if modread:
                pos = MOD * ms
                ip = int(pos // 1)
                frac = pos - ip
                addr = (AR + i['A'] + ip + base) & 0xFFFF
            else:
                frac = 0.0
                addr = (i['A'] + base) & 0xFFFF
            H = i['H']
            if H not in (0, 1) and (H & 2):
                # LFO phase op (H bit 0 = which LFO); the first one in a sample advances the phase by A,
                # later ones set a phase offset (A in 16-bit units) for the next waveform read.
                lfo_sel = H & 1
                if not stepped[lfo_sel] and i['A'] not in (0, 0x2000, 0xA000, 0xC000, 0xE000):
                    self.PH[lfo_sel] = (self.PH[lfo_sel] + i['A']) & 0xFFFFF
                    stepped[lfo_sel] = True
                    lfo_off[lfo_sel] = 0
                else:
                    lfo_off[lfo_sel] = i['A']
            if src == 0:
                X = MR
            elif src == 1:
                X = acc
            elif src >= 4:
                X = bus[src - 4]
            elif src == 2:
                X = T
            elif src == 3:
                ph = ((self.PH[lfo_sel] >> 4) + lfo_off[lfo_sel]) & 0xFFFF
                x = ph / 65536.0
                if i['tri']:
                    X = 1.0 - abs(2.0 * x - 1.0)          # 0 at phase 0, 1 at half cycle
                else:
                    X = 0.5 - 0.5 * math.cos(2 * math.pi * x)
            else:
                X = 0.0
            c = i['c']
            if i['b10']:
                # coefficient register; in the LFO block it interpolates the waveform, modelled exactly (0)
                c = 0.0 if i['lfoctx'] else (-CR if i['csign'] else CR)
            op = i['op']
            prev = acc
            if op == 0:
                acc = c * X
            elif op == 1:
                acc = X + c * X
            elif op == 2:
                acc = prev + c * X
            else:
                acc = T + c * X
            if i['f8']:
                T = acc
            gl = i['gn'] if i['hn'] in (0, 1) else 0   # G is latch control unless the next word is an LFO word
            if gl & 1:
                CR = acc
            if gl & 2:
                MOD = acc
            if gl & 4:
                if modread:
                    CR = frac        # the first tap of a modulated read loads the interpolation fraction
                else:
                    AR = i['A']      # a plain read marks the base of the next modulated read
            if i['wr']:
                mem[addr] = prev
                WD = prev
                if watch is not None and i['A'] in watch:
                    watch[i['A']].append(prev)
                MR = 0.0
            else:
                MR = mem[addr]
        self.base = (base - 1) & 0xFFFF
        self.acc, self.T, self.MR = acc, T, MR
        self.MOD, self.AR, self.CR, self.WD = MOD, AR, CR, WD
