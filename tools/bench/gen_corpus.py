#!/usr/bin/env python3
"""Generate the deterministic x86-64 basic-block corpus for the lysis emit benchmark.

Output format (`bench/corpus/blocks.bin`):
    u32 LE count
    count * (u32 LE block_len, block_len bytes)
Every block starts at RIP 0x1000, ends in a terminator (ret/jmp/jcc/...), and only
uses the Tier-0 integer/control-flow subset so decode+translate can emit it end to end.

Usage: gen_corpus.py [--blocks N] [--seed S] [--out PATH] [--manifest PATH]
"""
import argparse
import json
import os
import random
import struct

BASE_RIP = 0x1000
REGS32 = list(range(8))
ALU_RR = {"add": 0x01, "sub": 0x29, "and": 0x21, "or": 0x09, "xor": 0x31, "cmp": 0x39}
ALU_RR_SWAP = {"add": 0x03, "sub": 0x2B, "and": 0x23, "or": 0x0B, "xor": 0x33, "cmp": 0x3B}
ALU_IMM8 = {"add": 0, "or": 1, "and": 4, "sub": 5, "xor": 6, "cmp": 7}
ALU_IMM32 = {"add": 0, "or": 1, "and": 4, "sub": 5, "xor": 6, "cmp": 7}
JCC = ["jo", "jno", "jb", "jae", "je", "jne", "jbe", "ja", "js", "jns", "jl", "jge", "jle", "jg"]
JCC_CODE = {n: i for i, n in enumerate(["jo", "jno", "jb", "jae", "je", "jne", "jbe", "ja",
                                        "js", "jns", "jp", "jnp", "jl", "jge", "jle", "jg"])}


class Asm:
    def __init__(self):
        self.b = bytearray()

    def mov_i32(self, r, imm):
        self.b += bytes([0xB8 + (r & 7)]) + struct.pack("<i", imm)

    def mov_rr(self, dst, src, swap=False):
        op = 0x8B if swap else 0x89
        self.b += bytes([op, 0xC0 | ((src & 7) << 3) | (dst & 7)])

    def alu_rr(self, op, dst, src, swap=False):
        code = ALU_RR_SWAP if swap else ALU_RR
        self.b += bytes([code[op], 0xC0 | ((src & 7) << 3) | (dst & 7)])

    def alu_i8(self, op, r, imm8):
        self.b += bytes([0x83, 0xC0 | (ALU_IMM8[op] << 3) | (r & 7), imm8 & 0xFF])

    def alu_i32(self, op, r, imm32):
        self.b += bytes([0x81, 0xC0 | (ALU_IMM32[op] << 3) | (r & 7)]) + struct.pack("<i", imm32)

    def test_rr(self, a, b):
        self.b += bytes([0x85, 0xC0 | ((b & 7) << 3) | (a & 7)])

    def movzx_r8(self, dst, src):
        self.b += bytes([0x0F, 0xB6, 0xC0 | ((dst & 7) << 3) | (src & 7)])

    def movsx_r8(self, dst, src):
        self.b += bytes([0x0F, 0xBE, 0xC0 | ((dst & 7) << 3) | (src & 7)])

    # memory forms: base rbx (3), or [rbx + rcx*4 + disp]
    def mov_load(self, dst, base, disp):
        self.b += bytes([0x8B, 0x40 | ((dst & 7) << 3) | (base & 7)])
        if (base & 7) == 4:  # rsp needs SIB
            self.b += bytes([0x24])
        if disp != 0 or (base & 7) == 5:
            self.b += struct.pack("<b", disp)

    def mov_load_disp32(self, dst, base, disp32):
        self.b += bytes([0x8B, 0x80 | ((dst & 7) << 3) | (base & 7)])
        self.b += struct.pack("<i", disp32)

    def mov_load_sib(self, dst, base, index, scale, disp):
        ss = {1: 0, 2: 1, 4: 2, 8: 3}[scale]
        self.b += bytes([0x8B, 0x04 | ((dst & 7) << 3), (ss << 6) | ((index & 7) << 3) | (base & 7)])
        self.b += struct.pack("<b", disp)

    def mov_store(self, src, base, disp):
        self.b += bytes([0x89, 0x40 | ((src & 7) << 3) | (base & 7)])
        if (base & 7) == 4:
            self.b += bytes([0x24])
        if disp != 0 or (base & 7) == 5:
            self.b += struct.pack("<b", disp)

    def alu_mem(self, op, src, base):
        # op [base], src  (01/09/21/29/31/39)
        self.b += bytes([ALU_RR[op], 0x00 | ((src & 7) << 3) | (base & 7)])

    def shl_i8(self, r, imm8):
        self.b += bytes([0xC1, 0xC0 | (4 << 3) | (r & 7), imm8 & 0xFF])

    def shr_i8(self, r, imm8):
        self.b += bytes([0xC1, 0xC0 | (5 << 3) | (r & 7), imm8 & 0xFF])

    def sar_i8(self, r, imm8):
        self.b += bytes([0xC1, 0xC0 | (7 << 3) | (r & 7), imm8 & 0xFF])

    def jcc8(self, cc, rel8):
        self.b += bytes([0x70 + JCC_CODE[cc], rel8 & 0xFF])

    def jcc32(self, cc, rel32):
        self.b += bytes([0x0F, 0x80 + JCC_CODE[cc]]) + struct.pack("<i", rel32)

    def jmp8(self, rel8):
        self.b += bytes([0xEB, rel8 & 0xFF])

    def jmp32(self, rel32):
        self.b += bytes([0xE9]) + struct.pack("<i", rel32)

    def call32(self, rel32):
        self.b += bytes([0xE8]) + struct.pack("<i", rel32)

    def ret(self):
        self.b += bytes([0xC3])

    def nop(self):
        self.b += bytes([0x90])

    def len(self):
        return len(self.b)


def rand_alu(rng, a, depth=0):
    op = rng.choice(list(ALU_RR))
    k = rng.randrange(6)
    if k == 0:
        a.mov_i32(rng.randrange(8), rng.randrange(-2**31, 2**31 - 1))
    elif k == 1:
        r = rng.randrange(8)
        a.alu_i8(op, r, rng.randrange(-128, 128))
    elif k == 2:
        r = rng.randrange(8)
        a.alu_i32(op, r, rng.randrange(-2**31, 2**31 - 1))
    elif k == 3:
        a.alu_rr(op, rng.randrange(8), rng.randrange(8), swap=rng.random() < 0.3)
    elif k == 4:
        a.mov_rr(rng.randrange(8), rng.randrange(8), swap=rng.random() < 0.5)
    else:
        a.test_rr(rng.randrange(8), rng.randrange(8))


def rand_mem(rng, a):
    k = rng.randrange(6)
    if k == 0:
        a.mov_load(rng.randrange(8), 3, rng.randrange(-120, 120))
    elif k == 1:
        a.mov_load_disp32(rng.randrange(8), 3, rng.randrange(-100000, 100000))
    elif k == 2:
        a.alu_i8(rng.choice(["add", "sub"]), rng.randrange(8), rng.randrange(-128, 128))
    elif k == 3:
        a.mov_store(rng.randrange(8), 3, rng.randrange(-120, 120))
    elif k == 4:
        a.alu_mem(rng.choice(list(ALU_RR)), rng.randrange(8), 3)
    else:
        a.movzx_r8(rng.randrange(8), rng.randrange(8))
        a.movsx_r8(rng.randrange(8), rng.randrange(8))


def gen_block(rng, i):
    a = Asm()
    kind = i % 7
    n = rng.randrange(2, 7)
    for _ in range(n):
        if rng.random() < 0.25:
            rand_mem(rng, a)
        else:
            rand_alu(rng, a)
    if kind == 0:  # ret
        a.ret()
    elif kind == 1:  # jmp forward over dead bytes, then ret
        a.jmp8(3)
        a.mov_i32(0, 0xDEAD)
        a.ret()
    elif kind == 2:  # jcc rel8 over a mov, fallthrough ret
        a.jcc8(rng.choice(JCC), 5)
        a.mov_i32(rng.randrange(8), rng.randrange(256))
        a.ret()
    elif kind == 3:  # jcc rel32 forward, fallthrough ret
        a.jcc32(rng.choice(JCC), 5)
        a.mov_i32(rng.randrange(8), rng.randrange(256))
        a.ret()
    elif kind == 4:  # call rel32 to a tiny sub, then ret
        a.call32(2)
        a.ret()
        a.shl_i8(0, 1)
        a.ret()
    elif kind == 5:  # compare + conditional branch
        a.alu_i8("cmp", rng.randrange(8), rng.randrange(-128, 128))
        a.test_rr(rng.randrange(8), rng.randrange(8))
        a.jcc8(rng.choice(JCC), 1)
        a.nop()
        a.ret()
    else:  # jmp rel32 backward to block start-ish, then ret (single-block loop shape)
        a.jmp32(-3)
        a.ret()
    return bytes(a.b)


def main():
    ap = argparse.ArgumentParser()
    ap.add_argument("--blocks", type=int, default=4096)
    ap.add_argument("--seed", type=int, default=0x175E5)
    ap.add_argument("--out", default="bench/corpus/blocks.bin")
    ap.add_argument("--manifest", default="bench/corpus/manifest.json")
    args = ap.parse_args()

    rng = random.Random(args.seed)
    blocks = []
    for i in range(args.blocks):
        blk = gen_block(rng, i)
        if len(blk) == 0 or len(blk) > 400:
            continue
        blocks.append(blk)

    os.makedirs(os.path.dirname(args.out), exist_ok=True)
    with open(args.out, "wb") as f:
        f.write(struct.pack("<I", len(blocks)))
        for b in blocks:
            f.write(struct.pack("<I", len(b)))
            f.write(b)
    total_bytes = sum(len(b) for b in blocks)
    manifest = {
        "seed": args.seed,
        "blocks": len(blocks),
        "x86_bytes": total_bytes,
        "avg_block_bytes": round(total_bytes / max(1, len(blocks)), 2),
        "format": "u32 count; count * (u32 len, bytes); rip=0x1000",
        "file": os.path.basename(args.out),
        "sha256": __import__("hashlib").sha256(open(args.out, "rb").read()).hexdigest(),
    }
    with open(args.manifest, "w") as f:
        json.dump(manifest, f, indent=2, sort_keys=True)
        f.write("\n")
    print(json.dumps(manifest, sort_keys=True))


if __name__ == "__main__":
    main()
