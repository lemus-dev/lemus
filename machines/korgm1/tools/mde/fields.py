"""Split an MDE word (6 bytes in port order 0x500..0x50A) into the fields found so far."""


def fields(b):
    W0 = b[0] | b[1] << 8
    W1 = b[2] | b[3] << 8
    return dict(
        A=W0,                       # delay-RAM offset (relative to the running pointer)
        C=W1 & 0x1FF,               # coefficient magnitude, /512
        S=(W1 >> 9) & 1,            # coefficient sign: 1 = minus (OS F2C3:058A: v*511/100, negative -> |v| | 0x200)
        b10=(W1 >> 10) & 1,
        src=(W1 >> 11) & 7,         # 4..7 = buses A..D (the OS's routing code)
        op=(W1 >> 14) & 3,
        Q=b[4] & 3,                 # = ((address + 2) >> 5) & 3 in the templates
        b4_2=(b[4] >> 2) & 1,
        F8=(b[4] >> 3) & 1,
        G=(b[4] >> 4) & 7,
        b4_7=b[4] >> 7,
        H=b[5] & 0x1F,
        b5_5=(b[5] >> 5) & 1,
        P=(b[5] >> 6) & 1,
        b5_7=b[5] >> 7,
    )


def fmt(b):
    f = fields(b)
    coef = ('-' if f['S'] else '+') + f"{f['C']:03x}"
    extra = ' '.join(f"{k}={f[k]:x}" for k in ('b10', 'F8', 'G', 'H', 'P', 'b4_2', 'b4_7', 'b5_5', 'b5_7') if f[k])
    return f"A={f['A']:04x} op={f['op']} src={f['src']} c={coef} Q={f['Q']} {extra}"
