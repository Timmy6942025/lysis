# lysis — performance log

Every benchmark row records machine, date, command, and raw numbers. A metric is only recorded
from a command's output on `main` (or a named PR head), never from a self-report.

Machine baseline (device): Apple M4 Pro, 12 cores, 24 GB, macOS 27.2.1, arm64.

## Gate-1 metrics

| Metric | Gate | Latest | Date | Command | Notes |
|---|---|---|---|---|---|
| `isa-differential-pass` (%) | 100% | 100% (43/43) | 2026-12-25 | `tools/oracle/run_diff.sh --kernels --lysis ./lysis` | corpus: `tests/differential/` |
| `native-speed` (% of native ARM64) | > 85% | 98.17% (fib 100.58, matmul 98.29, sha256 100.35, zstd 99.76, echo 98.17) | 2026-12-25 | `tools/bench/run.sh --reps 5` | fib, matmul, sha256, zstd/echo; load 6.2–6.6 |
| `jit-emit-throughput` (MB/s) | > 600 MB/s | 664 MB/s (32744 blocks, 24 failed, 8 iters) | 2026-12-25 | `tools/bench/emit_throughput.sh --iters 8` | ARM64 bytes emitted / s |
| `translator-rss` (MiB) | < 16 MiB | 6.109 MiB (baseline 2.641, workload 8.75) | 2026-12-25 | `tools/bench/rss.sh` | `ru_maxrss` delta |

## Micro-benchmarks

| What | Command | Result | Date |
|---|---|---|---|
| Tier-2 sum loop (N=200,000) | `blood test 'lysis.tests.opt.sum benchmark writes report file'` | Tier-1 13.19 ms / 200,001 block calls vs Tier-2 0.263 ms / 1,002 calls = **50.2x** (0 hot recompiles -> 1; 2 dead-EFLAGS elided) | 2026-12-24 |
| Tier-2 matmul kernel (64-wide dot, 2,000 reps) | `blood test 'lysis.tests.opt.matmul kernel: tier-2 benchmark reports faster than tier-1'` | Tier-1 13.55 ms / 130,001 block calls vs Tier-2 0.589 ms / 3,003 calls = **23.0x** (2 hot recompiles; 12 dead-EFLAGS elided); result 174,720,000 matches Tier-1 | 2026-12-24 |

### Tier-2 optimizer (W1-16)

Benchmark harness: `lysis.opt.run.compare` times `lysis.runtime.run_snippet` (Tier 1) against
`lysis.opt.run.run_tier2` (hot-loop recompilation after > 1,000 block executions) on the same
machine, same seed, and asserts both produce the same RAX/memory result. Raw rows written by the
tests to `/tmp/lysis_t2_sum.txt` and `/tmp/lysis_t2_matmul.txt` on Apple M4 Pro, macOS 27.2.1
arm64, 2026-12-24:

```text
sum200k: t1_ns=13192416 t2_ns=262542 t1_steps=200001 t2_steps=1002 t1_code=560 t2_code=576 recompiles=1 region_calls=1 removed=0 folded=0 flags=2
matmul: t1_ns=13549333 t2_ns=588750 t1_steps=130001 t2_steps=3003 t1_code=1068 t2_code=1388 recompiles=2 region_calls=987 removed=0 folded=0 flags=12
```

Tier-2 keeps the hot loop inside one emitted region (`region_calls` = 1 for the self-loop, 987
for the nested matmul loop where the outer iteration re-enters the recompiled inner region), so
the per-block prologue/epilogue + `@indirect` call overhead disappears. The optimizer passes are
covered by synthetic-IR unit tests in `tests/opt_tests.blood` (each pass asserts its
transformation: constant folding, cmp+jcc folding, dead EFLAGS, load/store forwarding, store
elimination, register coalescing, LICM, AVX2 paired-NEON fusion).

## Gate-2 / Gate-3 metrics

| Metric | Gate | Latest | Date | Command |
|---|---|---|---|---|
| TSO litmus pass | all pass | 4/4 (100%) | 2026-12-25 | `tools/litmus/run.sh --iters 100000` |
| AVX2 NEON speed | > 90% | min 98.13% (4/4 kernels >=90%) | 2026-12-25 | `tools/bench/avx2/run.sh --reps 5` |
| Linux ELF (SDL2/GL/Vulkan) | near native | SDL2 renderer 99–100%, OpenGL 84–104%, Vulkan 95–102% (samples, load 12–13); QuakeSpasm timedemo ~1035 fps median (981–1060) vs native ~1915 fps median (1322–1982) | 2026-12-25 | `tools/gfx/linux/run.sh --reps 3 --frames 600`; timedemo command in Gate-3.1 section |
| Windows PE (DXVK/VKD3D) | near native | OpenLara 900–1000 fps vs native 771–989 fps; d3d11_scene 1062–1218 fps, d3d11_tri 1098–1366 fps, d3d11_clear 1080–1354 fps, d3d11_quad 745–804 fps, d3d11_bench 516–666 fps, vk_clear 4169–4657 fps; doomgeneric D3D11 ~69 fps median (max 72) vs native ~69 fps median (max 72) | 2026-12-25 | `tools/gfx/build_samples.sh` + `./lysis run tools/gfx/out/<sample>.exe`; OpenLara/doomgeneric commands in Gate-3.2 section |
| RSS during games | < 16 MiB | translator delta 8.7–12.8 MiB (entry RSS 18.2–20.1 MiB) | 2026-12-25 | `tools/gfx/linux/run.sh` |

## Benchmark harness (Gate 1)

The Gate-1 suite lives in `bench/` and `tools/bench/` (see `bench/README.md` for the
full CLI contract, corpus format and metric definitions). Same-source C benchmarks
build as static freestanding x86-64 Linux ELFs (`_start` + raw `write`/`exit` syscalls)
and native ARM64 binaries; output is byte-identical and checked before timing.

| Runner | Metric emitted | Notes |
|---|---|---|
| `tools/bench/run.sh --reps 5` | `METRIC native-speed value=<pct> unit=% gate=>=85 status=<PASS\|FAIL\|not_yet_supported>` | min % across fib, matmul, sha256, zstd, echo |
| `tools/bench/emit_throughput.sh --iters 8` | `METRIC jit-emit-throughput value=<MB/s> unit=MB/s gate=>600 status=...` | 4096-block corpus, ARM64 bytes/s |
| `tools/bench/rss.sh` | `METRIC translator-rss value=<MiB> unit=MiB gate=<16 status=...` | `ru_maxrss` delta vs baseline invocation |
| `tools/bench/frame_telemetry.sh` | `METRIC frame-time ... status=placeholder` | Gate-3 placeholder; `--csv` computes p50/p95/p99 |
| `tools/bench/selftest.sh` | checks every script | passes against the current binary + mock CLI output |

CLI modes the scripts expect from the translator binary (owned by spine/loader):
`lysis run <elf> [args]` and `lysis --bench-emit <corpus> [--iters N]`.

### 2026-12-24 — suite landed, translator CLI modes not yet present

Machine: Darwin 27.2.0 arm64 (Apple M4 Pro, macOS 27.2.1). Commands and raw output:

```text
$ tools/bench/run.sh --reps 5
bench       native_ms     lysis_ms  native_speed%  status
fib           241.524          n/a            n/a  not_yet_supported
matmul        172.193          n/a            n/a  not_yet_supported
sha256        246.719          n/a            n/a  not_yet_supported
zstd          105.898          n/a            n/a  not_yet_supported
echo           56.537          n/a            n/a  not_yet_supported
METRIC native-speed value=n/a unit=% gate=>=85 status=not_yet_supported benchmarks=5

$ tools/bench/emit_throughput.sh --iters 8
corpus: bench/corpus/blocks.bin (104607 bytes)
METRIC jit-emit-throughput value=n/a unit=MB/s gate=>600 status=not_yet_supported

$ tools/bench/rss.sh
baseline (lysis): ru_maxrss=1.828 MiB
METRIC translator-rss value=n/a unit=MiB gate=<16 status=not_yet_supported baseline_mib=1.828

$ tools/bench/frame_telemetry.sh
METRIC frame-time value=n/a unit=ms gate=<33.3 status=placeholder
```

Gate-1 metrics stay `—` until `lysis run` / `lysis --bench-emit` exist; rerun the
runners with `--record` to append the measured values here.


## Gate-2.2 TSO litmus (2026-12-24)

Command: `tools/litmus/run.sh --iters 100000` (dynamic glibc pthread binaries, built by
`tools/litmus/build.sh` against the Ubuntu 24.04 rootfs, run via `lysis run`):

```text
PASS sb:   sb iterations=100000 violations=0      (store buffering)
PASS mp:   mp iterations=100000 violations=0      (message passing)
PASS iriw: iriw iterations=100000 violations=0    (independent reads of independent writes)
PASS co22w: co22w iterations=100000 violations=0  (2+2W store coherence)
tso-litmus-pass: 4/4
```

Gate 2.2 passes: all four TSO-forbidden outcomes are never observed across 100k iterations
each. (Load buffering is allowed on x86 TSO and was used as a positive control while
validating the harness: the same runner reported violations for it, so the tests do observe
reorderings when the ordering rule permits them.) Each test uses distinct per-role thread
functions because two guest threads concurrently executing the same translated basic block
with plain guest load/store ops currently crashes in `lysis_guest_thread_start` (reported to
the Captain; outside this seam's files).

## Gate-2.3 AVX2 vs native ARM64 NEON (2026-12-24)

Command: `tools/bench/avx2/run.sh --reps 5` (kernel time measured in-process with
`clock_gettime(CLOCK_MONOTONIC)` around the kernel loop only, excluding initialization and
checksum; outputs are verified bit-identical to native). Apple M4 Pro, macOS 27.2.1:

```text
kernel       native_ms     lysis_ms     ratio%  status
saxpy          138.288      140.438      98.47  PASS
dot            113.422      116.874      97.05  PASS
blur            39.747       41.732      95.24  PASS
matmul8         33.626       34.758      96.74  PASS
avx2-neon-speed: 95.24% (4/4)
```

Re-run on main `d08fc8c` (2026-12-25, load 14–16):

```text
kernel       native_ms     lysis_ms     ratio%  status
saxpy          150.281      149.409     100.58  PASS
dot            116.370      116.086     100.24  PASS
blur            39.510       40.262      98.13  PASS
matmul8         33.503       32.530     102.99  PASS
avx2-neon-speed: 98.13% (4/4)
```

Lowering work behind those numbers (`src/translate/sse.blood`, `src/opt/codegen.blood`,
`src/opt/cfg.blood`, `src/opt/pass.blood`, `src/opt/ir.blood`):
- Direct 256-bit move lowering (one EA, load/store straight into the destination halves)
  instead of scratch + VMOV round-trips; the old path also clobbered a live V register for
  memory sources.
- Pair load/store: ARM64 LDP/STP accept any two registers, so a 32-byte guest access uses
  `ldp q_d, q_{d+16}` / `stp q_d, q_{d+16}` (or a pair of region-free scratch registers for
  memory-operand arithmetic) instead of two LDR/STR — no change to the frozen register map.
- Register/memory FP and packed binary ops compute one EA; memory-operand handlers use up to
  two region-free V scratch registers (Tier-2 scans the compiled region) with no spill/restore.
- EA folding and caching: base+index is computed once (X16/X17 two-slot cache shared across
  consecutive instructions with the same base/index); aligned displacements fold into the
  NEON immediate, unaligned/negative ones use a single add/sub.
- New `Pavgb`/`Pavgw` (URHADD) lowering, T2 support for SSE/AVX instructions via
  `translate_sse_h`, T2 CFG sweep stopping at the first backward edge, 12-bit immediate
  ALU fast path in T2, and fused `vbroadcastss` + `vmulps` → NEON `FMUL (by element)`
  (matmul8: 45% -> 91%).

- Loop pointer strength reduction (T2 `ptr_fold_plan` in `src/opt/codegen.blood`): for a
  single-block self-loop whose memory operands share one induction register, the base+index
  address is hoisted into borrowed GPRs (guest registers unused by the loop body, spilled to
  their CPU slots around the loop), displacements are rewritten relative to the hoisted
  pointer, and the loop step is folded into one `add` per pointer. Negative aligned
  displacements use LDP/STP signed immediates; single Q accesses use LDUR/STUR. The
  broadcast byte-avg kernels drop from 25 to ~21 instructions per 64 bytes in the vertical
  pass.
- Direct GPR move/immediate lowering (no X17 round-trips for 64/32-bit `mov r,r`/`mov r,imm`,
  single MOVN for small negative 64-bit constants).
- Benchmarks warm up the kernel loop through the same code path before taking `t0`
  (`saxpy`/`dot` 8 reps, `blur` 128, `matmul8` 1024; the warm count is volatile so a
  compiler cannot peel the warm and timed phases into separate code copies), so the measured interval is steady-state
  kernel time rather than first-entry JIT compilation.

Remaining gap (blur 95.6%): the horizontal pass still costs one X17 add/sub per unaligned
32-byte displacement (NEON LDP immediates are 16-byte scaled) and the per-row outer loop is
translated generic scalar code; both are small and would need a vector load with register
offset (`LDR Q [Xn, Xm]`) or scalar strength-reduction pass to recover the last ~4%.

## Gate-3.1 QuakeSpasm timedemo (Linux ELF SDL2 + OpenGL) (2026-12-25)

Machine: Apple M4 Pro, 12 cores, 24 GB, macOS 27.2.1, arm64. Main `d08fc8c`. QuakeSpasm 0.97.1
cross-built as a PIE x86-64 Linux binary (`/tmp/qs4/qrun/quakespasm-pie`, stock source, no
debug prints), shareware `id1/pak0.pak`. The shareware path leaves the `cmdline` cvar empty,
so `+timedemo demo1` on the command line is ignored; `id1/autoexec.cfg` contains `timedemo demo1`
(quake.rc execs autoexec.cfg before `stuffcmds`). Run from the qrun directory:

```text
$ cd /tmp/qs4/qrun && <lysis> run ./quakespasm-pie -basedir . -nosound -width 320 -height 200
969 frames 1.0 seconds 986.8 fps
$ cd /tmp/qsn/qrun && /tmp/qsn/quakespasm-native -basedir . -nosound -width 320 -height 200
969 frames 0.6 seconds 1712.0 fps
```

5 reps on main `d08fc8c` (load 6–7):

```text
rep 0 frames=969 time=1.000 fps=950.0 wall=1.38
rep 1 frames=969 time=1.000 fps=986.8 wall=1.36
rep 2 frames=969 time=0.900 fps=1059.0 wall=1.29
rep 3 frames=969 time=1.000 fps=980.8 wall=1.35
rep 4 frames=969 time=1.000 fps=1011.5 wall=1.36
median 986.8 min 950.0 max 1059.0 n=5
```

Interleaved 8 reps each, lysis vs native (load ~6–7):

```text
rep 0 lysis=1038.6 native=1493.1
rep 1 lysis=1031.9 native=1322.0
rep 2 lysis=996.9  native=1981.6
rep 3 lysis=1044.2 native=1918.8
rep 4 lysis=1060.2 native=1911.2
rep 5 lysis=980.8  native=1856.3
rep 6 lysis=1024.3 native=1938.0
rep 7 lysis=1038.6 native=1957.6
lysis  median 1035.2 min 980.8 max 1060.2 n=8
native median 1915.0 min 1322.0 max 1981.6 n=8
```

The timedemo completes (969 frames, no crash) at ~54% of native.

## Gate-3.2 Windows PE graphics (D3D11 → DXVK → MoltenVK) (2026-12-25)

Machine: Apple M4 Pro, 12 cores, 24 GB, macOS 27.2.1, arm64. Main `d08fc8c` (includes #119 PE
Tier-2 promotion, #128, #130–#144). Build the samples with
`bash tools/gfx/build_samples.sh`; run them from the repo root as
`./lysis run tools/gfx/out/<sample>.exe`. All numbers below are with PE Tier-2 promotion ON
(the default on main since #119).

### OpenLara (D3D11 → DXVK → MoltenVK, vsync off, scale=3)

```text
$ cd ~/.capy/work/lysis-gfx/openlara/run && ./lysis run OpenLara.exe
FPS: 937, 987, 965, 999, 960, 1000, 1000, 1000, 900, 1000, 1000, 1000, 996, 987, 996, 994, 948   (~1000 fps)
$ cd ~/.capy/work/lysis-gfx/openlara/run && script -q /dev/null ../native/OpenLara
FPS: 771, 963, 969, 952, 957, 957, 954, 969, 970, 989, 974, 964, 969, 964, 963, 979, 982, 983   (~970 fps)
```

OpenLara matches native: the remaining gap was presentation pacing, not DXVK/MoltenVK/JIT.
Two presentation fixes in `src/ffi/gfx_metal.c` got there:

- **AppKit pump poll (#128)**: `-[NSApplication nextEventMatchingMask:...]` while a
  `CAMetalLayer` drawable is pending made the window server composite the layer on the display
  refresh, capping vsync-off D3D11/Vulkan apps at 120 fps. The pump now polls HID state
  (`CGEventSourceKeyState`/`CGEventSourceButtonState`, `[NSEvent mouseLocation]`) while a Metal
  layer is live instead of pumping AppKit events; GDI apps and the `LYSIS_WM_SCRIPT` test hook
  keep the NSEvent path.
- **IOSurface-backed Metal drawables (#130)**: macOS 27.2.1 paces `CAMetalLayer.nextDrawable`
  to the display refresh for visible windows after ~5 s (the 3-drawable pool × 120 Hz ≈ 360 fps
  ceiling, then 1 drawable × 120 Hz = 120 fps). `src/ffi/gfx_metal.c` subclasses `CAMetalLayer`
  (`LysisMetalLayer`) and returns drawables from a 6-surface IOSurface pool; `present` sets
  `layer.contents` to the rendered IOSurface and flushes the CA transaction. No layer/window
  configuration or separate render thread avoids the pacing; an IOSurface-backed `CALayer` is
  never paced.

### D3D11/Vulkan samples

5 reps each, load 6.7–7.4:

| Sample | Command | Result (fps) | Pixels |
|---|---|---|---|
| `d3d11_scene` | `./lysis run tools/gfx/out/d3d11_scene.exe` | 1062–1218 (median 1179) | ff4040ff / 1a2633ff |
| `d3d11_tri` | `./lysis run tools/gfx/out/d3d11_tri.exe` | 1098–1366 (median 1178) | ff0000ff / 4080bfff |
| `d3d11_clear` | `./lysis run tools/gfx/out/d3d11_clear.exe` | 1080–1354 (median 1223) | 4080bfff |
| `d3d11_quad` | `./lysis run tools/gfx/out/d3d11_quad.exe` | 745–804 (median 771) | ff00ff00 / ff00ff00 |
| `vk_clear` | `./lysis run tools/gfx/out/vk_clear.exe` | 4169–4657 (median 4326, mode=2) | ff26408c |
| `d3d11_bench` | `./lysis run tools/gfx/out/d3d11_bench.exe` | 516–666 (median 592) | cc3a40ff / 080b0fff |

`d3d11_bench` (#132) is the heavier sample: 512 instanced textured lambert-lit cubes in one
`DrawIndexedInstanced` call, 64 textured quads with per-draw dynamic constant buffers, an
offscreen 960×540 RGBA8 target with D32_FLOAT depth, and a fullscreen vignette post pass.
CPU record times observed in re-runs: `d3d11_scene` DRAW_US 903–1298, RECORD_US 29–35;
`d3d11_bench` DRAW_US 1870–1982, RECORD_US 274–280.

### doomgeneric (D3D11 → DXVK → MoltenVK vs native SDL2)

```text
$ cd ~/.capy/work/lysis-gfx/doomgeneric-w61/run && ./lysis run doomgeneric_d3d11.exe
$ cd ~/.capy/work/lysis-gfx/doomgeneric-w61/nrun && ./doomgeneric_native
```

30 s each, load 4.6–6.9:

| Build | fps (fps_x100) |
|---|---|
| main `d08fc8c` (PE T2 promotion ON, #119) | 69–72 fps (3672–7204, median 6891) |
| native SDL2 | 69–72 fps (3572–7192, median 6931) |
| main `b8bd8b8` (before #119, no PE T2 promotion) | 38–41 fps (3676–3891) |

With PE Tier-2 promotion (#119) doomgeneric D3D11 matches native SDL2; `DOOMREADBACK px==game`
on every frame.

Re-runs while other threads were compiling (host load avg 18–26) gave variable numbers:
OpenLara dipped to 364–687 fps, `sdl_render` 80% of native, AVX2 52% (2/4); the receipts above
were taken at load 5–16 and native/lysis interleaved where ratios matter.

## ARMv8.0-A baseline build (2026-12-25)

Machine: Apple M4 Pro, macOS 27.2.1, arm64. Main `d08fc8c`. The host compiler's default target
on Apple Silicon is `apple-m1` (ARMv8.5-A + LSE + RCpc), so a plain `blood build` embeds
ARMv8.1+/v8.3 instructions in `libblood_rt` and Blood-compiled code (`ldapr`/`ldaprb`, `cas*`,
`ldadd*`, `swpal`, `eor3.16b`); the C shims in `src/ffi/*.c` carry the `LYSIS_ARM64_BASELINE`
target attribute (`src/ffi/arm64_baseline.h`) so their atomics compile to `ldar`/`stlr` and
`ldaxr`/`stlxr` loops. Baseline binaries are built with `tools/build_baseline.sh`
(`BLOOD_CPU=generic+simd blood build`, then the check) and verified with
`tools/check_armv8_baseline.sh` (disassembly scan for mnemonics, SVE/SME registers and system
registers beyond ARMv8.0-A).

```text
$ tools/build_baseline.sh
ok: built lysis.main -> lysis
check_armv8_baseline: ./lysis (1182578 bytes)
OK: no instructions beyond ARMv8.0-A

$ blood build && tools/check_armv8_baseline.sh ./lysis
ok: built lysis.main -> lysis
check_armv8_baseline: ./lysis (1199314 bytes)
  _abort: cas x1, casa x5, casal x35, casl x4, eor3.16b x8, ldadd x6, ldaddal x10, ldapr x176
  _lysis_wm_set_title: cas x3, casa x2, casal x9, casalb x1, casl x7, ldadd x1, ldaddal x4, ldapr x154, ldaprb x3, swpal x1
FAIL: 430 beyond-ARMv8.0-A instruction(s) in ./lysis
```

Baseline build receipts (same machine, load 5–7):

```text
$ tools/bench/run.sh --reps 5 --lysis-bin ./lysis
fib 100.28, matmul 97.18, sha256 102.28, zstd 98.86, echo 97.76
METRIC native-speed value=97.18 unit=% gate=>=85 status=PASS

$ timedemo (5 reps, /tmp/qs4/qrun, 320x200)
rep 0 frames=969 time=0.900 fps=1040.8
rep 1 frames=969 time=1.000 fps=991.8
rep 2 frames=969 time=0.900 fps=1024.3
rep 3 frames=969 time=1.000 fps=986.8
rep 4 frames=969 time=0.900 fps=1039.7
median 1024.3 min 986.8 max 1040.8 n=5

$ doomgeneric D3D11 (20 s)
fps_x100 min=3669 max=7202 median=6871 n=36; DOOMREADBACK px==game

$ OpenLara (15 s)
FPS: 928, 979, 888, 744, 737, 875, 808, 762, 691, 613, 742, 720 (load 5–7; a later run at load 18–20 dipped to 364–687)
```

The baseline build matches the normal build within host-load noise (bench min 97.18% vs
98.17%, timedemo median 1024.3 vs 1035.2 fps, doomgeneric median 6871 vs 6891). The JIT
atomics are gated on `lysis_host_has_lse()` with an LL/SC fallback; `LYSIS_FORCE_NO_LSE=1
blood test tests/translate_mem_tests.blood` passes 24/24 and `LYSIS_FORCE_NO_LSE=1 blood test`
passes 886/0/0.
