"""Måler en PIC32MZ-bootloader-hex: bytes pr. område og config-ordene.

Brug: python -I hexmap.py <hex> [<reference-hex>]
Med en reference sammenlignes config-området byte for byte.
"""
import sys

REGIONS = [
    ("boot-vektorer  1FC00000-1FC00FFF", 0x1FC00000, 0x1FC01000),
    ("nedre kode     1FC01000-1FC0FEFF", 0x1FC01000, 0x1FC0FF00),
    ("nedre config   1FC0FF00-1FC0FFFF", 0x1FC0FF00, 0x1FC10000),
    ("mellem         1FC10000-1FC1FFFF", 0x1FC10000, 0x1FC20000),
    ("oevre kode     1FC20000-1FC2FEFF", 0x1FC20000, 0x1FC2FF00),
    ("oevre config   1FC2FF00-1FC2FFFF", 0x1FC2FF00, 0x1FC30000),
]


def load(path):
    mem = {}
    base = 0
    with open(path) as f:
        for line in f:
            line = line.strip()
            if not line.startswith(":"):
                continue
            raw = bytes.fromhex(line[1:])
            n, addr, typ = raw[0], (raw[1] << 8) | raw[2], raw[3]
            data = raw[4:4 + n]
            if typ == 0:
                for i, b in enumerate(data):
                    mem[(base + addr + i) & 0x1FFFFFFF] = b
            elif typ == 4:
                base = ((data[0] << 8) | data[1]) << 16
            elif typ == 2:
                base = ((data[0] << 8) | data[1]) << 4
    return mem


def report(path):
    mem = load(path)
    print(path)
    seen = 0
    for name, lo, hi in REGIONS:
        addrs = [a for a in mem if lo <= a < hi]
        seen += len(addrs)
        if addrs:
            print(f"  {name}: {len(addrs):6d} B  ({min(addrs):08X}-{max(addrs):08X})")
        else:
            print(f"  {name}:      0 B")
    print(f"  andet: {len(mem) - seen} B")
    lo_code = sum(1 for a in mem if 0x1FC01000 <= a < 0x1FC0FF00)
    hi_code = sum(1 for a in mem if 0x1FC20000 <= a < 0x1FC2FF00)
    total = lo_code + hi_code
    print(f"  kode i alt (nedre+oevre): {total} B, mod et panel (61184): {61184 - total:+d} B")
    return mem


def config(mem):
    return {a: b for a, b in mem.items() if 0x1FC0FF00 <= a < 0x1FC10000}


def main():
    mem = report(sys.argv[1])
    cfg = config(mem)
    words = sorted({a & ~3 for a in cfg})
    print("  config-ord:")
    for w in words:
        val = sum(cfg.get(w + i, 0xFF) << (8 * i) for i in range(4))
        print(f"    {w:08X}: {val:08X}")
    if len(sys.argv) > 2:
        ref = config(report(sys.argv[2]))
        diff = sorted(a for a in set(cfg) | set(ref) if cfg.get(a) != ref.get(a))
        if diff:
            print(f"CONFIG AFVIGER i {len(diff)} byte:")
            for a in diff[:32]:
                print(f"  {a:08X}: {cfg.get(a)} mod {ref.get(a)}")
            sys.exit(1)
        print(f"CONFIG ENS: {len(cfg)} byte, byte for byte")


main()
