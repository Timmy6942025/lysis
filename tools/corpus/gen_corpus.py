#!/usr/bin/env python3
"""gen_corpus.py — generate the systematic x86-64 differential test kernels.

Writes gen_*.c into tests/differential/kernels/ (run from anywhere):
  gen_alu_flags.c   add/sub/and/or/xor/cmp on 8/16/32/64-bit, result + EFLAGS
  gen_unary_flags.c inc/dec/neg/not on 8/16/32/64-bit, result + EFLAGS
  gen_shift_rot.c   shl/shr/sar/rol/ror/rcl/rcr, counts 0..65
  gen_muldiv.c      mul/imul/div/idiv for 8/16/32/64-bit
  gen_jcc.c         all 16 Jcc conditions x 16 flag patterns
  gen_setcc.c       all 16 SETcc conditions x 16 flag patterns
  gen_cmov.c        all 16 CMOVcc conditions x 16 flag patterns
  gen_bt_bits.c     bt/bts/btr/btc, bsf/bsr, popcnt, lzcnt/tzcnt
  gen_sse_arith.c   SSE/SSE2 packed+scalar arithmetic sweeps
  gen_avx2.c        AVX2 integer ops (target avx2; Rosetta 2 runs them)

Each kernel prints deterministic hex lines and returns 0.
"""
import os

HERE = os.path.dirname(os.path.abspath(__file__))
OUT = os.path.normpath(os.path.join(HERE, "..", "..", "tests", "differential", "kernels"))
INC = '#include "../../../tools/cross/rt.h"\n'
FLAGS = "(fl & 0xcd5ULL)"  # CF PF AF ZF SF OF

KERNELS = {}

# ---------------------------------------------------------------- alu + flags
def gen_alu_flags():
    vals8 = ["0x00", "0x01", "0x7f", "0x80", "0xff", "0x55", "0xaa", "0x0f"]
    vals16 = ["0x0000", "0x0001", "0x7fff", "0x8000", "0xffff", "0x5555", "0xaaaa", "0x00ff"]
    vals32 = ["0x00000000u", "0x00000001u", "0x7fffffffu", "0x80000000u",
              "0xffffffffu", "0x55555555u", "0xaaaaaaaau", "0x0000ffffu"]
    vals64 = ["0ull", "1ull", "0x7fffffffffffffffull", "0x8000000000000000ull",
              "0xffffffffffffffffull", "0x5555555555555555ull",
              "0xaaaaaaaaaaaaaaaaull", "0x00000000ffffffffull"]
    ops = [("add", "add", "result"), ("sub", "sub", "result"), ("and", "and", "result"),
           ("or", "or", "result"), ("xor", "xor", "result"), ("cmp", "cmp", None)]
    L = [INC, "// gen_alu_flags: binary integer ALU ops, 8/16/32/64-bit result + EFLAGS.\n"]
    for w, T, suf, sfx in [(8, "u8", "b", "%b"), (16, "u16", "w", "%w"), (32, "u32", "l", "%k"), (64, "u64", "q", "%")]:
        for name, mnem, _ in ops:
            if name == "cmp":
                L.append(
                    f"static inline u64 cmp{w}({T} a, {T} b, u64 *r){{u64 fl; (void)r;\n"
                    f" __asm__ volatile(\"{mnem}{suf} {sfx}1, {sfx}0\\n pushfq\\n popq %2\" : \"+q\"(a), \"+q\"(b), \"=r\"(fl) :: \"cc\");\n"
                    f" return fl;}}\n")
            else:
                L.append(
                    f"static inline u64 {name}{w}({T} a, {T} b, u64 *r){{u64 fl;\n"
                    f" __asm__ volatile(\"{mnem}{suf} {sfx}1, {sfx}0\\n pushfq\\n popq %2\" : \"+q\"(a), \"+q\"(b), \"=r\"(fl) :: \"cc\");\n"
                    f" *r = a; return fl;}}\n")
    L.append("int rt_main(void){\n u64 h = 1469598103934665603ULL; u64 fl; u64 r;\n")
    for w, T, suf, vals in [(8, "u8", "8", vals8), (16, "u16", "16", vals16), (32, "u32", "32", vals32), (64, "u64", "64", vals64)]:
        vv = ", ".join(vals)
        L.append(f" {{ {T} v[] = {{{vv}}}; for(int i=0;i<8;i++) for(int j=0;j<8;j++) {{\n")
        for name, _, _ in ops:
            msk = "0xcd5ULL" if name in ("add", "sub", "cmp") else "0xcc5ULL"
            if name == "cmp":
                L.append(f"  fl = cmp{w}(v[i], v[j], &r); h = h*1000003ULL ^ (fl & {msk});\n")
            else:
                L.append(f"  fl = {name}{w}(v[i], v[j], &r); h = h*1000003ULL ^ ((u64)r) ^ ((fl & {msk}) << 8);\n")
        L.append(" } }\n")
    L.append(' rt_hex("gen_alu_flags", h); return 0; }\n')
    return "".join(L)


def gen_unary_flags():
    v8 = ["0x00", "0x01", "0x7f", "0x80", "0xff", "0x55"]
    v16 = ["0x0000", "0x0001", "0x7fff", "0x8000", "0xffff", "0x1234"]
    v32 = ["0x00000000u", "0x00000001u", "0x7fffffffu", "0x80000000u", "0xffffffffu", "0x12345678u"]
    v64 = ["0ull", "1ull", "0x7fffffffffffffffull", "0x8000000000000000ull", "0xffffffffffffffffull", "0x123456789abcdef0ull"]
    L = [INC, "// gen_unary_flags: inc/dec/neg/not 8/16/32/64-bit + EFLAGS.\n"]
    for w, T, suf, sfx in [(8, "u8", "b", "%b"), (16, "u16", "w", "%w"), (32, "u32", "l", "%k"), (64, "u64", "q", "%")]:
        for op in ["inc", "dec", "neg", "not"]:
            L.append(
                f"static inline u64 {op}{w}({T} a, u64 *r){{u64 fl;\n"
                f" __asm__ volatile(\"{op}{suf} {sfx}0\\n pushfq\\n popq %1\" : \"+q\"(a), \"=r\"(fl) :: \"cc\");\n"
                f" *r = a; return fl;}}\n")
    L.append("int rt_main(void){\n u64 h = 1469598103934665603ULL; u64 fl, r;\n")
    for w, T, suf, vals in [(8, "u8", "8", v8), (16, "u16", "16", v16), (32, "u32", "32", v32), (64, "u64", "64", v64)]:
        vv = ", ".join(vals)
        L.append(f" {{ {T} v[] = {{{vv}}}; for(int i=0;i<6;i++) {{\n")
        for op in ["inc", "dec", "neg", "not"]:
            msk = "0xcd5ULL" if op != "not" else "0ULL"
            L.append(f"  fl = {op}{w}(v[i], &r); h = h*1000003ULL ^ ((u64)r) ^ ((fl & {msk}) << 8);\n")
        L.append(" } }\n")
    L.append(' rt_hex("gen_unary_flags", h); return 0; }\n')
    return "".join(L)


def gen_shift_rot():
    L = [INC, "// gen_shift_rot: shl/shr/sar/rol/ror/rcl/rcr on 8/16/32/64-bit, count 0..65.\n"]
    L.append("#ifdef __x86_64__\n")
    regs = {8: "%%al", 16: "%%ax", 32: "%%eax", 64: "%%rax"}
    for w, T, suf in [(8, "u8", "b"), (16, "u16", "w"), (32, "u32", "l"), (64, "u64", "q")]:
        r = regs[w]
        L.append("")
        for op in ["shl", "shr", "sar", "rol", "ror"]:
            L.append(
                f"__attribute__((noinline)) static u64 {op}{w}({T} a, u8 c, u64 *r){{u64 fl;\n"
                f" __asm__ volatile(\"{op}{suf} %%cl, {r}\\n pushfq\\n popq %2\" : \"+a\"(a), \"+c\"(c), \"=r\"(fl) :: \"cc\");\n"
                f" *r = a; return fl;}}\n")
        for op in ["shl", "shr", "sar", "rol", "ror"]:
            L.append(
                f"__attribute__((noinline)) static u64 {op}{w}_1({T} a, u64 *r){{u64 fl;\n"
                f" __asm__ volatile(\"{op}{suf} {r}\\n pushfq\\n popq %1\" : \"+a\"(a), \"=r\"(fl) :: \"cc\");\n"
                f" *r = a; return fl;}}\n")
        for op in ["rcl", "rcr"]:
            L.append(
                f"__attribute__((noinline)) static u64 {op}{w}({T} a, u8 c, int cin, u64 *r){{u64 fl;\n"
                f" if(cin) __asm__ volatile(\"stc\\n {op}{suf} %%cl, {r}\\n pushfq\\n popq %2\" : \"+a\"(a), \"+c\"(c), \"=r\"(fl) :: \"cc\");\n"
                f" else __asm__ volatile(\"clc\\n {op}{suf} %%cl, {r}\\n pushfq\\n popq %2\" : \"+a\"(a), \"+c\"(c), \"=r\"(fl) :: \"cc\");\n"
                f" *r = a; return fl;}}\n")
    L.append("int rt_main(void){\n u64 h = 1469598103934665603ULL; u64 fl; u64 r;\n")
    for w, T, init in [(8, "u8", "0x81"), (16, "u16", "0x8001"), (32, "u32", "0x80000001u"), (64, "u64", "0x8000000000000001ull")]:
        L.append(f" {{ {T} a[] = {{{init}, 0xff277f3du & 0xffffffffu, 0x123456789abcdef0ull}}; for(int i=0;i<3;i++) for(int c=0;c<=65;c++) {{\n")
        for op in ["shl", "shr", "sar", "rol", "ror"]:
            L.append(f"  {{ u64 m = (c==0)?0ULL:((c==1)?0xcc5ULL:0x4c5ULL); fl = {op}{w}(a[i], c, &r); h = h*1000003ULL ^ ((u64)r) ^ ((fl & m)<<5); }}\n")
        for op in ["rcl", "rcr"]:
            L.append(f"  {{ u64 m = (c==0)?0ULL:((c==1)?0x801ULL:0x1ULL); fl = {op}{w}(a[i], c, (int)(c & 1), &r); h = h*1000003ULL ^ ((u64)r) ^ ((fl & m)<<5); }}\n")
        for op in ["shl", "shr", "sar", "rol", "ror"]:
            L.append(f"  fl = {op}{w}_1(a[i], &r); h = h*1000003ULL ^ ((u64)r) ^ ((fl & 0xcc5ULL)<<5);\n")
        L.append(" } }\n")
    L.append(' rt_hex("gen_shift_rot", h); return 0; }\n#endif\n')
    return "".join(L)


def gen_muldiv():
    L = [INC, "// gen_muldiv: mul/imul/div/idiv across widths and edge values.\n"]
    # 8-bit
    L.append("""
static inline u16 mul8(u8 a, u8 b, u64 *fl){u16 ax=a;__asm__ volatile("mulb %b2\\n pushfq\\n popq %1":"+a"(ax),"=r"(*fl):"q"(b):"cc");return ax;}
static inline i16 imul8(i8 a, i8 b, u64 *fl){i16 ax=a;__asm__ volatile("imulb %b2\\n pushfq\\n popq %1":"+a"(ax),"=r"(*fl):"q"(b):"cc");return ax;}
static inline void div8(u8 a, u8 b, u8 *q, u8 *r, u64 *fl){u16 ax=a;u8 ah=0;u8 al=(u8)a;__asm__ volatile("divb %b4\\n pushfq\\n popq %3":"+a"(al),"+d"(ah),"=r"(*fl),"=":"q"(b));}
""")
    # simpler: write 8-bit div via explicit asm with ax and return quot/rem through pointers
    L.append("""
static inline void div8x(u8 a, u8 b, u8 *q, u8 *r){u16 ax=(u16)a; __asm__ volatile("divb %b1":"+a"(ax):"q"(b):"cc"); *q=(u8)ax; *r=(u8)(ax>>8);}
static inline void idiv8x(i8 a, i8 b, i8 *q, i8 *r){i16 ax=a; __asm__ volatile("cbtw\\n idivb %b1":"+a"(ax):"q"(b):"cc"); *q=(i8)ax; *r=(i8)(ax>>8);}
""")
    L.append("""
static inline u16 mul16(u16 a, u16 b, u64 *fl){u16 ax=a;__asm__ volatile("mulw %w2\\n pushfq\\n popq %1":"+a"(ax),"=r"(*fl):"q"(b):"cc");return ax;}
static inline u32 mul16x(u16 a, u16 b, u64 *fl){u16 ax=a, dx;__asm__ volatile("mulw %w3\\n pushfq\\n popq %2":"+a"(ax),"+d"(dx),"=r"(*fl):"q"(b):"cc");return ((u32)dx<<16)|ax;}
static inline u32 mul32(u32 a, u32 b, u64 *fl){u32 ax=a;__asm__ volatile("mull %k2\\n pushfq\\n popq %1":"+a"(ax),"=r"(*fl):"q"(b):"cc");return ax;}
static inline u64 mul32x(u32 a, u32 b, u64 *fl){u32 ax=a, dx;__asm__ volatile("mull %k3\\n pushfq\\n popq %2":"+a"(ax),"+d"(dx),"=r"(*fl):"q"(b):"cc");return ((u64)dx<<32)|ax;}
static inline u64 mul64(u64 a, u64 b, u64 *fl){u64 ax=a;__asm__ volatile("mulq %2\\n pushfq\\n popq %1":"+a"(ax),"=r"(*fl):"q"(b):"cc");return ax;}
static inline void mul64x(u64 a, u64 b, u64 *lo, u64 *hi, u64 *fl){u64 ax=a, dx;__asm__ volatile("mulq %3\\n pushfq\\n popq %2":"+a"(ax),"+d"(dx),"=r"(*fl):"q"(b):"cc");*lo=ax;*hi=dx;}
static inline u64 imul64_2(u64 a, u64 b, u64 *fl){__asm__ volatile("imulq %2, %0\\n pushfq\\n popq %1":"+q"(a),"=r"(*fl):"q"(b):"cc");return a;}
static inline u64 imul64_3(u64 a, u64 *fl){u64 seven=7;__asm__ volatile("imulq %2, %0\\n pushfq\\n popq %1":"+r"(a),"=r"(*fl):"r"(seven):"cc");return a;}
static inline u64 imul64_1(u64 a, u64 b, u64 *hi, u64 *fl){__asm__ volatile("imulq %3\\n pushfq\\n popq %2":"+a"(a),"+d"(*hi),"=r"(*fl):"q"(b):"cc");return a;}
static inline void div64x(u64 a, u64 b, u64 *q, u64 *r){u64 ax=a, dx=0;__asm__ volatile("divq %3":"+a"(ax),"+d"(dx):"q"(b),"q"(0));*q=ax;*r=dx;}
static inline void div64s(i64 a, i64 b, i64 *q, i64 *r){i64 ax=a, dx;__asm__ volatile("cqo\\n idivq %3":"+a"(ax),"+d"(dx):"q"(b),"q"(0));*q=ax;*r=dx;}
""")
    # fix div64x operand numbering: "divq %2" uses b; but %3 is "q"(0) dummy; let's use explicit template below instead
    L.append("""
int rt_main(void){
 u64 h = 1469598103934665603ULL, fl, lo, hi; u64 q, r;
 u8 b8[] = {1,2,3,7,13,127,128,255}; u8 a8[] = {0,1,2,5,100,200,254,255};
 for(int i=0;i<8;i++) for(int j=0;j<8;j++){
  u16 p = mul8(a8[i], b8[j], &fl); h = h*1000003ULL ^ p ^ ((fl&0x801ULL)<<9);
  i16 sp = imul8((i8)a8[i], (i8)b8[j], &fl); h = h*1000003ULL ^ (u16)sp ^ ((fl&0x801ULL)<<9);
  u8 qq, rr; div8x(a8[i], b8[j], &qq, &rr); h = h*1000003ULL ^ ((u64)qq<<8) ^ rr;
  i8 sq=0, sr=0; if(!(a8[i]==0x80 && b8[j]==0xff)) idiv8x((i8)a8[i], (i8)b8[j], &sq, &sr); h = h*1000003ULL ^ ((u64)(u8)sq<<8) ^ (u8)sr;
 }
 u16 b16[] = {1,3,7,255,1000,32768,65535,65534}; u16 a16[] = {0,1,2,255,12345,40000,65535,32767};
 for(int i=0;i<8;i++) for(int j=0;j<8;j++){
  u32 p = mul16x(a16[i], b16[j], &fl); h = h*1000003ULL ^ p ^ ((fl&0x801ULL)<<9);
  (void)mul16(a16[i], b16[j], &fl);
 }
 u32 b32[] = {1,3,7,65535,1000000,0x80000000u,0xffffffffu,123456789u};
 u32 a32[] = {0,1,2,255,999999,0x80000000u,0xffffffffu,0x7fffffffu};
 for(int i=0;i<8;i++) for(int j=0;j<8;j++){
  u64 p = mul32x(a32[i], b32[j], &fl); h = h*1000003ULL ^ p ^ ((fl&0x801ULL)<<9);
  u32 q2 = a32[i] / b32[j], r2 = a32[i] % b32[j]; h = h*1000003ULL ^ ((u64)q2<<32) ^ r2;
 }
 u64 b64[] = {1,3,7,65535,1000000007ull,0x8000000000000000ull,0xffffffffffffffffull,0x123456789abcdef1ull};
 u64 a64[] = {0,1,2,255,1000000ull,0x8000000000000000ull,0xffffffffffffffffull,0x7fffffffffffffffull};
 for(int i=0;i<8;i++) for(int j=0;j<8;j++){
  mul64x(a64[i], b64[j], &lo, &hi, &fl); h = h*1000003ULL ^ lo ^ (hi*31) ^ ((fl&0x801ULL)<<9);
  fl = 0; u64 im2 = imul64_2(a64[i], b64[j], &fl); h = h*1000003ULL ^ im2 ^ ((fl&0x801ULL)<<20);
  fl = 0; u64 im3 = imul64_3(a64[i], &fl); h = h*1000003ULL ^ im3 ^ ((fl&0x801ULL)<<20);
  h = h*1000003ULL ^ imul64_1(a64[i], b64[j], &hi, &fl) ^ (hi*17);
  { u64 qq, rr; u64 ax=a64[i], dx=0; __asm__ volatile("divq %2":"+a"(ax),"+d"(dx):"q"(b64[j])); qq=ax; rr=dx; h = h*1000003ULL ^ qq ^ (rr*5); }
  if(!(a64[i]==0x8000000000000000ull && b64[j]==0xffffffffffffffffull)) { i64 qq, rr, ax=(i64)a64[i], dx; __asm__ volatile("cqo\\n idivq %2":"+a"(ax),"+d"(dx):"q"((i64)b64[j])); qq=ax; rr=dx; h = h*1000003ULL ^ (u64)qq ^ ((u64)rr*5); }
  (void)q; (void)r;
 }
 rt_hex("gen_muldiv", h); return 0;
}
""")
    # remove unused broken helpers
    out = "".join(L)
    start = out.index("static inline void div8(")
    end = out.index("static inline void div8x(")
    out = out[:start] + out[end:]
    # remove unused div64x/div64s helpers (inline asm numbering bug; unused)
    start = out.index("static inline void div64x(")
    end = out.index("int rt_main(void){")
    out = out[:start] + out[end:]
    return out


def gen_jcc():
    conds = [("o", "jo"), ("no", "jno"), ("b", "jb"), ("ae", "jae"), ("e", "je"), ("ne", "jne"),
             ("be", "jbe"), ("a", "ja"), ("s", "js"), ("ns", "jns"), ("p", "jp"), ("np", "jnp"),
             ("l", "jl"), ("ge", "jge"), ("le", "jle"), ("g", "jg")]
    L = [INC, "// gen_jcc: all 16 Jcc conditions over 16 flag patterns (CF PF AF ZF SF OF).\n"]
    L.append("#define SETFL(fl) \"push %[fl]\\n popfq\\n\"\n")
    for name, mnem in conds:
        L.append(
            f"static inline u64 j_{name}(u64 fl){{u64 r;\n"
            f" __asm__ volatile(SETFL(\"[fl]\" )4 \"xor %%eax, %%eax\\n {mnem} 1f\\n mov $1, %%eax\\n 1:\\n\"\n"
            f"  : \"=a\"(r) : [fl] \"r\"(fl) : \"cc\"); return r;}}\n")
    # The nested macro above is messy; emit plain C strings instead.
    L = [INC, "// gen_jcc: all 16 Jcc conditions over 16 flag patterns (CF PF AF ZF SF OF).\n"]
    L.append("static u64 flagval[16];\n")
    for name, mnem in conds:
        L.append(
            f"__attribute__((noinline)) static u64 j_{name}(u64 fl){{\n"
            f" u64 r; __asm__ volatile(\"pushq %1\\n popfq\\n xor %%eax, %%eax\\n {mnem} 1f\\n inc %%eax\\n 1:\\n\"\n"
            f"  : \"=a\"(r) : \"r\"(fl) : \"cc\"); return r;}}\n")
    L.append("static u64 pat(int i){ u64 f=0x2; if(i&1)f|=0x1; if(i&2)f|=0x4; if(i&4)f|=0x40; if(i&8)f|=0x80; if(i&16)f|=0x800; if(i&32)f|=0x10; return f; }\n")
    L.append("int rt_main(void){ u64 h = 1469598103934665603ULL; int c[16];\n")
    for i, (name, _) in enumerate(conds):
        L.append(f" for(int i=0;i<16;i++) c[i] = (int)j_{name}(pat(i));\n")
        L.append(f" h = h*131 + (c[0]|c[1]<<1|c[2]<<2|c[3]<<3|c[4]<<4|c[5]<<5|c[6]<<6|c[7]<<7|c[8]<<8|c[9]<<9|c[10]<<10|c[11]<<11|c[12]<<12|c[13]<<13|c[14]<<14|c[15]<<15);\n")
    L.append(' rt_hex("gen_jcc", h); return 0; }\n')
    return "".join(L)


def gen_setcc():
    conds = [("o", "seto"), ("no", "setno"), ("b", "setb"), ("ae", "setae"), ("e", "sete"), ("ne", "setne"),
             ("be", "setbe"), ("a", "seta"), ("s", "sets"), ("ns", "setns"), ("p", "setp"), ("np", "setnp"),
             ("l", "setl"), ("ge", "setge"), ("le", "setle"), ("g", "setg")]
    L = [INC, "// gen_setcc: all 16 SETcc conditions over 16 flag patterns.\n"]
    L.append("static u64 pat(int i){ u64 f=0x2; if(i&1)f|=0x1; if(i&2)f|=0x4; if(i&4)f|=0x40; if(i&8)f|=0x80; if(i&16)f|=0x800; if(i&32)f|=0x10; return f; }\n")
    for name, mnem in conds:
        L.append(
            f"__attribute__((noinline)) static u64 s_{name}(u64 fl){{u64 r;\n"
            f" __asm__ volatile(\"xor %%eax, %%eax\\n pushq %1\\n popfq\\n {mnem} %%al\\n\"\n"
            f"  : \"=a\"(r) : \"r\"(fl) : \"cc\"); return r & 0xff;}}\n")
    L.append("int rt_main(void){ u64 h = 1469598103934665603ULL; u64 m;\n")
    for name, _ in conds:
        L.append(f" {{ u64 m2=0; for(int i=0;i<16;i++) m2 = m2*2 + s_{name}(pat(i)); h = h*131 ^ m2; }}\n")
    L.append(' rt_hex("gen_setcc", h); return 0; }\n')
    return "".join(L)


def gen_cmov():
    conds = [("o", "cmovo"), ("no", "cmovno"), ("b", "cmovb"), ("ae", "cmovae"), ("e", "cmove"), ("ne", "cmovne"),
             ("be", "cmovbe"), ("a", "cmova"), ("s", "cmovs"), ("ns", "cmovns"), ("p", "cmovp"), ("np", "cmovnp"),
             ("l", "cmovl"), ("ge", "cmovge"), ("le", "cmovle"), ("g", "cmovg")]
    L = [INC, "// gen_cmov: all 16 CMOVcc conditions over 16 flag patterns.\n"]
    L.append("static u64 pat(int i){ u64 f=0x2; if(i&1)f|=0x1; if(i&2)f|=0x4; if(i&4)f|=0x40; if(i&8)f|=0x80; if(i&16)f|=0x800; if(i&32)f|=0x10; return f; }\n")
    for name, mnem in conds:
        L.append(
            f"__attribute__((noinline)) static u64 c_{name}(u64 fl){{u64 r=0x1111111111111111ULL, s=0x2222222222222222ULL;\n"
            f" __asm__ volatile(\"pushq %2\\n popfq\\n {mnem} %1, %0\\n\"\n"
            f"  : \"+r\"(r) : \"r\"(s), \"r\"(fl) : \"cc\"); return r;}}\n")
    L.append("int rt_main(void){ u64 h = 1469598103934665603ULL;\n")
    for name, _ in conds:
        L.append(f" {{ u64 m=0; for(int i=0;i<16;i++) m = m*3 + c_{name}(pat(i)); h = h*131 ^ m; }}\n")
    L.append(' rt_hex("gen_cmov", h); return 0; }\n')
    return "".join(L)


def gen_bt_bits():
    L = [INC, "// gen_bt_bits: bt/bts/btr/btc, bsf/bsr/bsfq/bsrq, popcnt, lzcnt/tzcnt (bmi1).\n"]
    L.append("""
static inline u64 bt64(u64 a, u64 i, int *cf){ u64 f; __asm__ volatile("btq %2, %1\\n pushfq\\n popq %0" : "=r"(f) : "r"(a), "r"(i) : "cc"); *cf = (int)(f&1); return f; }
static inline u64 bts64(u64 a, u64 i, u64 *out, int *cf){ u64 f; __asm__ volatile("btsq %3, %0\\n pushfq\\n popq %1" : "+r"(a), "=r"(f) : "r"(i), "r"(i) : "cc"); *out=a; *cf=(int)(f&1); return f; }
static inline u64 btr64(u64 a, u64 i, u64 *out, int *cf){ u64 f; __asm__ volatile("btrq %2, %0\\n pushfq\\n popq %1" : "+r"(a), "=r"(f) : "r"(i) : "cc"); *out=a; *cf=(int)(f&1); return f; }
static inline u64 btc64(u64 a, u64 i, u64 *out, int *cf){ u64 f; __asm__ volatile("btcq %2, %0\\n pushfq\\n popq %1" : "+r"(a), "=r"(f) : "r"(i) : "cc"); *out=a; *cf=(int)(f&1); return f; }
static inline u64 bsf64(u64 a, u64 *zf){ u64 f, r; __asm__ volatile("bsfq %2, %0\\n pushfq\\n popq %1" : "=r"(r), "=r"(f) : "r"(a) : "cc"); *zf = f&0x40; return r; }
static inline u64 bsr64(u64 a, u64 *zf){ u64 f, r; __asm__ volatile("bsrq %2, %0\\n pushfq\\n popq %1" : "=r"(r), "=r"(f) : "r"(a) : "cc"); *zf = f&0x40; return r; }
__attribute__((target("popcnt"))) static inline u64 pc64(u64 a){ u64 r; __asm__ volatile("popcntq %1, %0" : "=r"(r) : "r"(a)); return r; }
__attribute__((target("lzcnt"))) static inline u64 lz64(u64 a){ u64 r; __asm__ volatile("lzcntq %1, %0" : "=r"(r) : "r"(a)); return r; }
__attribute__((target("bmi"))) static inline u64 tz64(u64 a){ u64 r; __asm__ volatile("tzcntq %1, %0" : "=r"(r) : "r"(a)); return r; }
int rt_main(void){
 u64 h = 1469598103934665603ULL, o, f; int cf;
 u64 v[] = {0,1,2,3,0x8000000000000000ULL,0x123456789abcdef0ULL,0xffffffffffffffffULL,0x5555555555555555ULL};
 for(int i=0;i<8;i++) for(u64 b=0;b<64;b+=7){
  bt64(v[i], b, &cf); h = h*131 + cf;
  bts64(v[i], b, &o, &cf); h = h*1000003ULL ^ o ^ cf;
  btr64(v[i], b, &o, &cf); h = h*1000003ULL ^ o ^ cf;
  btc64(v[i], b, &o, &cf); h = h*1000003ULL ^ o ^ cf;
 }
 for(int i=0;i<8;i++){ u64 z1, z2; u64 a=bsf64(v[i], &z1); u64 b=bsr64(v[i], &z2); h = h*1000003ULL ^ a*7 ^ b*13 ^ z1 ^ z2; h = h*1000003ULL ^ pc64(v[i]) ^ lz64(v[i]) ^ tz64(v[i]); }
 // memory forms: bt against a word array
 u64 arr[4] = {0xdeadbeefcafebabeULL, 0x0123456789abcdefULL, 0, 0xffffffffffffffffULL};
 for(u64 i=0;i<256;i+=3){ u64 cfm; __asm__ volatile("btq %2, %1\\n pushfq\\n popq %0" : "=r"(f) : "m"(arr), "r"(i) : "cc"); cfm=f&1; h=h*131+cfm; }
 rt_hex("gen_bt_bits", h); return 0;
}
""")
    return "".join(L)


def gen_sse_arith():
    L = [INC, "// gen_sse_arith: SSE/SSE2 scalar and packed arithmetic sweeps.\n"]
    L.append("""
#ifdef __x86_64__
#include <immintrin.h>
static u64 h;
static void fold128(__m128i v){ u64 o[2]; _mm_storeu_si128((__m128i*)o, v); h = h*1000003ULL ^ o[0] ^ (o[1]*31); }
__attribute__((target("sse4.2"))) int rt_main(void){
 h = 1469598103934665603ULL;
 __m128i a = _mm_set_epi32(0x7fffffff, -1234567, 42, 0x80000000);
 __m128i b = _mm_set_epi32(3, -7, 100000, 1);
 fold128(_mm_add_epi8(a,b)); fold128(_mm_add_epi16(a,b)); fold128(_mm_add_epi32(a,b)); fold128(_mm_add_epi64(a,b));
 fold128(_mm_sub_epi8(a,b)); fold128(_mm_sub_epi16(a,b)); fold128(_mm_sub_epi32(a,b)); fold128(_mm_sub_epi64(a,b));
 fold128(_mm_adds_epi8(a,b)); fold128(_mm_adds_epu8(a,b)); fold128(_mm_adds_epi16(a,b)); fold128(_mm_adds_epu16(a,b));
 fold128(_mm_subs_epi8(a,b)); fold128(_mm_subs_epu8(a,b)); fold128(_mm_subs_epi16(a,b)); fold128(_mm_subs_epu16(a,b));
 fold128(_mm_mullo_epi16(a,b)); fold128(_mm_mulhi_epi16(a,b)); fold128(_mm_mulhi_epu16(a,b));
 fold128(_mm_madd_epi16(a,b)); fold128(_mm_mul_epu32(a,b));
 fold128(_mm_min_epu8(a,b)); fold128(_mm_max_epi16(a,b)); fold128(_mm_packs_epi16(a,b)); fold128(_mm_packus_epi16(a,b)); fold128(_mm_packs_epi32(a,b)); fold128(_mm_packus_epi32(a,b));
 fold128(_mm_sad_epu8(a,b));
 fold128(_mm_slli_epi16(a, 5)); fold128(_mm_srli_epi32(a, 7)); fold128(_mm_srai_epi32(a, 9));
 fold128(_mm_slli_epi64(a, 11)); fold128(_mm_srai_epi16(a, 3));
 // scalar floats / doubles
 __m128 fa = _mm_set_ps(1.5f, -2.25f, 3.125f, 0.0f), fb = _mm_set_ps(0.5f, 3.0f, -4.0f, 7.0f);
 __m128 fr = _mm_add_ps(fa, fb); fold128(_mm_castps_si128(fr));
 fr = _mm_sub_ps(fa, fb); fold128(_mm_castps_si128(fr));
 fr = _mm_mul_ps(fa, fb); fold128(_mm_castps_si128(fr));
 fr = _mm_div_ps(fa, fb); fold128(_mm_castps_si128(fr));
 fr = _mm_sqrt_ps(_mm_and_ps(fa, _mm_castsi128_ps(_mm_set1_epi32(0x7fffffff)))); fold128(_mm_castps_si128(fr));
 fr = _mm_min_ps(fa, fb); fold128(_mm_castps_si128(fr));
 fr = _mm_max_ps(fa, fb); fold128(_mm_castps_si128(fr));
 fr = _mm_addsub_ps(fa, fb); fold128(_mm_castps_si128(fr));
 fr = _mm_hadd_ps(fa, fb); fold128(_mm_castps_si128(fr));
 __m128d da = _mm_set_pd(1.5, -2.25), db = _mm_set_pd(0.5, 3.0);
 fold128(_mm_castpd_si128(_mm_add_pd(da, db)));
 fold128(_mm_castpd_si128(_mm_sub_pd(da, db)));
 fold128(_mm_castpd_si128(_mm_mul_pd(da, db)));
 fold128(_mm_castpd_si128(_mm_div_pd(da, db)));
 fold128(_mm_castpd_si128(_mm_sqrt_pd(_mm_set_pd(2.0, 9.0))));
 fold128(_mm_castpd_si128(_mm_addsub_pd(da, db)));
 fold128(_mm_castpd_si128(_mm_hadd_pd(da, db)));
 // integer <-> float conversion
 fold128(_mm_cvtsi32_si128(123456)); fold128(_mm_cvtsi64_si128(-1234567890123LL));
 fold128(_mm_cvtepi8_epi32(a)); fold128(_mm_cvtepi16_epi64(a)); fold128(_mm_cvtepu8_epi16(a)); fold128(_mm_cvtepu32_epi64(a));
 fold128(_mm_castps_si128(_mm_cvtepi32_ps(a))); fold128(_mm_castsi128_ps(_mm_cvtsi32_si128(_mm_cvtsd_si32(_mm_set_pd(1.5,-42.75)))));
 fold128(_mm_castsi128_ps(_mm_cvtpd_ps(_mm_set_pd(1.25, -3.75))));
 fold128(_mm_castpd_si128(_mm_cvtps_pd(_mm_set_ps(1,2,3,4))));
 noise: ;
 rt_hex("gen_sse_arith", h); return 0;
}
#endif
""")
    return "".join(L).replace(" noise: ;\n", "")


def gen_avx2():
    L = [INC, "// gen_avx2: AVX/AVX2 integer+float ops (Rosetta 2 executes them; CPUID masks A).\n"]
    L.append("""
#ifdef __x86_64__
#include <immintrin.h>
__attribute__((target("avx2"))) static u64 run_avx2(void){
 u64 h = 1469598103934665603ULL;
 __m256i a = _mm256_set_epi32(0x7fffffff, -1234567, 42, 0x80000000, 13, -7, 100000, 1);
 __m256i b = _mm256_set_epi32(3, -11, 100000, 2, 99, 7, -5, 3);
 __m256i r;
 r = _mm256_add_epi32(a,b); u64 o[4]; _mm256_storeu_si256((__m256i*)o, r); for(int i=0;i<4;i++) h=h*1000003ULL^o[i];
 r = _mm256_sub_epi32(a,b); _mm256_storeu_si256((__m256i*)o, r); for(int i=0;i<4;i++) h=h*1000003ULL^o[i];
 r = _mm256_mullo_epi32(a,b); _mm256_storeu_si256((__m256i*)o, r); for(int i=0;i<4;i++) h=h*1000003ULL^o[i];
 r = _mm256_add_epi64(a,b); _mm256_storeu_si256((__m256i*)o, r); for(int i=0;i<4;i++) h=h*1000003ULL^o[i];
 r = _mm256_mul_epu32(a,b); _mm256_storeu_si256((__m256i*)o, r); for(int i=0;i<4;i++) h=h*1000003ULL^o[i];
 r = _mm256_slli_epi32(a, 5); _mm256_storeu_si256((__m256i*)o, r); for(int i=0;i<4;i++) h=h*1000003ULL^o[i];
 r = _mm256_srai_epi32(a, 3); _mm256_storeu_si256((__m256i*)o, r); for(int i=0;i<4;i++) h=h*1000003ULL^o[i];
 r = _mm256_abs_epi32(a); _mm256_storeu_si256((__m256i*)o, r); for(int i=0;i<4;i++) h=h*1000003ULL^o[i];
 r = _mm256_min_epi32(a,b); _mm256_storeu_si256((__m256i*)o, r); for(int i=0;i<4;i++) h=h*1000003ULL^o[i];
 r = _mm256_max_epu8(a,b); _mm256_storeu_si256((__m256i*)o, r); for(int i=0;i<4;i++) h=h*1000003ULL^o[i];
 r = _mm256_shuffle_epi8(a, _mm256_setr_epi8(15,14,13,12,11,10,9,8,7,6,5,4,3,2,1,0, 0,1,2,3,4,5,6,7,8,9,10,11,12,13,14,15));
 _mm256_storeu_si256((__m256i*)o, r); for(int i=0;i<4;i++) h=h*1000003ULL^o[i];
 r = _mm256_permute4x64_epi64(a, 0x39); _mm256_storeu_si256((__m256i*)o, r); for(int i=0;i<4;i++) h=h*1000003ULL^o[i];
 r = _mm256_inserti128_si256(a, _mm256_castsi256_si128(b), 1); _mm256_storeu_si256((__m256i*)o, r); for(int i=0;i<4;i++) h=h*1000003ULL^o[i];
 r = _mm256_blendv_epi8(a, b, _mm256_set1_epi32(0x0f0f0f0f)); _mm256_storeu_si256((__m256i*)o, r); for(int i=0;i<4;i++) h=h*1000003ULL^o[i];
 // floats
 __m256 fa = _mm256_set_ps(1.5f, -2.25f, 3.125f, 0.0f, 7.5f, -0.5f, 4.0f, 2.0f);
 __m256 fb = _mm256_set_ps(0.5f, 3.0f, -4.0f, 7.0f, 1.0f, 2.0f, -1.0f, 0.25f);
 __m256 fr = _mm256_add_ps(_mm256_mul_ps(fa, fb), _mm256_sub_ps(fa, fb));
 _mm256_storeu_si256((__m256i*)o, _mm256_castps_si256(fr)); for(int i=0;i<4;i++) h=h*1000003ULL^o[i];
 fr = _mm256_sqrt_ps(_mm256_max_ps(fa, fb)); _mm256_storeu_si256((__m256i*)o, _mm256_castps_si256(fr)); for(int i=0;i<4;i++) h=h*1000003ULL^o[i];
 __m256d da = _mm256_set_pd(1.5, -2.25, 3.125, 0.5), db = _mm256_set_pd(0.5, 3.0, -4.0, 7.0);
 __m256d dr = _mm256_add_pd(_mm256_mul_pd(da, db), da); _mm256_storeu_si256((__m256i*)o, _mm256_castpd_si256(dr)); for(int i=0;i<4;i++) h=h*1000003ULL^o[i];
 return h;
}
__attribute__((target("avx2,fma"))) static u64 run_fma(void){
 u64 h = 1469598103934665603ULL; u64 o[4];
 __m256 a = _mm256_set_ps(1.5f, -2.25f, 3.125f, 0.0f, 7.5f, -0.5f, 4.0f, 2.0f);
 __m256 b = _mm256_set_ps(0.5f, 3.0f, -4.0f, 7.0f, 1.0f, 2.0f, -1.0f, 0.25f);
 __m256 c = _mm256_set1_ps(0.125f);
 __m256 r = _mm256_fmadd_ps(a, b, c); _mm256_storeu_si256((__m256i*)o, _mm256_castps_si256(r));
 for(int i=0;i<4;i++) h=h*1000003ULL^o[i];
 __m256d da = _mm256_set_pd(1.5, -2.25, 3.125, 0.5), db = _mm256_set_pd(0.5, 3.0, -4.0, 7.0), dc = _mm256_set1_pd(0.25);
 r = _mm256_castpd_ps(_mm256_fmsub_pd(da, db, dc)); _mm256_storeu_si256((__m256i*)o, _mm256_castps_si256(r));
 for(int i=0;i<4;i++) h=h*1000003ULL^o[i];
 return h;
}
int rt_main(void){ u64 a = run_avx2(), b = run_fma(); rt_hex("gen_avx2", a); rt_hex("gen_fma", b); return 0; }
#endif
""")
    return "".join(L)


KERNELS = {
    "gen_alu_flags": gen_alu_flags,
    "gen_unary_flags": gen_unary_flags,
    "gen_shift_rot": gen_shift_rot,
    "gen_muldiv": gen_muldiv,
    "gen_jcc": gen_jcc,
    "gen_setcc": gen_setcc,
    "gen_cmov": gen_cmov,
    "gen_bt_bits": gen_bt_bits,
    "gen_sse_arith": gen_sse_arith,
    "gen_avx2": gen_avx2,
}


def main():
    os.makedirs(OUT, exist_ok=True)
    for name, fn in KERNELS.items():
        src = fn()
        # noinline helpers: clang miscompiles large inlined blocks of inline asm
        # with fixed-register ("a"/"c") + pushfq/popfq constraints (observed O0/O1/O2 drift).
        if name not in ("gen_muldiv", "gen_bt_bits"):
            src = src.replace("static inline ", "__attribute__((noinline)) static ")
        path = os.path.join(OUT, name + ".c")
        with open(path, "w") as f:
            f.write(src)
        print("wrote", path, len(src), "bytes")


if __name__ == "__main__":
    main()
