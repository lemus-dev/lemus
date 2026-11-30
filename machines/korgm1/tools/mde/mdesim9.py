"""MDE interpreter v9: v6 core with pluggable semantics for op1/op3 and F8 timing."""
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


OPS = {
    'sof':   lambda a, x, c, T: (a * c + x, T),
    'sofT':  lambda a, x, c, T: (a, a * c + x),
    'sofTA': lambda a, x, c, T: (a * c + x, a * c + x),
    'Tsof':  lambda a, x, c, T: (a * c + x, a),
    'macT':  lambda a, x, c, T: (a + x * c, a + x * c),
    'macTo': lambda a, x, c, T: (a + x * c, a),
    'cmul':  lambda a, x, c, T: ((a + x) * c, T),
    'xsof':  lambda a, x, c, T: (x * c + a, T),
    'TofA':  lambda a, x, c, T: (x * c, a * 1.0),
    'loadT': lambda a, x, c, T: (x * c, x * c),
}


def run(prog, cfg, buses, nsamp, words=range(128), watch=(), clip=1e6):
    W = decode(prog)
    words = list(words)
    seq = []
    for w in words:
        A, c, src, _, _, _ = W[w]
        _, _, _, op, P, F8 = W[(w + 1) % 128]
        seq.append((A, c, src, op, P == 1, F8))
    nw = len(seq)
    mem = [0.0] * 65536
    base = 0
    o1, o3 = OPS[cfg['op1']], OPS[cfg['op3']]
    f8m = cfg['f8']
    out = {k: [0.0] * nsamp for k in watch}
    acc = 0.0; T = 0.0; MR = 0.0; IN = 0.0; WD = 0.0; MRp = 0.0; T2 = 0.0; Pp = 0.0
    for n in range(nsamp):
        bus = buses(n)
        for t in range(nw):
            A, c, src, op, isw, F8 = seq[t]
            if src >= 4:
                X = bus[src - 4]; IN = X
            elif src == 0:
                X = MR
            elif src == 1:
                X = T
            elif src == 2:
                m = cfg.get('s2', 'IN')
                X = IN if m == 'IN' else WD if m == 'WD' else MRp if m == 'MRp' else T2 if m == 'T2' else Pp if m == 'Pp' else 0.0
            else:
                X = 0.0
            prev = acc
            if F8 and f8m == 'Tb':
                T = prev
            if op == 0:
                acc = X * c
            elif op == 2:
                acc = prev + X * c
            elif op == 1:
                acc, T = o1(prev, X, c, T)
            else:
                acc, T = o3(prev, X, c, T)
            if F8 and f8m == 'Ta':
                T = acc
            if acc > clip: acc = clip
            elif acc < -clip: acc = -clip
            addr = (A + base) & 0xFFFF
            T2 = T if cfg.get('t2') == 'T' else T2
            if isw:
                mem[addr] = prev
                WD = prev
                if A in out: out[A][n] = prev
                MRp = MR
                MR = 0.0 if cfg.get('mrw', '0') == '0' else prev
            else:
                MRp = MR
                MR = mem[addr]
            Pp = acc
        base = (base - 1) & 0xFFFF
    return out
