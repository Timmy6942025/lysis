#!/usr/bin/env python3
"""Report the import table of a PE32+ image against the lysis.win32 export registry."""
import re
import struct
import sys
from pathlib import Path

ROOT = Path(__file__).resolve().parents[2]


def imports(b):
    pe = struct.unpack_from("<I", b, 0x3C)[0]
    opt = pe + 24
    imp_rva, imp_sz = struct.unpack_from("<II", b, opt + 112 + 8)
    nsec = struct.unpack_from("<H", b, pe + 6)[0]
    opt_sz = struct.unpack_from("<H", b, pe + 20)[0]
    sec = opt + opt_sz
    secs = []
    for i in range(nsec):
        off = sec + i * 40
        vs, va, rs, ro = struct.unpack_from("<IIII", b, off + 8)
        secs.append((va, max(vs, rs), ro))

    def rva_to_off(rva):
        for va, sz, ro in secs:
            if va <= rva < va + sz:
                return ro + (rva - va)
        return None

    out = []
    off = rva_to_off(imp_rva)
    if imp_rva == 0 or off is None:
        return out
    while True:
        oft, ts, fwd, nrva, ft = struct.unpack_from("<IIIII", b, off)
        if nrva == 0 and ft == 0:
            break
        no = rva_to_off(nrva)
        dll = b[no:b.index(b"\0", no)].decode()
        t = rva_to_off(oft if oft else ft)
        while True:
            v = struct.unpack_from("<Q", b, t)[0]
            if v == 0:
                break
            if v >> 63:
                out.append((dll, f"#{v & 0xffff}"))
            else:
                ho = rva_to_off(v & 0x7FFFFFFF)
                out.append((dll, b[ho + 2:b.index(b"\0", ho + 2)].decode()))
            t += 8
        off += 20
    return out


def main():
    reg = (ROOT / "src" / "win32" / "registry.blood").read_text()
    known = set(re.findall(r'^    "([^"]+)"$', reg, re.M))
    for path in sys.argv[1:]:
        b = Path(path).read_bytes()
        imp = imports(b)
        miss = [(d, n) for d, n in imp if n not in known]
        print(f"{path}: total={len(imp)} missing={len(miss)}")
        by = {}
        for d, n in miss:
            by.setdefault(d, []).append(n)
        for d, ns in sorted(by.items(), key=lambda kv: -len(kv[1])):
            print(f"  {d}: {len(ns)} -> {', '.join(ns[:12])}{' ...' if len(ns) > 12 else ''}")


if __name__ == "__main__":
    main()
