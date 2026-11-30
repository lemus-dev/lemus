"""Full effect setup through the OS (E000:A4B3: compile, upload, then the balance/parameter passes)."""
from osrun import OsRunner


def program(os_image, block):
    """block: the program's effect block (types, balances, panpots, flags, 2 x 8 params).
    Returns the 128 words the OS leaves in the MDE (last write per address)."""
    r = OsRunner(os_image)
    r.wr(0xA000, bytes(block) + bytes(32 - len(block)))
    r.wr(0xC97D, (0xA000).to_bytes(2, 'little'))
    r.wr(0xC9AE, b'\x0f')
    r.call_near(0xE000, 0xA4B3, limit=20_000_000)
    words, cur = {}, {}
    for port, v in r.outs:
        if 0x500 <= port <= 0x50A and port % 2 == 0:
            cur[port] = v
        elif port == 0x50C:
            words[v] = bytes(cur[0x500 + 2 * i] for i in range(6))
    return [words[a] for a in range(128)]


def block(t1, t2, p1=(0,) * 8, p2=(0,) * 8, bal1=100, bal2=100, pan3=0, pan4=0, flags=0x05):
    """flags: bit 0 effect 1 on, bit 2 effect 2 on, bit 4 serial (as read by F2C3:003A/020E/0257)."""
    return [t1, t2, bal1, bal1, bal2, bal2, pan3, pan4, flags] + list(p1) + list(p2)
