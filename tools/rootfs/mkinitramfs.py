#!/usr/bin/env python3
"""mkinitramfs.py OUT.cpio.gz name:mode:path ... — newc cpio with parent directories, gzip."""
import gzip, os, sys, struct

def add(entries, name, mode, data=b"", nlink=1):
    nb = name.encode() + b"\0"
    hdr = b"070701" + b"".join(("%08x" % v).encode() for v in [1, mode, 0, 0, nlink, 0, len(data), 0, 0, 0, 0, len(nb), 0])
    blob = hdr + nb
    blob += b"\0" * ((4 - len(blob) % 4) % 4)
    blob += data
    blob += b"\0" * ((4 - len(data) % 4) % 4)
    entries.append(blob)

def main():
    out = sys.argv[1]
    entries = []
    seen = set()
    for spec in sys.argv[2:]:
        name, mode, path = spec.split(":", 2)
        parts = name.split("/")[:-1]
        cur = ""
        for p in parts:
            cur = f"{cur}/{p}" if cur else p
            if cur not in seen:
                seen.add(cur)
                add(entries, cur, 0o040755, b"", 2)
        with open(path, "rb") as f:
            data = f.read()
        add(entries, name, int(mode, 8), data)
    add(entries, "TRAILER!!!", 0)
    with gzip.open(out, "wb", compresslevel=6) as g:
        g.write(b"".join(entries))

if __name__ == "__main__":
    main()
