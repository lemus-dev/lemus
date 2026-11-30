"""MDE interpreter v5: operand/address/coefficient from word k; op and write flag from word k+1."""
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


def run(prog, cfg, buses, nsamp, words=range(128), watch=(), clip=1e4, trace=None):
    W = decode(prog)
    words = list(words)
    seq = []
    for w in words:
        A, c, src, _, _, F8 = W[w]
        _, _, _, op, P, F8n = W[(w + 1) % 128]
        seq.append((A, c, src, op, P == 1, F8 if cfg.get('f8own', 1) else F8n))
    nw = len(seq)
    mem = [0.0] * 65536
    base = 0
    Lr, wo = cfg['Lr'], cfg['w']
    b0, f8, s1m, s2m = cfg['bit0'], cfg['f8'], cfg['s1'], cfg['s2']
    out = {k: [0.0] * nsamp for k in watch}
    acc = 0.0; T = 0.0; IN = 0.0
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
                X = acc if s1m == 'ACC' else T
            elif src == 2:
                X = R[Lr] if s2m == 'MRp' else IN if s2m == 'IN' else T if s2m == 'T' else R[Lr + 1]
            else:
                X = 0.0
            prev = acc
            if op & 1:
                if b0 == 'byp': p = X
                elif b0 == 'onepc': p = X * (1.0 + c)
                elif b0 == 'sof': p = prev * c + X
                elif b0 == 'Tlatch':
                    T = prev; p = X * c
                elif b0 == 'TlatchA':
                    p = X * c
                else: p = X * c
            else:
                p = X * c
            acc = (prev + p) if (op & 2) else p
            if op & 1 and b0 == 'sof' and (op & 2):
                acc = prev * c + X   # sof replaces acc regardless
            if op & 1 and b0 == 'TlatchA':
                T = acc
            if F8:
                if f8 == 'Tb': T = prev
                elif f8 == 'Ta': T = acc
                elif f8 == 'addT': acc += T
                elif f8 == 'abs': acc = abs(acc)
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
            if trace is not None and n < trace[0]:
                trace[1].append((n, words[t], X, c, op, prev, acc, isw, rd))
            R = [rd] + R[:7]
        base = (base - 1) & 0xFFFF
    return out
