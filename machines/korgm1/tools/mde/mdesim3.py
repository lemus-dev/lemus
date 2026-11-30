"""MDE interpreter v3: same-word operand/coefficient (as the OS's balance patching implies),
with a latch register T and hypotheses for op bit 0 and the F8 flag."""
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
    Lr, wo = cfg['Lr'], cfg['w']
    s1m, s2m = cfg['s1'], cfg['s2']
    b0, f8 = cfg['bit0'], cfg['f8']
    out = {k: [0.0] * nsamp for k in watch}
    acc = 0.0
    T = 0.0
    IN = 0.0
    hacc = [0.0] * 4
    R = [0.0] * 4
    for n in range(nsamp):
        bus = buses(n)
        for t in range(nw):
            A, c, src, op, _, F8 = seq[t]
            MR = R[Lr - 1]
            if src >= 4:
                X = bus[src - 4]
                IN = X
            elif src == 0:
                X = MR
            elif src == 1:
                X = acc if s1m == 'ACC' else T
            elif src == 2:
                X = R[Lr] if s2m == 'MRp' else IN if s2m == 'IN' else T
            else:
                X = 0.0
            if F8 and f8 == 'XT':
                X = T
            prev = acc
            if F8 and f8 == 'Tb':
                T = acc
            if op & 1:
                if b0 == 'Tb':
                    T = acc
            p = X * c
            if op & 1 and b0 == 'sof':
                acc = acc * c + X if not (op & 2) else acc + acc * c + X
            else:
                acc = (acc + p) if (op & 2) else p
                if op & 1:
                    if b0 == 'addT':
                        acc += T
                    elif b0 == 'addMR':
                        acc += MR
            if op & 1 and b0 == 'Ta':
                T = acc
            if F8 and f8 == 'Ta':
                T = acc
            if F8 and f8 == 'addT':
                acc += T
            if acc > clip: acc = clip
            elif acc < -clip: acc = -clip
            hacc = [acc, prev] + hacc[1:3]
            addr = (A + base) & 0xFFFF
            if isw[t]:
                v = hacc[0] if wo == 0 else hacc[1] if wo == -1 else hacc[0]
                mem[addr] = v
                if A in out: out[A][n] = v
                rd = 0.0
            else:
                rd = mem[addr]
            R = [rd] + R[:3]
        base = (base - 1) & 0xFFFF
    return out
