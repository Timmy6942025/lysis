# lysis

Universal x86-64 → ARM64 dynamic binary translator and compatibility runtime, written in [Blood](https://blood-lang.org) 0.0.25.

`lysis` runs x86-64 Linux ELF64 and Windows PE32+ binaries on ARM64 hosts by decoding x86-64 machine code and emitting ARM64 machine code at run time into a JIT code cache.

## Host platform matrix

| Host | JIT memory / W^X | Status |
|---|---|---|
| macOS arm64 (Apple Silicon) | `mmap(MAP_JIT)` + `pthread_jit_write_protect_np`, `sys_icache_invalidate` | **Verified on-device** (M4 Pro, macOS 27.2.1) |
| Linux arm64 | anonymous `mmap(PROT_READ\|WRITE\|EXEC)` + `__builtin___clear_cache`; host page/map abstraction in `src/ffi/host_platform.c` | **Compile-verified; runtime unverified** — P0/P1 host portability work (#190, #193); compile-verified with `zig cc -target aarch64-linux-gnu -c` and `blood build --target linux-arm64 --emit ir -o DIR` (88 shards); no Linux arm64 hardware |
| Windows arm64 | `VirtualAlloc`/`VirtualProtect` W^X + `FlushInstructionCache` | **Compile-verified; runtime unverified** — Blood 0.0.25 `windows-arm64` target (`blood build --target windows-arm64 --emit ir -o DIR`, 91 shards); P0 compile fixes (#190); native Win32 window/input + `VK_KHR_win32_surface` backend `src/ffi/gfx_win32.c` and `vulkan-1.dll` routing (#195); compile-verified with `zig cc -target aarch64-windows-gnu -c`; no Windows hardware |
| ARMv8.0-A baseline (no LSE, RCpc, AES/SHA2) | JIT atomics gated on `HWCAP_ATOMICS` with LL/SC fallback; C shims compiled with the `LYSIS_ARM64_BASELINE` target attribute; build with `tools/build_baseline.sh` (`BLOOD_CPU=generic+simd`) so `libblood_rt` avoids LSE/RCpc. Verify with `tools/check_armv8_baseline.sh` and `LYSIS_FORCE_NO_LSE=1 blood test tests/translate_mem_tests.blood`. | **Supported** — baseline build OK (1,268,739 B on `778289e`/Blood 0.0.25, no instructions beyond ARMv8.0-A); normal `./lysis` build has 428 pre-existing beyond-ARMv8.0-A findings (LSE/RCpc/dotprod in `libblood_rt`/Blood code) |

Linux arm64 portability work (#190, #193): `_GNU_SOURCE`, `mcontext_t`, `getentropy`, `st_atim`, Linux soname table, identity clock ids/mmap flags, host page/map abstraction, Linux syscall bridge stat/futex/ioctl/fcntl/open tables, sysconf scaling, glibc shim guards. Windows arm64: Blood 0.0.25 has a `windows-arm64` target; P0 compile fixes (#190) and the native Win32 window/input + `VK_KHR_win32_surface` backend (#195). Neither host has been run on real hardware.

Guest binary support: Linux ELF64 (static/dynamic) and Windows PE32+ (user-mode) are the supported guest formats; the host ABI is always ARM64.

## Status

Gates 1–3 are met, with receipts in [docs/PERFORMANCE.md](docs/PERFORMANCE.md) (latest on main `d8a6fb8`, 2026-12-27):

- **Gate 1**: x86-64 differential 43/43; five benchmarks ~99% of native — bench default 20 reps min 100.08/99.23/98.89% PASS, 100-rep echo pair 99.43%, 50-rep matmul160 pair 99.93%; emit best-of-5 689–708 MB/s; translator RSS ~2 MiB (2.047 MiB delta).
- **Gate 2**: glibc rootfs 9/9 and realbins 55/55; TSO litmus 4/4; AVX2 4/4 (98.3–99.1% of native NEON).
- **Gate 3**: QuakeSpasm timedemo 2057–2296 fps vs native 1915; OpenLara 955–1000 fps vs native ~978; doomgeneric D3D11 69–71 fps vs native 69–71; Linux SDL2/GL/Vulkan and PE D3D11/Vulkan samples produce correct pixels; 150/150 soak runs with 0 crashes. Graphics/game runs use headless mode (`LYSIS_GFX_HEADLESS=1`).

## Build and test

```sh
export PATH="$HOME/.blood/bin:$PATH"
blood test            # inner loop
blood check           # typecheck + ownership
blood lint            # lints
blood build           # builds ./lysis
./lysis               # runs the demo snippet
```

No `sudo`. Blood 0.0.25 (`package.blood` pins `toolchain: "0.0.25"`). Host backends: macOS arm64 is verified; Linux arm64 and Windows arm64 are compile-verified (see the host platform matrix). See `docs/TOOLCHAIN.md` for the platform matrix and `docs/HOST-PORTABILITY.md` for the host portability audit and prioritized Linux/Windows arm64 work.

Main runners (from the repo root):

```sh
tools/bench/run.sh --lysis-bin ./lysis             # Gate-1 native-speed, default 20 reps (--reps N)
tools/bench/emit_throughput.sh --lysis-bin ./lysis # Gate-1 emit throughput, best of 5 runs (--runs N)
tools/bench/rss.sh --lysis-bin ./lysis             # Gate-1 translator RSS
tools/bench/avx2/run.sh --reps 5 --lysis-bin ./lysis   # Gate-2.3 AVX2 vs native NEON
tools/rootfs/run_tests.sh ./lysis                  # Gate-2.1 glibc rootfs
tools/litmus/run.sh --lysis-bin ./lysis            # Gate-2.2 TSO litmus
tools/oracle/run_diff.sh --build --kernels --lysis ./lysis   # Gate-1.1 x86-64 differential
tools/gfx/build_samples.sh                         # build PE graphics samples
LYSIS_GFX_HEADLESS=1 ./lysis run tools/gfx/out/d3d11_scene.exe   # headless PE sample
```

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
| `package.blood` | root package `lysis`, FFI symbol allow-list, Blood 0.0.25 toolchain pin |
| `src/ffi/libc.blood` | extern C services (`mmap`, `pthread_jit_write_protect_np`, …) and the `@indirect` call op |
| `src/ffi/gfx_win32.c` | Windows host window/input and `VK_KHR_win32_surface` backend |
| `src/isa/` | guest (`x86`) and host (`arm64`) ISA value types |
| `src/ir/insn.blood` | `Insn`, `Operand`, `OpKind`, decode results |
| `src/decode/` | x86-64 decoders (legacy, VEX/EVEX, SSE, x87) |
| `src/translate/` | x86-64 → ARM64 lowering (integer, flags, memory, SSE, control flow) |
| `src/emit/` | ARM64 encoders and the fixed-capacity `CodeBuf` |
| `src/runtime/` | `Cpu` state layout, MAP_JIT allocator, cache and execution loop |
| `src/loader/`, `src/syscall/`, `src/win32/`, `src/thunk/`, `src/gfx/`, `src/opt/` | loaders, ABI thunks, Tier-2 optimizer |
| `tests/`, `bench/`, `tools/` | tests, benchmark harnesses, tooling |
| `docs/SPEC.md` | the frozen architecture contract every seam builds against |
| `docs/PERFORMANCE.md` | Gate-1/Gate-2/Gate-3 metrics log |
| `docs/HOST-PORTABILITY.md` | host portability audit (Linux arm64, Windows arm64) |
| `docs/decisions/` | architecture decision records |
| `skills/blood/` | copy of the Blood 0.0.25 skill; read it before writing any `.blood` |

## Rules

See [AGENTS.md](AGENTS.md) and [docs/SPEC.md](docs/SPEC.md).

- Contributor: `Timmy6942025` only. No bot co-authors.
- Zero uses of `std.Unsafe` outside `src/ffi/` and `src/runtime/jitmem.blood`.
- No heap allocation in decode / translate / emit hot paths.
- `where` refinement types for ARM64 register indices and immediates.
- TSO via explicit `LDAR` / `STLR` / `DMB`; no privileged sysctl.
