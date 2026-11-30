"""MDE interpreter v7 = v6's decoded core (operand/address/coefficient from word k; op, write flag, F8
from word k+1; MR = previous read; write stores ACC before the op; op bit0 = ACC*c + X; F8 = T<-ACC)
plus hypotheses for the special fields (G, H, b10, S3)."""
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


def run(prog, cfg, buses, nsamp, words=range(128), watch=(), clip=1e4, trace=None):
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
    hold, b10m, s3m = cfg['hold'], cfg['b10'], cfg['s3']
    out = {k: [0.0] * nsamp for k in watch}
    acc = 0.0; T = 0.0; MR = 0.0
    for n in range(nsamp):
        bus = buses(n)
        for t in range(nw):
            A, c, src, op, isw, F8, G, H, b10 = seq[t]
            if b10:
                c = {'c': c, '0': 0.0, '1': 1.0, 'm1': -1.0}[b10m]
            if src >= 4:
                X = bus[src - 4]
            elif src == 0:
                X = MR
            elif src == 1:
                X = T
            elif src == 3:
                X = {'0': 0.0, 'T': T, 'MR': MR, 'ACC': acc}[s3m]
            else:
                X = 0.0
            prev = acc
            if F8:
                T = prev
            if op & 1:
                acc = prev * c + X
            else:
                acc = (prev + X * c) if (op & 2) else X * c
            if acc > clip: acc = clip
            elif acc < -clip: acc = -clip
            addr = (A + base) & 0xFFFF
            if isw:
                mem[addr] = prev
                if A in out: out[A][n] = prev
            else:
                keep = (hold == 'G' and G) or (hold == 'H' and H) or (hold == 'GH' and (G or H)) or (hold == 'b10' and b10)
                if not keep:
                    MR = mem[addr]
            if trace is not None and n in trace[0]:
                trace[1].append((n, words[t], X, c, op, prev, acc, isw, MR, T))
        base = (base - 1) & 0xFFFF
    return out
