# x86-64 ISA coverage matrix (status)

Pending W0-4 handoff. The decoder contract (`docs/SPEC.md`) freezes the IR (`Insn`, `Operand`,
`OpKind`). The Tier-0 spine decoder in `src/decode/mod.blood` covers prefixes (legacy + REX,
0x66/0x67/F2/F3/F0/segments), ModRM/SIB/displacement, and the core integer/control-flow subset:

- `mov` (imm/reg/mem, 8/16/32/64), `movabs`, `movzx`, `movsx`, `movsxd`, `lea`, `xchg`
- `add`, `sub`, `and`, `or`, `xor`, `cmp`, `test`, `neg`, `not`, `inc`, `dec`, `imul`
- `push`, `pop`, `call`, `ret`, `jmp`, `jcc` (rel8/rel32), `jrcxz` (decode only)
- `shl`, `shr`, `sar`, `rol`, `ror` (decode), `nop`, `pause`, `endbr64`, `hlt`, `int3`, `cpuid`,
  `rdtsc`, `syscall`, `leave`, `cwde/cdqe`, `cqo/cdq`
- 0F forms: `cmovcc`, `setcc`, `bt/bts/btr/btc`, `cmpxchg`, multi-byte `nop`

Wave 1 splits the wide tables into `src/decode/legacy.blood`, `vex.blood`, `sse.blood`,
`x87.blood` and adds SSE1–4.2, AVX/AVX2, BMI1/2, AES-NI, FMA, x87 and full flag semantics.
