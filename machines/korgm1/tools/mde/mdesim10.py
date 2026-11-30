"""MDE interpreter v10: pairing as v6 (operand/address/coef from word k; op, P, F8 from word k+1),
with the T latch and src1 semantics as options."""
from fields import fields


def decode(prog):
    out = []
    for b in prog:
        f = fields(b)
        c = f['C'] / 512.0
        if f['S']:
            c = -c
        out.append((f['A'], c, f['src'], f['op'], f['P'], f['F8']))
    return out


def run(prog, cfg, buses, nsamp, words=range(128), watch=(), clip=1e6):
    W = decode(prog)
    words = list(words)
    seq = []
    for w in words:
        A, c, src, _, _, F8own = W[w]
        _, _, _, op, P, F8n = W[(w + 1) % 128]
        seq.append((A, c, src, op, P == 1, F8n if cfg['f8w'] == 'next' else F8own))
    nw = len(seq)
    mem = [0.0] * 65536
    base = 0
    f8t, s1, o13 = cfg['f8t'], cfg['s1'], cfg['o13']
    out = {k: [0.0] * nsamp for k in watch}
    acc = 0.0; T = 0.0; MR = 0.0; IN = 0.0; A1 = 0.0; A2 = 0.0
    for n in range(nsamp):
        bus = buses(n)
        for t in range(nw):
            A, c, src, op, isw, F8 = seq[t]
            if F8 and f8t == 'pre':
                T = acc
            if src >= 4:
                X = bus[src - 4]; IN = X
            elif src == 0:
                X = MR
            elif src == 1:
                X = T if s1 == 'T' else acc if s1 == 'ACC' else A1 if s1 == 'A1' else A2
            elif src == 2:
                X = IN
            else:
                X = 0.0
            prev = acc
            if F8 and f8t == 'mid':
                T = prev
            if op == 0:
                acc = X * c
            elif op == 2:
                acc = prev + X * c
            elif o13 == 'sof':
                acc = prev * c + X
            elif o13 == 'xmac':        # X*c + X (1+c)X ... plus acc if op3
                acc = (prev if op == 3 else 0.0) + X * c + X
            if F8 and f8t == 'post':
                T = acc
            if acc > clip: acc = clip
            elif acc < -clip: acc = -clip
            A2 = A1; A1 = prev
            addr = (A + base) & 0xFFFF
            if isw:
                mem[addr] = prev
                if A in out: out[A][n] = prev
                MR = 0.0
            else:
                MR = mem[addr]
        base = (base - 1) & 0xFFFF
    return out
