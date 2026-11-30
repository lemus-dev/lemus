"""MDE interpreter v8: the v6 core plus options for op1/op3, MR on writes, the special fields."""
from fields import fields


def decode(prog):
    out = []
    for b in prog:
        f = fields(b)
        c = f['C'] / 512.0
        if f['S']:
            c = -c
        out.append(dict(A=f['A'], c=c, src=f['src'], op=f['op'], P=f['P'], F8=f['F8'], G=f['G'] | (f['b4_7'] << 3),
                        H=f['H'], b10=f['b10']))
    return out


def run(prog, cfg, buses, nsamp, words=range(128), watch=(), clip=1e4):
    W = decode(prog)
    words = list(words)
    seq = []
    for w in words:
        a = W[w]; b = W[(w + 1) % 128]
        g = b if cfg['ghnext'] else a
        seq.append((a['A'], a['c'], a['src'], b['op'], b['P'] == 1, b['F8'], g['G'], g['H'], g['b10']))
    nw = len(seq)
    mem = [0.0] * 65536
    base = 0
    op1m, op3m, mrw, b10m, s3m, s2m, hold = cfg['op1'], cfg['op3'], cfg['mrw'], cfg['b10'], cfg['s3'], cfg['s2'], cfg['hold']
    out = {k: [0.0] * nsamp for k in watch}
    acc = 0.0; T = 0.0; MR = 0.0; IN = 0.0
    for n in range(nsamp):
        bus = buses(n)
        for t in range(nw):
            A, c, src, op, isw, F8, G, H, b10 = seq[t]
            if b10 and b10m != 'c':
                c = {'0': 0.0, '1': 1.0}[b10m]
            if src >= 4:
                X = bus[src - 4]; IN = X
            elif src == 0:
                X = MR
            elif src == 1:
                X = T
            elif src == 2:
                X = IN if s2m == 'IN' else T if s2m == 'T' else 0.0
            else:
                X = {'0': 0.0, 'T': T, 'MR': MR}[s3m]
            prev = acc
            if F8:
                T = prev
            mode = op1m if op == 1 else op3m if op == 3 else None
            if op == 0:
                acc = X * c
            elif op == 2:
                acc = prev + X * c
            elif mode == 'sof':
                acc = prev * c + X
            elif mode == 'sofT':        # result to T, ACC unchanged
                T = prev * c + X
            elif mode == 'sofTA':       # result to both
                acc = prev * c + X; T = acc
            elif mode == 'macT':        # mac, result also to T
                acc = prev + X * c; T = acc
            elif mode == 'loadT':
                acc = X * c; T = acc
            if acc > clip: acc = clip
            elif acc < -clip: acc = -clip
            addr = (A + base) & 0xFFFF
            if isw:
                mem[addr] = prev
                if A in out: out[A][n] = prev
                if mrw == '0': MR = 0.0
                elif mrw == 'w': MR = prev
            else:
                if not (hold and G):
                    MR = mem[addr]
        base = (base - 1) & 0xFFFF
    return out
