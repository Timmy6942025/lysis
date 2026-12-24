# lysis

Universal x86-64 → ARM64 dynamic binary translator and compatibility runtime, written in [Blood](https://blood-lang.org) 0.0.21.

`lysis` runs x86-64 Linux ELF64 and Windows PE32+ binaries natively on ARM64 (Apple Silicon macOS first, Linux ARM64 second) by decoding x86-64 machine code and emitting ARM64 machine code at run time into a MAP_JIT code cache.

## Status

Wave 0 skeleton + contract: the decoder, translator, ARM64 emitter and runtime are being built seam by seam by the crew. The current vertical slice decodes a small hand-written x86-64 subset (`mov`, `add`, `sub`, `cmp`, `jcc`, `jmp`, `call`, `ret`, …), emits ARM64 into MAP_JIT memory and executes it through the `@indirect` FFI op.

## Build and test

```sh
export PATH="$HOME/.blood/bin:$PATH"
blood test            # inner loop
blood check           # typecheck + ownership
blood lint            # lints
blood build           # builds ./lysis, runs the demo snippet
./lysis
```

No `sudo`. Blood 0.0.21, macOS 15+ arm64 (Apple Silicon).

## Layout

| Path | What |
|---|---|
| `package.blood` | root package `lysis`, FFI symbol allow-list |
| `src/ffi/libc.blood` | extern C services (`mmap`, `pthread_jit_write_protect_np`, …) and the `@indirect` call op |
| `src/isa/` | guest (`x86`) and host (`arm64`) ISA value types |
| `src/ir/insn.blood` | `Insn`, `Operand`, `OpKind`, decode results |
| `src/decode/` | x86-64 decoders (legacy, VEX/EVEX, SSE, x87) |
| `src/translate/` | x86-64 → ARM64 lowering (integer, flags, memory, SSE, control flow) |
| `src/emit/` | ARM64 encoders and the fixed-capacity `CodeBuf` |
| `src/runtime/` | `Cpu` state layout, MAP_JIT allocator, cache and execution loop |
| `src/loader/`, `src/syscall/`, `src/win32/`, `src/thunk/`, `src/gfx/`, `src/opt/` | loaders, ABI thunks, Tier-2 optimizer |
| `tests/`, `bench/`, `tools/` | tests, benchmark harnesses, tooling |
| `docs/SPEC.md` | the frozen architecture contract every seam builds against |
| `docs/PERFORMANCE.md` | Gate-1 metrics log |
| `docs/decisions/` | architecture decision records |
| `skills/blood/` | copy of the Blood 0.0.21 skill; read it before writing any `.blood` |

## Rules

See [AGENTS.md](AGENTS.md) and [docs/SPEC.md](docs/SPEC.md).

- Contributor: `Timmy6942025` only. No bot co-authors.
- Zero uses of `std.Unsafe` outside `src/ffi/` and `src/runtime/jitmem.blood`.
- No heap allocation in decode / translate / emit hot paths.
- `where` refinement types for ARM64 register indices and immediates.
- TSO via explicit `LDAR` / `STLR` / `DMB`; no privileged sysctl.
