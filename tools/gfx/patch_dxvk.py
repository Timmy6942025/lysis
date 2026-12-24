#!/usr/bin/env python3
"""Patch stock DXVK 2.5.3 d3d11.dll so it reports D3D_FEATURE_LEVEL_11_1.

Usage: patch_dxvk.py <stock d3d11.dll> <out.dll>

DXVK's GetMaxFeatureLevel() probes MoltenVK for level 12_1/12_0/11_1/11_0 features and,
because MoltenVK does not expose all of 11_1's set, returns D3D_FEATURE_LEVEL_11_0. The
sample asks for 11_0 or 11_1 and accepts 11_0, but DXVK separately claims to support 11_1
in a few places; forcing the probe to return 11_1 (0xB100) makes the device request match
what the lysis Vulkan shim can satisfy. Patch: at RVA 0x182a0 write
`mov eax, 0xB100; ret` (B8 00 B1 00 00 C3).
"""
import struct
import sys

RVA = 0x182A0
PATCH = bytes([0xB8, 0x00, 0xB1, 0x00, 0x00, 0xC3])


def rva_to_off(data, rva):
    pe = struct.unpack_from("<I", data, 0x3C)[0]
    opt = pe + 24
    nsec = struct.unpack_from("<H", data, pe + 6)[0]
    opt_sz = struct.unpack_from("<H", data, pe + 20)[0]
    sec = opt + opt_sz
    for i in range(nsec):
        off = sec + i * 40
        vs, va, rs, ro = struct.unpack_from("<IIII", data, off + 8)
        if va <= rva < va + max(vs, rs):
            return ro + (rva - va)
    raise SystemExit(f"RVA {rva:#x} not in any section")


def main():
    if len(sys.argv) != 3:
        raise SystemExit(__doc__)
    src = open(sys.argv[1], "rb").read()
    off = rva_to_off(src, RVA)
    out = bytearray(src)
    out[off:off + len(PATCH)] = PATCH
    open(sys.argv[2], "wb").write(out)
    print(f"patched {sys.argv[2]} at RVA {RVA:#x} (file offset {off:#x})")


if __name__ == "__main__":
    main()
