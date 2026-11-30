"""MDE interpreter v4: same-word operand/coefficient; options for op bits, F8, write-clear, latencies."""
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
    seq = [W[w] for w in words]
    isw = [W[(w + 1) % 128][4] == 1 for w in words]
    nw = len(seq)
    mem = [0.0] * 65536
    base = 0
    Lr, wo, wclr = cfg['Lr'], cfg['w'], cfg['wclr']
    base0, base2 = cfg['op0'], cfg['op2']
    b0, f8, s1m, s2m = cfg['bit0'], cfg['f8'], cfg['s1'], cfg['s2']
    out = {k: [0.0] * nsamp for k in watch}
    acc = 0.0; T = 0.0; Xp = 0.0; IN = 0.0
    R = [0.0] * 4
    for n in range(nsamp):
        bus = buses(n)
        for t in range(nw):
            A, c, src, op, _, F8 = seq[t]
            MR = R[Lr - 1]
            if src >= 4:
                X = bus[src - 4]; IN = X
            elif src == 0:
                X = MR
            elif src == 1:
                X = acc if s1m == 'ACC' else T if s1m == 'T' else Xp
            elif src == 2:
                X = R[Lr] if s2m == 'MRp' else IN if s2m == 'IN' else T if s2m == 'T' else Xp
            else:
                X = 0.0
            if F8 and f8 == 'XT':
                X = T
            prev = acc
            mode = base2 if op & 2 else base0
            p = X * c
            if mode == 'load':
                acc = p
            elif mode == 'mac':
                acc = acc + p
            if op & 1:
                if b0 == 'addXp': acc += Xp
                elif b0 == 'sofXp': acc = (prev if op & 2 else 0.0) + prev * c + Xp if False else prev * c + Xp + (prev if (op & 2) else 0.0)
                elif b0 == 'addIN': acc += IN
                elif b0 == 'Tb': T = prev
                elif b0 == 'Ta': T = acc
                elif b0 == 'addT': acc += T
            if F8:
                if f8 == 'Tb': T = prev
                elif f8 == 'Ta': T = acc
                elif f8 == 'addT': acc += T
                elif f8 == 'addXp': acc += Xp
            if acc > clip: acc = clip
            elif acc < -clip: acc = -clip
            addr = (A + base) & 0xFFFF
            if isw[t]:
                v = acc if wo == 0 else prev
                mem[addr] = v
                if A in out: out[A][n] = v
                if wclr: acc = 0.0
                rd = 0.0
            else:
                rd = mem[addr]
            R = [rd] + R[:3]
            Xp = X
        base = (base - 1) & 0xFFFF
    return out
