#!/usr/bin/env python3
"""mkcpio.py OUT.cpio.gz [name:mode:path ...] -> newc cpio (gzip compressed)."""
import gzip, os, sys, struct

def add(entries, name, mode, data):
    name_b = name.encode() + b"\0"
    hdr = b"070701" + b"".join(
        ("%08x" % v).encode() for v in [
            1, mode, 0, 0, 1, 0, len(data), 0, 0, 0, 0, len(name_b), 0
        ]
    )
    blob = hdr + name_b
    blob += b"\0" * ((4 - len(blob) % 4) % 4)
    blob += data
    blob += b"\0" * ((4 - len(data) % 4) % 4)
    entries.append(blob)

def main():
    out = sys.argv[1]
    entries = []
    for spec in sys.argv[2:]:
        name, mode, path = spec.split(":", 2)
        with open(path, "rb") as f:
            data = f.read()
        add(entries, name, int(mode, 8), data)
    add(entries, "TRAILER!!!", 0, b"")
    with gzip.open(out, "wb", compresslevel=6) as g:
        g.write(b"".join(entries))

if __name__ == "__main__":
    main()
