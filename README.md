# lysis

Universal x86-64 → ARM64 dynamic binary translator and compatibility runtime, written in [Blood](https://blood-lang.org) 0.0.21.

`lysis` runs x86-64 Linux ELF64 and Windows PE32+ binaries on ARM64 hosts by decoding x86-64 machine code and emitting ARM64 machine code at run time into a JIT code cache.

## Host platform matrix

| Host | JIT memory / W^X | Status |
|---|---|---|
| macOS arm64 (Apple Silicon) | `mmap(MAP_JIT)` + `pthread_jit_write_protect_np`, `sys_icache_invalidate` | **Verified on-device** (M4 Pro, macOS 27.2.1) |
| Linux arm64 | `mmap(PROT_READ|WRITE|EXEC)` anonymous mapping + `__builtin___clear_cache` | Code path implemented and built; runtime not yet verified on Linux hardware |
| Windows arm64 | `VirtualAlloc(PAGE_EXECUTE_READWRITE)` + `FlushInstructionCache` | Backend code path present; Blood 0.0.21 has no Windows target yet, so not buildable/verified |
| ARMv8.0-A baseline (no LSE, RCpc, AES/SHA2) | JIT atomics gated on `HWCAP_ATOMICS` with LL/SC fallback; C shims compiled with the `LYSIS_ARM64_BASELINE` target attribute; build with `tools/build_baseline.sh` (`BLOOD_CPU=generic+simd`) so `libblood_rt` avoids LSE/RCpc. Verify with `tools/check_armv8_baseline.sh` and `LYSIS_FORCE_NO_LSE=1 blood test tests/translate_mem_tests.blood`. | Supported |

Guest binary support: Linux ELF64 (static/dynamic) and Windows PE32+ (user-mode) are the supported guest formats; the host ABI is always ARM64.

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

No `sudo`. Blood 0.0.21. Host backends: macOS arm64 is verified; Linux arm64 and Windows arm64 paths exist in `src/ffi/host_platform.c`. See `docs/TOOLCHAIN.md` for the platform matrix and `docs/HOST-PORTABILITY.md` for the host portability audit and prioritized Linux/Windows arm64 work.

Baseline (ARMv8.0-A) build: plain `blood build` on macOS passes `-mcpu=apple-m1` to clang, so `libblood_rt` and Blood-compiled code can contain ARMv8.1+/v8.3 instructions (LSE atomics, RCpc loads). To produce a binary that runs on ARMv8.0-A hosts:

```sh
tools/build_baseline.sh          # BLOOD_CPU=generic+simd blood build, then the baseline check
tools/check_armv8_baseline.sh    # disassemble ./lysis and flag anything beyond ARMv8.0-A
LYSIS_FORCE_NO_LSE=1 blood test tests/translate_mem_tests.blood   # exercise the LL/SC fallback
```

The C shims (`src/ffi/win_mem.c`, `src/ffi/dyn_glue.c`) apply `LYSIS_ARM64_BASELINE` (`src/ffi/arm64_baseline.h`) so their atomics compile to `LDAR`/`STLR` and `LDAXR`/`STLXR` loops regardless of the compiler's default `-mcpu`.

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
| `docs/HOST-PORTABILITY.md` | host portability audit (Linux arm64, Windows arm64) |
| `docs/decisions/` | architecture decision records |
| `skills/blood/` | copy of the Blood 0.0.21 skill; read it before writing any `.blood` |

## Rules

See [AGENTS.md](AGENTS.md) and [docs/SPEC.md](docs/SPEC.md).

- Contributor: `Timmy6942025` only. No bot co-authors.
- Zero uses of `std.Unsafe` outside `src/ffi/` and `src/runtime/jitmem.blood`.
- No heap allocation in decode / translate / emit hot paths.
- `where` refinement types for ARM64 register indices and immediates.
- TSO via explicit `LDAR` / `STLR` / `DMB`; no privileged sysctl.
