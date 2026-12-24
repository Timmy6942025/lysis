#!/usr/bin/env python3
"""Generate the differential corpus oracle results.

For each case in tests/differential/corpus/cases.json:
  1. assemble the x86-64 snippet with clang (-arch x86_64) and read the raw __text bytes
     from the object file (these are the bytes lysis will translate; a trailing `ret` is
     appended so the snippet runtime halts);
  2. build an x86-64 Mach-O harness that embeds the snippet, saves callee-saved registers,
     executes the snippet, then dumps RAX..R15 and RFLAGS to a global result buffer;
  3. run the harness under Rosetta 2 (the default x86-64 Mach-O execution path on Apple
     Silicon) and write tests/differential/fixtures/oracle_state.txt.

Fixture columns (tab separated):
  name  family  code_hex  r0 .. r15  rflags_arith
"""
import json
import os
import re
import subprocess
import sys

ROOT = os.path.abspath(os.path.join(os.path.dirname(__file__), "..", ".."))
CASES = os.path.join(ROOT, "tests", "differential", "corpus", "cases.json")
BUILD = os.path.join(ROOT, "tools", "oracle", "build")
FIXTURE = os.path.join(ROOT, "tests", "differential", "fixtures", "oracle_state.txt")
REGS = ["rax", "rcx", "rdx", "rbx", "rsp", "rbp", "rsi", "rdi",
        "r8", "r9", "r10", "r11", "r12", "r13", "r14", "r15"]
ARITH_MASK = 0x8D5


def run(cmd, **kw):
    p = subprocess.run(cmd, stdout=subprocess.PIPE, stderr=subprocess.PIPE, text=True, **kw)
    if p.returncode != 0:
        sys.stderr.write(f"$ {' '.join(cmd)}\n{p.stdout}\n{p.stderr}\n")
        raise SystemExit(p.returncode)
    return p.stdout


def sym(name):
    return re.sub(r"[^A-Za-z0-9_]", "_", name)


def assemble_bytes(asm, out_obj):
    src = out_obj[:-2] + ".s"
    with open(src, "w") as f:
        f.write(".text\n.globl _snippet\n_snippet:\n" + asm + "\n")
    run(["clang", "-arch", "x86_64", "-c", src, "-o", out_obj])
    out = run(["otool", "-t", out_obj])
    data = []
    for line in out.splitlines():
        toks = line.split()
        if len(toks) > 1 and toks[0].isdigit() or (len(toks) > 1 and all(c in "0123456789abcdef" for c in toks[0])):
            # otool prints: <addr> <hex> <hex> ...
            if re.fullmatch(r"[0-9a-fA-F]+", toks[0]) and len(toks[0]) >= 8:
                data.extend(int(t, 16) for t in toks[1:] if re.fullmatch(r"[0-9a-fA-F]{1,2}", t))
    return bytes(data)


def main():
    os.makedirs(BUILD, exist_ok=True)
    os.makedirs(os.path.dirname(FIXTURE), exist_ok=True)
    cases = json.load(open(CASES))

    for c in cases:
        c["sym"] = sym(c["name"])
        c["bytes"] = assemble_bytes(c["asm"], os.path.join(BUILD, c["sym"] + ".o"))
        labels = re.findall(r"(?m)^([A-Za-z_][A-Za-z0-9_]*):", c["asm"])
        u = c["asm"]
        for lab in sorted(labels, key=len, reverse=True):
            u = re.sub(r"\b" + re.escape(lab) + r"\b", "L" + c["sym"] + "_" + lab, u)
        c["uasm"] = u
        if len(c["bytes"]) == 0 or len(c["bytes"]) > 64:
            sys.stderr.write(f"bad snippet length for {c['name']}: {len(c['bytes'])}\n")
            raise SystemExit(1)

    asm = [".text"]
    for c in cases:
        s = c["sym"]
        asm.append(f".globl _case_{s}")
        asm.append(f"_case_{s}:")
        asm.extend(["pushq %rbx", "pushq %rbp", "pushq %r12", "pushq %r13", "pushq %r14", "pushq %r15"])
        asm.extend(["xorl %eax, %eax", "xorl %ecx, %ecx", "xorl %edx, %edx", "xorl %ebx, %ebx",
                    "xorl %ebp, %ebp", "xorl %esi, %esi", "xorl %edi, %edi", "xorl %r8d, %r8d",
                    "xorl %r9d, %r9d", "xorl %r10d, %r10d", "xorl %r11d, %r11d", "xorl %r12d, %r12d",
                    "xorl %r13d, %r13d", "xorl %r14d, %r14d", "xorl %r15d, %r15d"])
        asm.append(c["uasm"])
        for i, r in enumerate(REGS):
            asm.append(f"movq %{r}, _res_{s}+{i * 8}(%rip)")
        asm.append("pushfq")
        asm.append("popq %r11")
        asm.append(f"movq %r11, _res_{s}+128(%rip)")
        asm.extend(["popq %r15", "popq %r14", "popq %r13", "popq %r12", "popq %rbp", "popq %rbx", "ret"])
    asm.append(".section __DATA,__bss")
    for c in cases:
        s = c["sym"]
        asm.append(f".globl _res_{s}")
        asm.append(".p2align 3")
        asm.append(f"_res_{s}:")
        asm.append(".space 136")
    asm_path = os.path.join(BUILD, "oracle_corpus.s")
    with open(asm_path, "w") as f:
        f.write("\n".join(asm) + "\n")

    csrc = ['#include <stdio.h>', '#include <stdint.h>']
    for c in cases:
        s = c["sym"]
        csrc.append(f"extern void case_{s}(void);")
        csrc.append(f"extern uint64_t res_{s}[17];")
    csrc.append("int main(void) {")
    for c in cases:
        s = c["sym"]
        csrc.append(f'  case_{s}();')
        parts = [f"    printf(\"{c['name']}\\t{c['family']}\\t{c['bytes'].hex()}\");"]
        parts.append('    for (int i = 0; i < 17; i++) printf("\\t%016llx", (unsigned long long)res_' + s + '[i]);')
        parts.append('    printf("\\n");')
        csrc.extend(parts)
    csrc.append("  return 0;")
    csrc.append("}")
    csrc_path = os.path.join(BUILD, "oracle_driver.c")
    with open(csrc_path, "w") as f:
        f.write("\n".join(csrc) + "\n")

    exe = os.path.join(BUILD, "oracle_corpus")
    run(["clang", "-arch", "x86_64", "-O0", "-o", exe, csrc_path, asm_path])
    out_path = os.path.join(BUILD, "oracle_out.txt")
    with open(out_path, "w") as outf:
        p = subprocess.run([exe], stdout=outf, stderr=subprocess.PIPE, text=True)
    if p.returncode != 0:
        sys.stderr.write(p.stderr)
        raise SystemExit(p.returncode)
    out = open(out_path).read()
    rows = []
    for line in out.splitlines():
        if not line.strip():
            continue
        parts = line.split("\t")
        name, family, hexcode = parts[0], parts[1], parts[2]
        regs = [int(x, 16) for x in parts[3:19]]
        flags = int(parts[19], 16) & ARITH_MASK
        rows.append((name, family, hexcode, regs, flags))

    with open(FIXTURE, "w") as f:
        f.write("# name\tfamily\tcode_hex\trax\trcx\trdx\trbx\trsp\trbp\trsi\trdi\tr8\tr9\tr10\tr11\tr12\tr13\tr14\tr15\trflags_arith\n")
        for name, family, hexcode, regs, flags in rows:
            cols = [name, family, hexcode + "c3"] + [f"{v:016x}" for v in regs] + [f"{flags:016x}"]
            f.write("\t".join(cols) + "\n")
    print(f"oracle: {len(rows)} cases -> {os.path.relpath(FIXTURE, ROOT)}")


if __name__ == "__main__":
    main()
