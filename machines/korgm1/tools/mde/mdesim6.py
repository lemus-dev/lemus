"""MDE interpreter v6: operand/address/coefficient from word k; op and write flag from word k+1;
options for s1/s2 meaning, op bit 0, F8 (own word or next), latencies."""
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


def run(prog, cfg, buses, nsamp, words=range(128), watch=(), clip=1e4):
    W = decode(prog)
    words = list(words)
    seq = []
    for w in words:
        A, c, src, _, _, F8 = W[w]
        _, _, _, op, P, F8n = W[(w + 1) % 128]
        seq.append((A, c, src, op, P == 1, F8 if cfg['f8own'] else F8n))
    nw = len(seq)
    mem = [0.0] * 65536
    base = 0
    Lr, wo = cfg['Lr'], cfg['w']
    b0, f8, s1m, s2m = cfg['bit0'], cfg['f8'], cfg['s1'], cfg['s2']
    out = {k: [0.0] * nsamp for k in watch}
    acc = 0.0; T = 0.0; IN = 0.0; Xp = 0.0; Pp = 0.0
    R = [0.0] * 8
    for n in range(nsamp):
        bus = buses(n)
        for t in range(nw):
            A, c, src, op, isw, F8 = seq[t]
            MR = R[Lr - 1]
            if src >= 4:
                X = bus[src - 4]; IN = X
            elif src == 0:
                X = MR
            elif src == 1:
                X = acc if s1m == 'ACC' else T if s1m == 'T' else Xp if s1m == 'Xp' else Pp
            elif src == 2:
                X = R[Lr] if s2m == 'MRp' else IN if s2m == 'IN' else T
            else:
                X = 0.0
            prev = acc
            if F8 and f8 == 'Tb':
                T = prev
            if op & 1 and b0 == 'byp':
                p = X
            elif op & 1 and b0 == 'onepc':
                p = X * (1.0 + c)
            else:
                p = X * c
            if op & 1 and b0 == 'sof':
                acc = prev * c + X
            else:
                acc = (prev + p) if (op & 2) else p
            if op & 1 and b0 == 'Tb':
                T = prev
            if op & 1 and b0 == 'Ta':
                T = acc
            if F8 and f8 == 'Ta':
                T = acc
            if acc > clip: acc = clip
            elif acc < -clip: acc = -clip
            addr = (A + base) & 0xFFFF
            if isw:
                v = acc if wo == 0 else prev
                mem[addr] = v
                if A in out: out[A][n] = v
                rd = 0.0
            else:
                rd = mem[addr]
            R = [rd] + R[:7]
            Xp = X; Pp = p
        base = (base - 1) & 0xFFFF
    return out
