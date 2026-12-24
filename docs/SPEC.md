# lysis — architecture contract (v1, frozen 2026-12-24)

This is the document every lysis seam builds against. Shared contract files are spine-owned:
`package.blood`, `src/ffi/libc.blood`, `src/isa/*`, `src/ir/insn.blood`, `src/runtime/cpu.blood`,
`src/runtime/jitmem.blood`, `src/emit/buf.blood`, `src/decode/mod.blood`, `src/translate/mod.blood`,
`src/runtime/exec.blood`. Ask the Captain/spine thread for changes; do not edit them from a seam.

## Mission

`lysis` runs x86-64 Linux ELF64 and Windows PE32+ binaries natively on ARM64 (Apple Silicon
macOS first, Linux ARM64 second) by translating x86-64 machine code to ARM64 machine code at run
time. Written in Blood 0.0.21: zero uses of `std.Unsafe` outside `src/ffi/` and
`src/runtime/jitmem.blood`, `where` refinement types, `verify.spec` models, `std.Tape` fuzzers.
Repo `Timmy6942025/lysis`; canonical local checkout `/Users/Timothy/lysis`.

## Non-negotiable pillars

1. **< 16 MiB translator footprint** (`ru_maxrss` / `VmHWM`): fixed-size ring-buffer JIT code
   cache (default 16 MiB, tunable), generational eviction, zero unbounded heap allocation. Block
   metadata, guest-RIP→host-PC map and hotness counters in cache-resident SoA flat arrays.
2. **Two-tier zero-stutter JIT.** Tier 1: single-pass, zero-allocation x86-64 decoder emitting
   ARM64 on first execution, > 600 MB/s decode+emit. Tier 2: hot-loop recompiler (> 1,000
   executions) with dead-EFLAGS elimination, load/store folding, register coalescing, LICM, and
   AVX2 256-bit → paired NEON/SVE2 fusion.
3. **Hardware-level fidelity and speed.** 1-to-1 register pinning (RAX–R15 → ARM64 X regs;
   XMM0–15 + YMM upper halves → V0–V31), zero spills inside basic blocks. Lazy EFLAGS. Direct
   block chaining + lock-free SoA inline indirect branch target cache (IBTC). TSO via explicit
   `LDAR`/`STLR`/`DMB` — no privileged sysctl.
4. **Dual-OS loaders + native ABI thunking.** ELF64 loader + Linux syscall bridge (see
   `docs/ELF64-LOADER.md`, `docs/SYSCALLS.md`); PE32+ loader + NT/Win32 subsystem (see
   `docs/PE32-LOADER.md`); SysV AMD64 and MS x64 → AAPCS64 thunks; DirectX → DXVK /
   VKD3D-Proton → Vulkan / MoltenVK.
5. **Apple Silicon W^X**: `MAP_JIT` (`flags = 0x1802`), `pthread_jit_write_protect_np`,
   `sys_icache_invalidate`. Do not use `mprotect` for W^X on macOS 27 (returns EACCES).
6. Every design decision, rejected experiment and benchmark goes in `docs/SPEC.md`,
   `docs/decisions/` and `docs/PERFORMANCE.md`.

## Verified Blood 0.0.21 facts the design relies on

See `docs/BLOOD-NOTES.md` (from the W0-3 probe handoff) for working examples. In short:

- No inline asm. JIT code is emitted as bytes into a `MAP_JIT` buffer and called through an
  `@indirect` extern service op: `@indirect fn call_indirect(target: u64, mut state: [u64]) -> u64`.
  The first parameter is the **call target**, not an argument: the callee receives `state` as
  `(ptr, len)` in `X0`/`X1`. `package.blood` must list `"@indirect"` in `ffi.symbols` (a trailing
  `*` does not match it).
- `provide { std.Unsafe } { provide { Libc, Jit } { ... } }` at a test or `main` root; helpers
  declare `needs { ... }`.
- Raw pointer reads/writes use `std.Unsafe` + `std.ffi.{Ptr, MutPtr}` and are confined to
  `src/ffi/` + `src/runtime/jitmem.blood`.
- `std.simd.u8x32` and `u32x8` exist; there is no `u64x4` helper in 0.0.21. The SoA RIP→host-PC
  probe uses `u32x8` over split low/high `u32` columns (or `u8x32` over bytes).
- Refined types (`pub type ArmReg = u64 where self <= 31`) trap at construction, have
  `.check(n) -> Option`, and coerce to the base type on assignment.
- `@overflow(wrap)`, `@budget(max_heap_allocs: 0)`, `view` returns, fixed arrays, `@derive(Copy)`
  work.

## Module map and ownership (one owner per file)

```
package.blood            root package "lysis", entry lysis.main, ffi symbols       [spine]
src/main.blood           demo binary entry                                        [spine]
src/ffi/libc.blood       extern Libc + @indirect Jit op                          [spine]
src/isa/x86.blood        XReg, Xmm, Ymm, MemOperand, Operand, CondCode, Prefix     [spine]
src/isa/arm64.blood      ArmReg/VReg (where self <= 31), Cond, Shift, NZCV         [spine]
src/ir/insn.blood        OpKind, Insn, DecodeResult, EndKind, Block                [spine]
src/decode/mod.blood     decode_one + ModRM/SIB + Tier-0 legacy subset dispatch   [spine]
src/decode/legacy.blood  legacy 1-byte + 0F + 0F38/0F3A + REX                      [W1-1]
src/decode/vex.blood     VEX2/3, EVEX, BMI1/2, FMA, AVX/AVX2                       [W1-2]
src/decode/sse.blood     MMX + SSE/SSE2/SSE3/SSSE3/SSE4.1/SSE4.2                   [W1-3]
src/decode/x87.blood     x87 FPU                                                   [W1-4]
src/emit/buf.blood       CodeBuf (fixed capacity, patching)                        [spine]
src/emit/arm64.blood     ARM64 encoders                                            [W1-5 extends]
src/translate/mod.blood  translate_block + Tier-0 lowering                        [spine]
src/translate/int.blood  integer ALU, mul/div, shifts, bit ops, cmov/setcc, lea    [W1-6]
src/translate/flags.blood lazy EFLAGS state machine + materialization              [W1-7]
src/translate/mem.blood  effective address, loads/stores, TSO, push/pop, FS/GS     [W1-8]
src/translate/sse.blood  SSE/AVX lowering to NEON                                  [W1-9]
src/translate/control.blood jmp/jcc/call/ret/loop, chaining, IBTC, epilogue        [W1-10]
src/runtime/cpu.blood    Cpu layout + accessors                                    [spine]
src/runtime/jitmem.blood MAP_JIT alloc, W^X, icache flush, raw call                [spine]
src/runtime/cache.blood  ring-buffer code cache, block alloc, eviction             [W1-11]
src/runtime/meta.blood   SoA block metadata, RIP→host-PC table, hotness            [W1-11]
src/runtime/exec.blood   run loop for the slice                                    [W1-11 extends]
src/loader/elf.blood     ELF64 parse, PT_LOAD map, stack/auxv, entry               [W1-12]
src/syscall/linux.blood  x86-64 Linux syscall → host bridge                        [W1-12]
src/loader/pe.blood      PE32+ parse, sections, imports, relocs, TEB/PEB           [W1-13]
src/win32/*.blood        kernel32/ntdll/ucrt surface, SEH, sync                    [W1-14]
src/thunk/abi.blood      SysV AMD64 + MS x64 → AAPCS64 thunk generator             [W1-15]
src/opt/*.blood          Tier-2 optimizer                                          [W1-16]
src/gfx/*.blood          DirectX → DXVK/VKD3D-Proton → Vulkan/MoltenVK             [W1-19]
tests/differential/      x86-64 corpus + runner vs oracle                          [W1-17]
tests/fuzz/              std.Tape fuzzers                                          [W1-17]
verify/*.blood           verify.spec models                                        [W1-17]
bench/*                  fib, matmul, sha256, zstd/echo, emit throughput, RSS      [W1-18]
tools/                   oracle runner, cross-compile, bench scripts               [W0-2]
docs/…                   SPEC, PERFORMANCE, decisions/, NOTES, ISA/ARM64/SYSCALLS   [spine]
skills/blood/            copy of the Blood 0.0.21 skill (examples excluded from load via
                         package.blood `unloaded: ["skills/**"]`)
```

Each file declares its own namespace (`lysis.isa.x86`, `lysis.ir`, `lysis.emit.arm64`,
`lysis.decode`, `lysis.translate`, `lysis.runtime`, `lysis.ffi`, …). Blood has no imports: use
fully qualified paths across namespaces. Seam modules use e.g. `namespace lysis.decode.legacy`.

## Frozen register map

| Guest x86-64 | ARM64 | | Guest x86-64 | ARM64 |
|---|---|---|---|---|
| RAX | X0 | | R8 | X8 |
| RCX | X1 | | R9 | X9 |
| RDX | X2 | | R10 | X10 |
| RBX | X3 | | R11 | X11 |
| RSP | X4 | | R12 | X12 |
| RBP | X5 | | R13 | X13 |
| RSI | X6 | | R14 | X14 |
| RDI | X7 | | R15 | X15 |

- Scratch: `X16`, `X17` (IP0/IP1). Do **not** touch `X18` (Apple reserved) or `X19..X27`
  (callee-saved for the Blood caller) unless saved/restored.
- `X28` = pointer to `Cpu.words[0]` for the whole block. `X29/X30/SP` = host frame.
- `XMM0..15` → `V0..V15`; YMM upper 128 bits → `V16..V31` (paired `V_i` / `V_{16+i}`). A
  lowering that needs a vector scratch under AVX2 uses a documented spill slot in `Cpu`; never
  repurpose a live guest register.
- Helper calls (rare, slow paths only) flush guest GPRs to `Cpu` before and reload after; block
  boundaries always sync.
- Guest `RSP` (`X4`) is a real pointer into guest-mapped memory (the runtime supplies a stack
  region for snippets; the ELF loader maps the real stack).

## Cpu layout (frozen)

`lysis.runtime.Cpu` is `{ words: [u64; 96] }` (768 bytes, flat, `Copy`). Byte offset of word `N`
is `N * 8`. Emitted code accesses fields with `LDR`/`STR` at these offsets (constants in
`src/runtime/cpu.blood`).

| Words | Byte offset | Field | Accessor |
|---|---|---|---|
| 0..15 | 0..120 | RAX..R15 (guest GPRs) | `Cpu.gpr(c, i)`, `Cpu.set_gpr(mut c, i, v)` |
| 16 | 128 | guest RIP (`OFF_RIP`) | `Cpu.rip`, `Cpu.set_rip` |
| 17 | 136 | materialized x86 RFLAGS | `Cpu.rflags`, `Cpu.set_rflags` |
| 18 | 144 | ARM64 NZCV bits (`OFF_NZCV`) | `Cpu.nzcv`, `Cpu.set_nzcv` |
| 19 | 152 | FS base (`OFF_FS_BASE`) | `Cpu.fs_base`, `Cpu.set_fs_base` |
| 20 | 160 | GS base (`OFF_GS_BASE`) | `Cpu.gs_base`, `Cpu.set_gs_base` |
| 21 | 168 | MXCSR (low 32 bits) | `Cpu.mxcsr`, `Cpu.set_mxcsr` |
| 22 | 176 | syscall pending flag (`OFF_SYSCALL_PENDING`; set to 1 by translated `syscall`) | `Cpu.syscall_pending`, `Cpu.set_syscall_pending` |
| 23 | 184 | reserved | — |
| 24..55 | 192..447 | XMM0..15 (2 words = low/high 64-bit lanes each) | `Cpu.xmm_lo/hi`, `Cpu.set_xmm_lo/hi` |
| 56..87 | 448..703 | YMM upper 128 bits for YMM0..15 (2 words each) | `Cpu.ymm_hi_lo/hi` |
| 88 | 704 | lazy flags kind (`FLAGS_NONE=0`, ADD=1, SUB=2, LOGIC=3, INC=4, DEC=5, CMP=6, TEST=7) | `Cpu.flags_kind` |
| 89 | 712 | lazy flags result | `Cpu.set_flags` |
| 90 | 720 | lazy flags lhs | |
| 91 | 728 | lazy flags rhs | |
| 92 | 736 | x87 TOP (low 3 bits) | `Cpu.x87_top` |
| 93..95 | 744..767 | reserved scratch for the flags seam (W1-7); never touched by the spine block ABI | — |

`Cpu.new()` returns the zeroed state. `size_of<Cpu>() == 768`.

## IR contract (frozen)

All types live in `src/ir/insn.blood` (namespace `lysis.ir`) and `src/isa/x86.blood`
(namespace `lysis.isa.x86`). No heap allocation anywhere in this contract.

### `lysis.isa.x86`

- `enum XReg { Rax, Rcx, Rdx, Rbx, Rsp, Rbp, Rsi, Rdi, R8, R9, R10, R11, R12, R13, R14, R15 }`,
  `XReg.code(r) -> u64`, `XReg.from_code(c) -> Option<XReg>`.
- `type Xmm = u64 where self <= 15`, `type Ymm = u64 where self <= 15`.
- `enum Segment { None, Es, Cs, Ss, Ds, Fs, Gs }`, `Segment.code(s) -> u8`.
- `struct MemOperand { base: XReg, index: XReg, has_index: bool, scale: u8, disp: i64,
  seg: Segment, size: u8, rip_rel: bool }`. `scale` is the raw SIB field (0=1, 1=2, 2=4, 3=8);
  `size` is the access width in bytes; when `rip_rel` is true the displacement is relative to the
  end of the instruction (`rip + len + disp`).
- `enum Operand { Reg(XReg), Xmm(Xmm), Ymm(Ymm), Mem(MemOperand), Imm(i64), Rel(i64), X87(u8), None }`.
- `enum CondCode { O, No, B, Ae, E, Ne, Be, A, S, Ns, P, Np, L, Ge, Le, G }` (the low nibble of
  Jcc/CMOVcc/SETcc opcodes), `CondCode.from_code(c: u8) -> CondCode`, `CondCode.code(c) -> u8`.
- `struct Prefix { rex: u8, op_size: u8, addr_size: u8, rep: u8, seg: Segment, lock: bool,
  vex: u8, map: u8, pp: u8, w: bool, l: u8, vvvv: u8, zero_upper: bool }`, `Prefix.none()`,
  `Prefix.rex_w/rex_r/rex_x/rex_b(p)`. `op_size` is the effective operand width in bytes (1, 2,
  4, 8); `vex` is 0 for legacy, 2/3 for VEX2/VEX3, 4 for EVEX.

### `lysis.ir`

- `enum OpKind` — payload-free x86 mnemonic tags (368 variants: `Mov`, `Add`, `Cmp`, `Jcc`,
  `Call`, `Ret`, `Movaps`, `Vfmadd231ps`, `Fld`, …). Decoders pick the variant; operand roles
  live in `ops`. Extending the enum is a spine change requested by the seam.
- `struct Insn { len: u8, nops: u8, src_size: u8 = 0, op: OpKind, cc: CondCode, prefix: Prefix,
  ops: [Operand; 4], imm: i64, disp: i64, rip: u64 }` — flat, `Copy`, 144 bytes.
  - `ops[0..nops]` are filled in; the rest are `.None`.
  - Binary ALU/mov convention: `ops[0]` = destination (r/m or reg per encoding), `ops[1]` =
    source. `Cmp`/`Test` use `ops[0]` and `ops[1]` as the two compared operands.
  - Relative branches (`Jmp`/`Jcc`/`Call` with `.Rel` operand): `ops[0] = .Rel(rel)` and `imm =
    rel`, where `rel` is signed and relative to the end of the instruction:
    `target = insn.rip + insn.len + rel`.
  - `cc` holds the condition for `Jcc`, `Cmov`, `Setcc`, `Loopcc`.
  - `src_size` holds the source width for `Movzx`/`Movsx`/`Movsxd` (1, 2 or 4); 0 otherwise.
- `enum DecodeErrorKind { Truncated, BadPrefix, InvalidOpcode, Unsupported, TooLong }`.
- `struct DecodeError { kind: DecodeErrorKind, at: u8 }`.
- `enum DecodeResult { Ok(Insn), Err(DecodeError) }`.
- `enum EndKind { Fallthrough, Jump(u64), Branch(target: u64, fallthrough: u64), Call(target:
  u64, return_to: u64), Ret, Halt }` (written without names in source; positional order as
  listed: `Branch(target, fallthrough)`, `Call(target, return_to)`).
- `struct Block { guest_rip: u64, code_len: u32, insn_count: u16, end: EndKind }`.

### Decode entry point

```blood
// namespace lysis.decode, src/decode/mod.blood
pub fn decode_one(code: [u8], rip: u64) -> lysis.ir.DecodeResult
```

`code` is the byte slice starting at `rip`; `Insn.len` is the instruction length. The Tier-0
decoder in `decode/mod.blood` handles the subset in `docs/ISA-MATRIX.md`. Wave-1 decoder seams
add their tables and call them from `decode_one` (via a spine change or by making `decode_one`
delegate to `lysis.decode.legacy.decode_one` once W1-1 lands).

## Translation contract

```blood
// namespace lysis.translate, src/translate/mod.blood
pub enum TranslateError { Decode(lysis.ir.DecodeError), Unsupported(lysis.ir.OpKind), BufferFull, NoTerminator }
pub enum BlockResult { Ok(lysis.ir.Block), Err(TranslateError) }   // Copy
pub fn translate_block(code: [u8], rip: u64, buf: mut lysis.emit.CodeBuf) -> BlockResult
```

- `code` is the slice of guest bytes beginning at `rip` (the runtime slices guest memory, or a
  snippet slice in tests). `buf` is cleared and filled with ARM64 bytes; `Block.code_len` is
  `buf.len()`.
- Decodes instructions until a terminator (`Jmp`, `Jcc`, `Call`, `Ret`, `Hlt`) or returns
  `Err(NoTerminator)` if the slice runs out first; returns `Err(BufferFull)` when a block would
  exceed the 4 KiB `CodeBuf`.
- `Block.end` records the terminator: `Jump(target)`, `Branch(target, fallthrough)`,
  `Call(target, return_to)`, `Ret`, `Halt`.

### Block ABI (frozen)

The block is called as `fn(target: u64, state: *mut u64) -> next_rip: u64` via
`lysis.ffi.Jit.call_indirect`; AAPCS64 passes `state` in `X0` (`X1` is the slice length).

- **Prologue**: save the caller's callee-saved `X28` on the host stack (`STR X28, [SP, #-16]!`,
  preserving 16-byte alignment); `X28 = X0`; load `X0..X15` from `[X28, #i*8]`; `LDR X17,
  [X28, #OFF_NZCV]`, `MSR NZCV, X17`.
- **Epilogue**: store `X0..X15` to `Cpu`; `MRS X17, NZCV` + store to `[X28, #OFF_NZCV]`; store
  next RIP to `[X28, #OFF_RIP]` **and** to `X0`; restore the caller's `X28` (`LDR X28, [SP],
  #16`); `RET` to the runtime caller. `X29`/`X30` are never touched.
- Every terminator sets `X16` = next guest RIP and branches to the single shared epilogue.
  `next_rip == 0` is the halt sentinel (`lysis.runtime.HALT_RIP`).
- Guest `ret`: `LDR X16, [X4], #8` (pop guest return address). Guest `call rel`: `STR X16,
  [X4, #-8]!` with `X16` = return RIP, then `X16` = target. Guest stack lives in guest memory;
  the snippet runtime supplies a 4 KiB stack with a `0` sentinel.
- Guest `jcc`: `X16 = fallthrough`; `B.cond taken`; `B epilogue`; `taken: X16 = target`; falls
  through to the epilogue. The condition is the ARM64 condition from `Cond.of_x86(cc)`.

### Flags (Tier 1)

- Flag-setting integer ops emit ARM64 `ADDS`/`SUBS`/`ANDS` so NZCV is live inside the block.
  x86 CF is the inverse of ARM C after `SUBS`, hence `B→CC`, `AE→CS`, `BE→LS`, `A→HI`,
  `L→LT`, `GE→GE`, `LE→LE`, `G→GT`, `O→VS`, `NO→VC`, `S→MI`, `NS→PL`, `E→EQ`, `NE→NE`.
- `OR`/`XOR` are followed by `ANDS XZR, Xd, Xd` (result N/Z, clears C/V) to match x86 flags.
- NZCV is saved to `Cpu.words[18]` and restored at block entry, so flags flow across blocks.
- Parity (`P`/`NP`) and arithmetic flags (`AF`) are not in NZCV: `Cond.of_x86` returns `None`
  for parity conditions and the Tier-1 translator reports `Unsupported`. The lazy-EFLAGS seam
  (`translate/flags.blood`, W1-7) owns the full x86 EFLAGS state in `Cpu.words[88..91]` and may
  materialize `RFLAGS` into `Cpu.words[17]`.
- Known Tier-1 limitations to fix in the seam: `inc`/`dec` do not preserve CF; `imul`/shift
  CF/OF are approximated; 8/16-bit ALU is not translated; `not`, `syscall`, indirect `jmp`/
  `call`, `leave` return `Unsupported`.

## Wave-1 seam stubs and dispatch (frozen)

Each Wave-1 seam owns exactly one file and fills in the marked stub; the spine's Tier-0
implementation stays as the fallback so every seam can land independently without conflicts.

### Decode seams

`src/decode/mod.blood` (spine) routes:

```blood
pub fn decode_one(code: [u8], rip: u64) -> lysis.ir.DecodeResult
// code[0] is 0xC4 (VEX3), 0xC5 (VEX2) or 0x62 (EVEX) -> lysis.decode.vex.decode_vex(code, rip);
// if that returns Some(result) return it; otherwise fall through to decode_legacy.
// Everything else -> lysis.decode.legacy.decode_legacy(code, rip).
```

| File | Namespace | Stub signature (return `.None` until implemented) |
|---|---|---|
| `src/decode/legacy.blood` | `lysis.decode.legacy` | `pub fn decode_legacy(code: [u8], rip: u64) -> lysis.ir.DecodeResult` (W1-1; working Tier-0 body) |
| `src/decode/vex.blood` | `lysis.decode.vex` | `pub fn decode_vex(code: [u8], rip: u64) -> Option<lysis.ir.DecodeResult>` (W1-2) |
| `src/decode/sse.blood` | `lysis.decode.sse` | `pub fn decode_sse(code: [u8], rip: u64, prefix: lysis.isa.x86.Prefix, map: u8, opcode: u8, pos: u64) -> Option<lysis.ir.DecodeResult>` (W1-3) |
| `src/decode/x87.blood` | `lysis.decode.x87` | `pub fn decode_x87(code: [u8], rip: u64, opcode: u8, pos: u64) -> Option<lysis.ir.DecodeResult>` (W1-4) |

Hooks in `decode_legacy`: opcodes `0xD8..0xDF` call `decode_x87(code, rip, opcode, pos)` with
`pos` = offset after the opcode byte; `0x0F` maps call `decode_sse` **before** the legacy 0F
table, with `map` 0 = 0F, 1 = 0F 38, 2 = 0F 3A and `pos` = offset of the first byte after the
opcode byte (for map 1/2 the opcode is the byte after `0x38`/`0x3A`). If a hook returns `Some`,
that result is returned.

### Translate seams

`src/translate/mod.blood` (spine) exposes:

```blood
@derive(Copy)
pub struct TrState {
    pub terminated: bool
    pub end: lysis.ir.EndKind
    pub has_exit: bool
    pub exit_at: u64
    pub has_cond: bool
    pub cond_at: u64
    pub cond: lysis.isa.arm64.Cond
    pub cond_target: u64
}
```

Dispatch order inside `translate_block` for each decoded instruction (first seam returning
`true` wins; if all are false the spine's Tier-0 `emit_insn` fallback runs, and its error is
returned):

1. `lysis.translate.syscall.translate_syscall(insn, mut buf, mut st) -> bool` — `syscall` (0F 05), sets Cpu word 22 and exits the block with next RIP = `insn.rip + insn.len`
2. `lysis.translate.control.translate_control(insn, mut buf, mut st) -> bool` — W1-10
3. `lysis.translate.int.translate_int(insn, mut buf) -> bool` — W1-6
4. `lysis.translate.mem.translate_mem(insn, mut buf) -> bool` — W1-8
5. `lysis.translate.sse.translate_sse(insn, mut buf) -> bool` — W1-9
6. spine `emit_insn` fallback (Tier-0)

The block prologue also calls `lysis.translate.sse.emit_v_prologue(mut buf)` (loads XMM/YMM
state into V0–V31 after the GPR prologue) and the epilogue calls
`lysis.translate.sse.emit_v_epilogue(mut buf)` (stores V0–V31 back) before the GPR stores.
Terminator branches target the start of `emit_v_epilogue`.

`src/translate/mem.blood` also provides the working Tier-0 memory helpers (plain LDR/STR; W1-8
adds TSO ordering):

```blood
pub fn emit_ea(mut b: lysis.emit.CodeBuf, m: lysis.isa.x86.MemOperand, rip: u64, len: u8, out: lysis.isa.arm64.ArmReg) -> ()
pub fn emit_load(mut b: lysis.emit.CodeBuf, m: lysis.isa.x86.MemOperand, rip: u64, len: u8, out: lysis.isa.arm64.ArmReg, size: u8, signed: bool) -> ()
pub fn emit_store(mut b: lysis.emit.CodeBuf, m: lysis.isa.x86.MemOperand, rip: u64, len: u8, src: lysis.isa.arm64.ArmReg, size: u8) -> ()
```

`emit_load` with `signed = true` sign-extends 8/16-bit loads into the 32-bit lane
(`sxtb_w`/`sxth_w`); callers extending to 64 bits apply `sxtw_x` themselves.

### Flags seam (`src/translate/flags.blood`, namespace `lysis.translate.flags`, W1-7)

```blood
pub fn record(mut b: lysis.emit.CodeBuf, kind: u8, result: lysis.isa.arm64.ArmReg, lhs: lysis.isa.arm64.ArmReg, rhs: lysis.isa.arm64.ArmReg, width: u8) -> ()
pub fn eval_cond(mut b: lysis.emit.CodeBuf, cc: lysis.isa.x86.CondCode, out: lysis.isa.arm64.ArmReg) -> ()
pub fn store_rflags(mut b: lysis.emit.CodeBuf) -> ()
pub fn load_rflags(mut b: lysis.emit.CodeBuf) -> ()
pub fn materialize_nzcv(mut b: lysis.emit.CodeBuf) -> ()
pub fn is_nzcv_cond(cc: lysis.isa.x86.CondCode) -> bool
```

Tier-1 behaviour: `record` is a no-op (NZCV is already live); `eval_cond` emits
`cset_w out, cond` from NZCV (`mov_imm_w out, 0` for parity conditions); `store_rflags` /
`load_rflags` sync NZCV with `Cpu.words[18]` (`MRS`/`STR` and `LDR`/`MSR` with X17/X28);
`materialize_nzcv` is a no-op; `is_nzcv_cond` answers whether `Cond.of_x86` maps the condition.

## CodeBuf (frozen)

`src/emit/buf.blood`, namespace `lysis.emit`:

```blood
pub const BUF_CAP: u64 = 4096
pub struct CodeBuf { bytes: [u8; 4096], len: u64 }
pub fn CodeBuf.new() -> CodeBuf
pub fn CodeBuf.len(b) -> u64            / .remaining(b) -> u64 / .clear(mut b) / .truncate(mut b, at)
pub fn CodeBuf.byte_at(b, i) -> u8
pub fn CodeBuf.emit8(mut b, v: u8) / .emit32(mut b, w: u32) / .emit64(mut b, v: u64)
pub fn CodeBuf.read_u32(b, off) -> u32 / .write_u32(mut b, off, w)
pub fn CodeBuf.copy_to(b, mut out: [u8])
pub fn CodeBuf.word(b, at) -> u32 / .set_word(mut b, at, w)
```

`emit32`/`emit8` are silently no-ops once the buffer is full; translators check `remaining()`
before emitting (the Tier-1 translator requires ≥ 512 bytes free per instruction).

## ARM64 emitters (frozen names)

`src/emit/arm64.blood`, namespace `lysis.emit.arm64`. Every function takes `mut b:
lysis.emit.CodeBuf` first, followed by `ArmReg` (or `VReg`) operands from `lysis.isa.arm64`
(`ArmReg`/`VReg` are `u64 where self <= 31`; `r(n)`, `sp()`, `xzr()` construct them; `Cond`
values: `Eq, Ne, Cs, Cc, Mi, Pl, Vs, Vc, Hi, Ls, Ge, Lt, Gt, Le, Al, Nv`).

- **Moves**: `movz_x/w`, `movk_x/w`, `mov_imm_x`, `mov_imm_w`, `mov_reg_x/w`, `mvn_x/w`.
- **Add/sub**: `add_imm_x/w`, `sub_imm_x/w`, `adds_imm_x/w`, `subs_imm_x/w`, `add_reg_x/w`,
  `add_reg_lsl_x`, `adds_reg_x/w`, `sub_reg_x/w`, `subs_reg_x/w`, `cmp_reg_x/w`, `cmp_imm_x/w`.
- **Logical**: `and_reg_x/w`, `ands_reg_x/w`, `orr_reg_x/w`, `eor_reg_x/w`, `tst_reg_x/w`.
- **Load/store**: `ldr_x`, `str_x`, `ldr_w`, `str_w`, `ldrb_w`, `strb_w`, `ldrh_w`, `strh_w`,
  `ldur_x`, `stur_x`, `ldr_x_pre`, `str_x_pre`, `ldr_x_post`, `str_x_post`, `ldr_x_reg`,
  `str_x_reg`.
- **Extend**: `uxtb_w`, `uxth_w`, `sxtb_w`, `sxth_w`, `sxtw_x`, `uxtw_x`.
- **Branches**: `b_here(b, byte_delta)`, `bl_here`, `b_cond_here(b, cond, byte_delta)`,
  `b_patch(b, at, target)`, `bl_patch`, `b_cond_patch(b, at, cond, target)`, `cbz_x_here`,
  `cbnz_x_here`, `br`, `blr`, `ret_default`, `ret_reg`.
- **Select/arith**: `csel_x/w`, `cset_x/w`, `madd_x/w`, `mul_x/w`, `udiv_x/w`, `sdiv_x/w`.
- **Shifts**: `lsl/lsr/asr_imm_x/w`, `lsl/lsr/asr_reg_x/w`.
- **System/TSO**: `mrs_nzcv`, `msr_nzcv`, `ldar_x/w`, `stlr_x/w`, `dmb_ish`, `dmb_ishld`,
  `dmb_ishst`, `dsb_ish`, `isb`, `nop`, `brk_zero`.

`Cond.of_x86(cc: u8) -> Option<Cond>` maps an x86 condition code; `Cond.invert(c)` gives the
negation for `cset`. W1-5 extends this file with FP/SIMD/NEON, more addressing modes and LSE
atomics, keeping existing names and semantics stable.

## Runtime (frozen)

`src/runtime/jitmem.blood`, namespace `lysis.runtime` (the only file besides `src/ffi/` that
uses `std.Unsafe`):

```blood
pub struct Region { base: u64, len: u64 }
pub fn page_len(size: u64) -> u64
pub fn alloc_code(size: u64) -> Option<Region> needs { lysis.ffi.Libc }   // PROT_RWX, MAP_JIT
pub fn alloc_data(size: u64) -> Option<Region> needs { lysis.ffi.Libc }   // PROT_RW
pub fn free_region(region: Region) needs { lysis.ffi.Libc }
pub fn write_code_buf(region: Region, off: u64, b: lysis.emit.CodeBuf) needs { lysis.ffi.Libc, std.Unsafe }
pub fn call_block(region: Region, off: u64, mut cpu: Cpu) -> u64 needs { lysis.ffi.Jit, std.Unsafe }
pub fn write_u64(region, off, v) / read_u64(region, off) -> u64 / write_byte(region, off, v) needs { std.Unsafe }
```

`write_code_buf` toggles `pthread_jit_write_protect_np(0)`, copies, toggles `(1)` and calls
`sys_icache_invalidate`. `MAP_JIT = 0x800`, `MAP_PRIVATE_ANON = 0x1002`, `PROT_RWX = 7`.

`src/runtime/exec.blood` (Tier-0 slice loop; W1-11 replaces it with cache/meta/IBTC):

```blood
pub const HALT_RIP: u64 = 0
pub struct RunResult { ok: bool, steps: u64, code_bytes: u64, fault: u8 }   // faults 0..6
pub fn run_snippet(code: [u8], base_rip: u64, mut cpu: Cpu, max_steps: u64) -> RunResult
    needs { lysis.ffi.Libc, lysis.ffi.Jit, std.Unsafe }
```

The Tier-0 loop keeps a fixed 32-slot `{ rip, off, used }` table over a 64 KiB code region and a
64 KiB buffer; it re-translates a block on first entry and calls it via `call_block` until the
returned next RIP is the halt sentinel, or until `max_steps`. If `cpu.gpr(4) == 0`, it allocates
a 4 KiB guest stack and writes a `0` return sentinel at `stack.base + 2048`.

## Code cache and metadata (plan for W1-11)

- One `mmap(MAP_JIT)` region, default 16 MiB: split into a code ring (e.g. 12 MiB) and metadata
  (SoA arrays, fixed capacity, e.g. 65,536 block slots).
- Block slot: `guest_rip: u64`, `host_pc: u64`, `code_len: u32`, `hotness: u32`, `gen: u8`,
  `flags: u8`.
- Lookup: open-addressed hash table keyed by `guest_rip`, probed with `std.simd.u32x8` over split
  low/high `u32` columns (no `u64x4` helper exists in Blood 0.0.21) or `std.simd.u8x32` over
  bytes (32 slots per vector step).
- Eviction: generational — when the code ring wraps, bump generation, clear metadata for the
  evicted generation, reset the write pointer. No heap growth.
- Chaining: direct `B` patched in place (cache ≤ 16 MiB, always in ±128 MiB range). Indirect:
  lock-free IBTC SoA table (guest RIP → host PC) probed inline.

## Invariants (all seams)

1. **No `std.Unsafe`** outside `src/ffi/` and `src/runtime/jitmem.blood`.
2. **No heap allocation** in `decode_one`, `translate_block`, the emitter, or the block runtime
   path: fixed arrays and flat `Copy` values only.
3. **Refined indices**: ARM64 register indices are `ArmReg`/`VReg`; immediates are masked to
   their field width in emitters.
4. **No writes to X18 / X19–X27** in emitted blocks unless saved and restored.
5. **Every block exits through the epilogue** with GPRs + NZCV + RIP synced to `Cpu` and next
   RIP in `X0`.
6. **TSO**: cross-thread shared accesses lower to `LDAR`/`STLR` (+ `DMB ISH` where an x86
   fence is needed). Never use a privileged sysctl.
7. **No `let mut`** (locals are mutable until borrowed); one statement per line; `grain` names
   in `snake_case`, types/opcodes in `UpperCamelCase`.
8. **Contributor rule**: `Timmy6942025 <timothy.thomas2011@hotmail.com>` is the only
   contributor; unset `CAPY_GIT_CO_AUTHOR` before committing; open PRs with
   `pr_create({ author: "user", ... })`.

## Definition of done for the spine (Wave 0)

1. Repo skeleton + `skills/blood/` + `docs/SPEC.md` + `docs/PERFORMANCE.md` + `README.md` +
   repo `AGENTS.md` pushed to `main` as Timmy6942025 only. ✅
2. `blood test` passes; `blood build` produces `lysis`. ✅
3. Runnable vertical slice: hand-written x86-64 bytes (`mov eax, 42; ret`, plus `mov`, `add`,
   `sub`, `cmp`, `jcc`, `jmp`, `call`, `ret`, a loop) go through decode → translate → ARM64
   emit → MAP_JIT → `@indirect` call. ✅ (11 tests, see `tests/spine_tests.blood`)
4. `docs/SPEC.md` lists every module, the frozen register map, `Insn`/`Operand`/`OpKind`,
   `Cpu` layout, `CodeBuf`, emitters and ownership table. ✅


## Syscall run loop and CLI

`lysis.runtime.run_elf(mut rt: Runtime, mut cpu: Cpu, mut st: lysis.syscall.SyscallState, max_steps: u64) -> RunResult`
needs `{ lysis.ffi.Libc, lysis.ffi.Jit, std.Unsafe, lysis.syscall.Host }`: runs blocks from
`cpu.rip()` like `run_in`, and after each block call, when `Cpu.words[22]` (`syscall_pending`)
is non-zero it clears the word and calls `lysis.syscall.dispatch_from_cpu(mut st, mut cpu)`;
it stops when `SyscallState.is_exited(st)`, on `HALT_RIP`, or at `max_steps`.

CLI (`src/main.blood`):

- `lysis run <x86-64-elf> [args...]` — `load_elf` → `init_cpu` → `Runtime.open` →
  `SyscallState.new` → `run_elf`; exits with the guest's exit code.
- `lysis --bench-emit <corpus> [--iters N]` — prints
  `lysis.bench.emit_bench.format_line(measure(corpus, iters))`.
- `lysis` (no args) — the built-in `mov eax, 42; ret` snippet demo.
