# lysis — toolchain & execution oracles

Host verified: **macOS 27.2.1 arm64 (Apple M4 Pro)**, no sudo, Apple clang **21.0.0**,
`ld.lld` (`~/.homebrew/bin/ld.lld`), **qemu 11.2.0** (user-level brew), Docker Desktop 29.1.3
(installed; engine did not come up — see "Docker" below), Blood 0.0.26 (`export PATH="$HOME/.blood/bin:$PATH"`; `package.blood` pins `toolchain: "0.0.26"`).

## Host platform matrix

`src/ffi/host_platform.c` is the single host abstraction point:

| Host | Code allocation | W^X / cache maintenance | Verified |
|---|---|---|---|
| macOS arm64 | `mmap(MAP_JIT, RWX)` | `pthread_jit_write_protect_np`, `sys_icache_invalidate` | yes (this device) |
| Linux arm64 | anonymous `mmap` RWX; host page/map abstraction in `src/ffi/host_platform.c` | writable/executable toggles + `__builtin___clear_cache` | compile-verified with the P0/P1 host portability work (#190, #193); runtime unverified — no Linux arm64 hardware |
| Windows arm64 | `VirtualAlloc(PAGE_READWRITE)` + `VirtualProtect` W^X | `VirtualProtect` + `FlushInstructionCache` | compile-verified: Blood 0.0.26 `windows-arm64` target, P0 compile fixes (#190), native Win32 window/input + `VK_KHR_win32_surface` backend `src/ffi/gfx_win32.c` and `vulkan-1.dll` routing (#195); runtime unverified — no Windows hardware |
| ARMv8.0-A baseline | same as host OS | JIT atomics gated on `HWCAP_ATOMICS` with LL/SC fallback; C shims use `LYSIS_ARM64_BASELINE` (`src/ffi/arm64_baseline.h`); build with `tools/build_baseline.sh` (`BLOOD_CPU=generic+simd`) so `libblood_rt` avoids LSE/RCpc; verify with `tools/check_armv8_baseline.sh` and `LYSIS_FORCE_NO_LSE=1` | verified: baseline binary passes the disassembly scan (1,268,738 B on `f2917ba`/Blood 0.0.26), forced fallback suite passes; normal build has 434 pre-existing beyond-ARMv8.0-A findings |

Linux arm64 portability work (#190, #193): `_GNU_SOURCE`, `mcontext_t`, `getentropy`, `st_atim`, Linux soname table, identity clock ids/mmap flags, host page/map abstraction, Linux syscall bridge stat/futex/ioctl/fcntl/open tables, sysconf scaling, glibc shim guards; compile-verified with `zig cc -target aarch64-linux-gnu -c` on the C shims and `blood build --target linux-arm64 --emit ir -o DIR` (88 shards). Windows arm64: Blood 0.0.26 has a `windows-arm64` target (`blood build --target windows-arm64 --emit ir -o DIR`, 91 shards), P0 compile fixes (#190), and the native Win32 window/input + `VK_KHR_win32_surface` backend (#195); compile-verified with `zig cc -target aarch64-windows-gnu -c`. Neither host has been run on real hardware.

Guest support remains Linux ELF64 and Windows PE32+ x86-64 binaries on an ARM64 host.

Everything in this folder runs from the repo root and needs no `sudo`.

## Repo layout (W0-2 handoff landed + reconciled with W1-17/W1-18)

Two differential corpora and two benchmark source sets coexist; they are complementary, not
duplicates. Pick the one that matches the gate you are measuring:

| What | Where | Runner / purpose |
|---|---|---|
| **43-kernel ELF corpus** (W0-2, Gate G1.1 via `lysis run`) | `tests/differential/kernels/`, `tests/differential/expected/` | `tools/oracle/run_diff.sh --kernels --lysis ./lysis --build` (soak the whole translator + loader + syscall bridge end to end against qemu) |
| **49-snippet in-process corpus + 610 decoder vectors** (W1-17) | `tests/differential/corpus/`, `tests/differential/vectors/`, `tests/differential/fixtures/` | `tools/oracle/run_diff.sh --snippets` (runs `tools/oracle/gen_corpus.py`, `gen_vectors.py`, then `blood test tests/differential`) |
| **Gate-1 benchmark suite** (W1-18) | `bench/*.c` (fib, matmul, sha256, zstd, echo), block corpus `bench/corpus/blocks.bin` | `tools/bench/{run,emit_throughput,rss,frame_telemetry}.sh`, built by `tools/bench/build.sh` |
| **Oracle benchmark workloads** (W0-2) | `tests/bench/*.c` (fib, matmul, sha256, echo, noop) | cross-compiled by `tools/cross/cross_build.sh --all`; `noop` is the RSS baseline |

`tools/oracle/run_diff.sh` with no arguments runs both differential checks (snippets, then kernels
if a `lysis` binary is available). `tools/bench/mock_lysis.sh` stands in for the binary: `run`
delegates to qemu, `--bench-emit` accepts either the block corpus file or a directory of ELF files
and prints the W1-18 `lysis-bench-emit:` line.

## TL;DR — which oracle to use

| Target | Oracle | Command | Cost |
|---|---|---|---|
| x86-64 **Mach-O** | **Rosetta 2** | `arch -x86_64 ./prog` (direct `./prog` also works) | ~15 ms/run, zero setup |
| x86-64 **Linux ELF** (what lysis runs) | **qemu-system-x86_64** full-system VM | `tools/oracle/qemu_run.sh prog.elf` | ~1.5–2.5 s/run |
| x86-64 Linux ELF (alternative) | Docker `--platform linux/amd64` | `tools/oracle/docker_run.sh prog.elf` | unavailable at test time |
| Either (auto-dispatch) | `tools/oracle/run_oracle.sh <binary>` | picks by `file(1)` type | — |

Use **Rosetta** while iterating on instruction/flag semantics (compile the same C/asm kernel to
Mach-O), and **qemu** as the canonical oracle for static x86-64 Linux ELF binaries (the lysis
target), and to capture `tests/differential/expected/*.out`.
Both oracles produce byte-identical stdout + exit codes for the full corpus.

## 1. Rosetta 2 (x86-64 Mach-O)

```sh
clang -arch x86_64 -O2 fib.c -o fib_x86      # Mach-O 64-bit x86_64
arch -x86_64 ./fib_x86                       # or just ./fib_x86
```

Verified: `fib.c` printing `fib(40)=102334155`, ~0.19 s user vs ~0.18 s native arm64.
A freestanding `-nostdlib` Mach-O is possible but must still link libSystem and use entry
`__start`; `tools/cross/cross_build.sh` does it automatically:
`-Wl,-e,__start -L"$(xcrun --show-sdk-path)/usr/lib" -lSystem`.

Rosetta 2 ISA notes (measured with `cpuid` + real execution, M4 Pro):
- CPUID leaf 1: SSE4.2=1, AES=1, POPCNT=1, **AVX=0**; leaf 7 is masked to 0 (**AVX2/BMI1/2 report 0**).
- Yet actual **AVX, AVX2, FMA, BMI1, BMI2 (`pext`/`pdep`/`mulx`), SSSE3, SSE4.1/4.2, AES** instructions
  execute correctly under Rosetta on this macOS (verified with real kernels, e.g.
  `gen_avx2`, `bit_bmi`). Do not gate tests on CPUID; test by execution.

## 2. qemu-system-x86_64 (x86-64 Linux ELF) — canonical ELF oracle

Install (user-level brew, no sudo):

```sh
~/.homebrew/bin/brew install qemu        # 11.2.0; openssl@4/ncurses are built from source (~5-10 min)
```

Assets (Alpine netboot kernel + a tiny init wrapper; idempotent, ~10 MB + 1.3 KB):

```sh
tools/oracle/build_qemu_assets.sh
# downloads https://dl-cdn.alpinelinux.org/alpine/v3.20/releases/x86_64/netboot/vmlinuz-virt
# builds tools/oracle/qemu/init.x86_64 (static x86-64 ELF)
```

Run an ELF:

```sh
tools/oracle/qemu_run.sh tests/differential/build/alu_add_sub.x86_64-linux.elf
# -> alu_add_sub=5d39d0a46b0318fa   (exit status = program exit status)
```

How it works: an initramfs holds `/init` (wrapper) and `/test` (your binary).
The wrapper writes `QEMU_BEGIN`, forks+execs `/test` (inheriting the serial console as
stdin/stdout/stderr), waits, prints `QEMU_EXIT=<code>`, and powers the VM off via
`reboot(LINUX_REBOOT_CMD_POWER_OFF)`. `qemu_run.sh` strips boot noise and the markers.
Flags used: `-nographic -no-reboot -m 256M -cpu max -append "console=ttyS0 quiet panic=-1 loglevel=0"`.
`-cpu max` is required for SSE4.2/AVX/AVX2/BMI/POPCNT (the default qemu64 CPU lacks them).

Gotchas:
- **stdin must be `/dev/null`** (or a tty) when `-nographic` is used; otherwise qemu stops itself
  with SIGTTIN if launched from a non-interactive background shell. `qemu_run.sh` redirects `< /dev/null`.
- The binaries must be **static** ELF64 (no interpreter, no dynamic loader): build with
  `--target=x86_64-linux-gnu -nostdlib -ffreestanding -fuse-ld=lld -static`.
- The VM boots with default qemu CPU → use `-cpu max`; kernel is Alpine `vmlinuz-virt` (6.x).
- Boot time ~1.5–2.5 s per process; there is no shared VM across runs.

## 3. Docker linux/amd64 — installed, engine **not available** (documented fallback)

- CLI: `/usr/local/bin/docker` (the `docker` in PATH is a node shim — use the absolute path).
- `open -a Docker` starts the app; socket appears quickly at `/Users/Timothy/.docker/run/docker.sock`.
- However the engine never became ready: every API call (including `docker version` / `_ping` /
  `docker run --rm --platform linux/amd64 alpine:3.20 uname -m`) returns
  `500 Internal Server Error ... check if the server supports the requested API version`, while
  the backend state stays `{"docker":"starting","dockerAPI":"starting"}` (log shows
  `still waiting for the engine to respond to _ping`). Likely a Docker Desktop GUI prompt that
  needs a person (subscription/onboarding dialog); no sudo is available to restart services.
  `Unleash`/settings showed `LicenseTermsVersion: 2`. If the daemon is brought up later,
  `tools/oracle/run_oracle.sh` auto-selects Docker for ELF binaries.
- Exact command that would be used:
  `/usr/local/bin/docker run --rm --platform linux/amd64 -v "$(dirname BIN):/work:ro" -w /work alpine:3.20 ./BIN`
  (RosettaLinux is installed at `/Library/Apple/usr/libexec/oah/RosettaLinux`).

## 4. Cross-compile pipeline (`tools/cross/`)

```sh
tools/cross/cross_build.sh [--run] [--oracle qemu|auto] tests/differential/kernels/foo.c [outdir]
```

Outputs into `outdir` (default `<srcdir>/build`):
- `foo.x86_64-linux.elf` — static x86-64 Linux ELF:
  `clang --target=x86_64-linux-gnu -O2 -mno-red-zone -nostdlib -ffreestanding -fuse-ld=lld -static -DRT_FREESTANDING -Wl,-e,_start`
- `foo.x86_64-macos.macho` — x86-64 Mach-O for Rosetta:
  `clang -arch x86_64 -O2 -mno-red-zone -DRT_FREESTANDING -Wl,-e,__start -L$SDK/usr/lib -lSystem`
- (with `--arm64`/`--all`) `foo.arm64-macos` — native arm64 for speed comparisons.
- With `--run`: `<name>.<kind>.out/.err/.rc` captured from each oracle, plus an automatic
  ELF-vs-Mach-O agreement check (fails on mismatch).

`tools/cross/rt.h` is a freestanding runtime (raw syscalls, no libc): `rt_puts`, `rt_hex`,
`rt_dec`, `rt_flags`, buffered stdout, `_start` entry. It compiles for x86-64 Mach-O,
x86-64 Linux, arm64 macOS (and aarch64 Linux). Kernels implement `int rt_main(void)`.
Assembly `.S` inputs are also supported (entry symbol `_start`).

### Hard-won rules for writing x86-64 test kernels with clang (read before editing)

1. **Never put `$<digit>` in a clang inline-asm template** (`$1`, `$0`, `$13`, ...): clang treats it
   as an LLVM operand reference, silently drops it or substitutes a random register. Pass immediates
   via an `"i"(N)` input operand (`btq %2, %0` with `"i"(0)` prints `btq $0, %rdi`), or use the
   single-operand shift form (`shlb %al` = shift by 1; gives the immediate-1 encoding).
2. **`popfq` needs the red zone off** (stack alignment): compile x86-64 kernels with
   `-mno-red-zone`; otherwise `pushfq` in inline asm clobbers compiler red-zone spills.
3. **`_start` must realign the stack** on Linux: the kernel enters with `rsp % 16 == 0`, while the
   SysV ABI expects `rsp % 16 == 8` at function entry. `rt.h` marks `_start`
   `__attribute__((force_align_arg_pointer))`; without it, clang's aligned SSE spills segfault
   under qemu (but not under Rosetta — different dyld entry).
4. **Keep inline-asm helpers `noinline`** (`__attribute__((noinline))`): clang miscompiles large
   inlined blocks of `pushfq/popfq` + fixed-register asm (observed O0 vs O1/O2 drift and
   Rosetta-vs-qemu divergence). `gen_corpus.py` adds `noinline` automatically for most kernels.
5. **Only hash architecturally defined flags**: e.g. CF/OF for `mul/imul`; PF/ZF/SF undefined for
   logic ops; AF undefined for logic and shifts; OF undefined for shifts > 1; `not` changes no flags;
   `bt*` only defines CF. Undefined bits differ between Rosetta and qemu.
6. **Use `+a`/`+c` fixed registers and explicit `%al/%ax/%eax/%rax`** for shift/rotate asm with a
   count in `%cl`.
7. Uninitialized stack bytes: declare result `u64 r` and have helpers write through `u64*`, never
   `u8*` (high bytes stay garbage and differ O0/O2).

## 5. Differential corpus (`tests/differential/`, `tools/corpus/`, `tools/oracle/run_diff.sh`)

- **43 kernels** in `tests/differential/kernels/` (`.c` + one `.S`):
  - integer ALU & flags: `alu_add_sub`, `alu_logic`, `alu_adc_sbb`, `alu_lea`, `alu_mov_ext`,
    `flags_inc_dec`, `flags_lahf`, `flags_cmp_test`,
  - shifts/bits: `shift_cl_mem`, `shld_shrd`, `bit_bt_reg_mem`, `bit_count`, `bit_bmi`,
  - multiply/divide: `gen_muldiv`, `gen_alu_flags`, `gen_unary_flags`, `gen_shift_rot`,
  - branch/control: `branch_indirect`, `branch_setcc_c`, `control_call_ret`, `control_loop`,
    `control_switch`, `gen_jcc`, `gen_setcc`, `gen_cmov`,
  - memory: `mem_push_pop`, `mem_string_rep`, `mem_endian`, `mem_atomic`,
  - SSE/AVX: `gen_sse_arith`, `sse_packed_int`, `sse_shuffle`, `sse_compare_msk`, `sse_convert`,
    `sse4_crc`, `gen_avx2`, `avx_float`,
  - x87: `x87_basic`, `x87_compare`,
  - misc: `misc_collatz`, `misc_crc_loop`, `asm_imm.S` (immediate-form encodings, hand-written asm).
- `tools/corpus/gen_corpus.py` regenerates the 10 `gen_*.c` kernels (systematic sweeps: ALU,
  unary, shifts/rotates, mul/div, Jcc, SETcc, CMOVcc, BT/BSF, SSE, AVX2).
- `tests/differential/expected/<name>.out` + `.rc` — expected stdout/exit code captured from the
  **qemu ELF oracle** (and cross-checked against Rosetta); deterministic hex digests, usually one
  `name=0000000000000000` line.
- Runner (Gate G1.1) — `tools/oracle/run_diff.sh` serves both differential suites:

```sh
tools/oracle/run_diff.sh --kernels --lysis ./lysis --build   # 43 kernels: lysis run vs expected
tools/oracle/run_diff.sh --kernels --gen                     # recapture expected from qemu oracle
tools/oracle/run_diff.sh --snippets                          # W1-17: regen fixtures + blood test
tools/oracle/run_diff.sh                                     # both (kernels skipped if no lysis)
```

The kernel half prints `PASS/FAIL <name>` per kernel and `isa-differential-pass: P/T (pct%)`.
If `lysis` is not built yet, dry-run the runner with the mock:
`tools/oracle/run_diff.sh --kernels --lysis tools/bench/mock_lysis.sh` (uses qemu; slow but
validates plumbing). The snippet half runs the 49-snippet Rosetta fixture and the 610 W0-4
decoder vectors in-process via `blood test tests/differential`.

## 6. CLI contract expected from `lysis` + benchmark harness (Gate 1)

The harnesses work against the `lysis` binary; they assume:

- `lysis run <x86-64-elf> [args...]` — execute, inherit/pass through stdout/stderr, exit status = guest exit.
- `lysis --bench-emit <corpus> [--iters N]` — decode+emit every block in the W1-18 block corpus
  (`bench/corpus/blocks.bin`: `u32 count`, then `count × (u32 len, bytes)`) without running it;
  print one line:
  `lysis-bench-emit: arm64_bytes=<n> x86_bytes=<n> blocks=<n> failed=<n> iters=<n> elapsed_ns=<n> emit_mbps=<n>`
  (implemented by `bench/emit_bench.blood`).

The Gate-1 runners are W1-18's (`bench/README.md` has the full option list):

| Script | Metric | Command |
|---|---|---|
| `run.sh` | `native-speed %` (target > 85%) | `tools/bench/run.sh --lysis-bin ./lysis [--reps N] [--rebuild] [--record]` (default 20 reps since #189) |
| `emit_throughput.sh` | `jit-emit-throughput MB/s` (target > 600) | `tools/bench/emit_throughput.sh --lysis-bin ./lysis --corpus bench/corpus/blocks.bin --iters 8` (best of 5 runs by default; `--runs N`) |
| `rss.sh` | `translator-rss MiB` (target < 16) | `tools/bench/rss.sh --lysis-bin ./lysis` |

- Workloads in `bench/`: `fib.c`, `matmul.c`, `sha256.c`, `zstd.c`, `echo.c`; built to
  `bench/out/<name>.arm64` + `.x86_64.elf` by `tools/bench/build.sh` (byte-identical stdout).
  The W0-2 workloads in `tests/bench/` (`fib`, `matmul`, `sha256`, `echo`, `noop`) are built
  through `tools/cross/cross_build.sh --all` and are kept for oracle cross-checking.
- Every runner prints a `METRIC <name> value=... gate=... status=<PASS|FAIL|not_yet_supported>`
  line and exits 0 cleanly when the CLI mode is missing; `--require` turns that into exit 3.
  The emit runner's METRIC line also carries `aggregate=best_of_runs runs=<N> best_run=<i>`
  and the emitted-bytes counters (`blocks`, `failed`, `iters`, `x86_bytes`).
- `tools/bench/mock_lysis.sh` stands in for `lysis` (delegates `run` to qemu, fabricates a
  parseable `lysis-bench-emit:` line from either the block corpus or an ELF directory).

## 7. Quick verification (`tools/oracle/selftest.sh`)

```sh
tools/oracle/selftest.sh
# PASS rosetta fib: fib40=102334155 ... PASS qemu simd ... PASS/FAIL/SKIP docker
```

## 8. Gotchas cheat-sheet

- No `sudo`; install to `~/.local`, `~/.homebrew`, or `./tools`.
- `docker` in PATH is a shim; use `/usr/local/bin/docker`; socket `/Users/Timothy/.docker/run/docker.sock`.
- qemu from brew compiled `openssl@4` and `ncurses` from source (~5–10 min total).
- `qemu-system-x86_64` needs `-cpu max` for SSE4.2/AVX2/BMI and `< /dev/null` in background shells.
- Rosetta hides AVX/AVX2/BMI in CPUID but executes them; do not test on CPUID.
- `~/.homebrew/bin` is not on PATH by default; invoke `~/.homebrew/bin/brew` or `~/.homebrew/bin/qemu-system-x86_64`.
- Clang inline asm: no `$` immediates, `-mno-red-zone`, `noinline`, `force_align_arg_pointer` on `_start`.
- Kill stuck Rosetta test processes gracefully (`SIGTERM`/`SIGINT`); `SIGKILL` of a hung x86 binary can
  leave the Rosetta daemon temporarily wedged (new runs hang until it recovers).
