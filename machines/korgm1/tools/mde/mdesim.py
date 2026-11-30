"""A configurable MDE interpreter, for testing hypotheses about the instruction set.

Fixed (from the OS): word = A (16-bit delay-RAM offset) | coefficient (9-bit magnitude/512, bit 9 = minus)
| src (3 bits, 4..7 = buses A..D) | op (2 bits) | ... ; P in word n+1 makes word n's access a write;
the RAM pointer moves by one each sample so that offset k becomes k+1 a sample later.
Everything else is a hypothesis in `cfg`.
"""
from fields import fields


def decode(prog):
    out = []
    for b in prog:
        f = fields(b)
        c = f['C'] / 512.0
        if f['S']:
            c = -c
        out.append((f['A'], c, f['src'], f['op'], f['P'], f))
    return out


def run(prog, cfg, buses, nsamp, words=range(128), watch=(), sat=None):
    """buses(n) -> (a, b, c, d) inputs for sample n. Returns {offset: [value written each sample]}
    for the watched offsets."""
    W = decode(prog)
    words = list(words)
    mem = [0.0] * 65536
    base = 0
    Lr = cfg['Lr']
    out = {k: [0.0] * nsamp for k in watch}
    acc = 0.0
    T = 0.0
    hist_acc = [0.0, 0.0, 0.0]   # acc after word n, n-1, n-2
    reads = [0.0] * 4            # data read by word n-1, n-2, ...
    pending_write = None
    for n in range(nsamp):
        bus = buses(n)
        for i, wi in enumerate(words):
            A, c, src, op, _, f = W[wi]
            nxt = W[(wi + 1) % 128]
            is_write = nxt[4] == 1
            # operands
            MR = reads[Lr - 1]
            MRp = reads[Lr]
            if src >= 4:
                X = bus[src - 4]
            else:
                X = {'MR': MR, 'ACC': acc, 'T': T, 'MRp': MRp, 'Z': 0.0}[cfg['src'][src]]
            prod = X * c
            acc_before = acc
            mode = cfg['op'][op]
            if mode == 'load':
                acc = prod
            elif mode == 'mac':
                acc = acc + prod
            elif mode == 'mac_T':        # latch acc in T, then accumulate
                T = acc
                acc = acc + prod
            elif mode == 'load_T':       # latch acc in T, then load
                T = acc
                acc = prod
            elif mode == 'mac_T_after':
                acc = acc + prod
                T = acc
            elif mode == 'load_T_after':
                acc = prod
                T = acc
            elif mode == 'sof':          # acc * c + X
                acc = acc * c + X
            if sat is not None:
                acc = max(-sat, min(sat, acc))
            hist_acc = [acc] + hist_acc[:2]
            # memory
            addr = (A + base) & 0xFFFF
            if is_write:
                wd = {'after': hist_acc[0], 'before': acc_before}[cfg['wd']]
                mem[addr] = wd
                if A in out:
                    out[A][n] = wd
                rd = 0.0
            else:
                rd = mem[addr]
            reads = [rd] + reads[:3]
        base = (base - 1) & 0xFFFF
    return out
