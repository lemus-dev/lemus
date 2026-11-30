"""MDE interpreter with pipeline offsets as parameters (hypothesis search)."""
from fields import fields


def decode(prog):
    out = []
    for b in prog:
        f = fields(b)
        c = f['C'] / 512.0
        if f['S']:
            c = -c
        out.append((f['A'], c, f['src'], f['op'], f['P']))
    return out


def run(prog, cfg, buses, nsamp, words=range(128), watch=()):
    W = decode(prog)
    words = list(words)
    nw = len(words)
    seq = [W[w] for w in words]
    isw = [W[(w + 1) % 128][4] == 1 for w in words]
    mem = [0.0] * 65536
    base = 0
    Lr, e, wo = cfg['Lr'], cfg['e'], cfg['w']
    srcm = cfg['src']
    opm = cfg['op']
    out = {k: [0.0] * nsamp for k in watch}
    acc = 0.0
    hacc = [0.0] * 4          # acc after slot t, t-1, t-2, t-3
    R = [0.0] * 4             # data read at slot t-1, t-2, ...
    Xh = [0.0] * 3            # X selected at slot t, t-1
    pend = []                 # (slot due, addr, A) writes waiting for future acc (wo < 0)
    for n in range(nsamp):
        bus = buses(n)
        for t in range(nw):
            A, _, src, _, _ = seq[t]
            # X select at this slot
            if src >= 4:
                X = bus[src - 4]
            else:
                m = srcm[src]
                X = R[Lr - 1] if m == 'MR' else acc if m == 'ACC' else R[Lr] if m == 'MRp' else 0.0
            Xh = [X] + Xh[:2]
            # execute: coefficient/op from this word, X from e slots earlier
            _, c, _, op, _ = seq[t]
            Xe = Xh[e]
            mode = opm[op]
            if mode == 'load':
                acc = Xe * c
            elif mode == 'mac':
                acc += Xe * c
            elif mode == 'sof':
                acc = acc * c + Xe
            elif mode == 'scale':
                acc = acc * c
            if acc > 1e4: acc = 1e4
            elif acc < -1e4: acc = -1e4
            hacc = [acc] + hacc[:3]
            addr = (A + base) & 0xFFFF
            if isw[t]:
                if wo >= 0:
                    v = hacc[wo]
                    mem[addr] = v
                    if A in out: out[A][n] = v
                else:
                    pend.append((-wo, addr, A, n))
                rd = 0.0
            else:
                rd = mem[addr]
            R = [rd] + R[:3]
            if pend:
                keep = []
                for k, a, AA, nn in pend:
                    if k == 0:
                        mem[a] = acc
                        if AA in out: out[AA][nn] = acc
                    else:
                        keep.append((k - 1, a, AA, nn))
                pend = keep
        base = (base - 1) & 0xFFFF
    return out
