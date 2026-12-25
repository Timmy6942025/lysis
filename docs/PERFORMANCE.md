# lysis — performance log

Every benchmark row records machine, date, command, and raw numbers. A metric is only recorded
from a command's output on `main` (or a named PR head), never from a self-report.

Machine baseline (device): Apple M4 Pro, 12 cores, 24 GB, macOS 27.2.1, arm64.

## Gate-1 metrics

| Metric | Gate | Latest | Date | Command | Notes |
|---|---|---|---|---|---|
| `isa-differential-pass` (%) | 100% | — | — | `tools/oracle/run_diff.sh` | corpus: `tests/differential/` |
| `native-speed` (% of native ARM64) | > 85% | — | — | `tools/bench/run.sh` | fib, matmul, sha256, zstd/echo |
| `jit-emit-throughput` (MB/s) | > 600 MB/s | — | — | `tools/bench/emit_throughput.sh` | ARM64 bytes emitted / s |
| `translator-rss` (MiB) | < 16 MiB | — | — | `tools/bench/rss.sh` | `ru_maxrss` delta |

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
| TSO litmus pass | all pass | 4/4 (100%) | 2026-12-24 | `tools/litmus/run.sh --iters 100000` |
| AVX2 NEON speed | > 90% | min 95.24% (4/4 kernels >=90%) | 2026-12-24 | `tools/bench/avx2/run.sh --reps 5` |
| Linux ELF (SDL2/GL/Vulkan) | near native | SDL2 renderer 99%, Vulkan 99%, OpenGL 89–111% (samples; QuakeSpasm third-party blocked by translate bug) | 2026-12-24 | `tools/gfx/linux/run.sh --reps 3 --frames 600` |
| Windows PE (DXVK/VKD3D) | near native | OpenLara ~1000 fps vs native ~978 fps; d3d11_scene 1399–1505 fps, d3d11_tri 1459 fps, d3d11_clear 703 fps, vk_clear 4287 fps, d3d11_bench 658 fps; doomgeneric D3D11 69–71 fps with #119 (38–41 fps on main) vs native SDL2 69–71 fps | 2026-12-25 | `tools/gfx/build_samples.sh` + `./lysis run tools/gfx/out/<sample>.exe`; OpenLara/doomgeneric commands in Gate-3.2 section |
| RSS during games | < 16 MiB | translator delta 7.3–8.2 MiB (entry RSS 12.8–14.3 MiB) | 2026-12-24 | `tools/gfx/linux/run.sh` |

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

## Gate-3.2 Windows PE graphics (D3D11 → DXVK → MoltenVK) (2026-12-25)

Machine: Apple M4 Pro, 12 cores, 24 GB, macOS 27.2.1, arm64. Main `b8bd8b8` (includes #128,
#130, #131–#134). Build the samples with `bash tools/gfx/build_samples.sh`; run them from the
repo root as `./lysis run tools/gfx/out/<sample>.exe`.

### OpenLara (D3D11 → DXVK → MoltenVK, vsync off, scale=3)

```text
$ cd ~/.capy/work/lysis-gfx/openlara/run && ./lysis run OpenLara.exe
FPS: 952, 1000, 1000, 1000, 1000, 1000, 1000, 1000, 1000, 1000, 1000, 1000, 1000, 999   (~1000 fps)
$ cd ~/.capy/work/lysis-gfx/openlara/run && script -q /dev/null ../native/OpenLara
FPS: 920–992 across 12 samples (avg ~978 fps; arm64 SDL2/OpenGL baseline)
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

| Sample | Command | Result | Pixels |
|---|---|---|---|
| `d3d11_scene` | `./lysis run tools/gfx/out/d3d11_scene.exe` | 1399–1505 fps | ff4040ff / 1a2633ff |
| `d3d11_tri` | `./lysis run tools/gfx/out/d3d11_tri.exe` | 1459 fps | ff0000ff / 4080bfff |
| `d3d11_clear` | `./lysis run tools/gfx/out/d3d11_clear.exe` | 703 fps | 4080bfff |
| `vk_clear` | `./lysis run tools/gfx/out/vk_clear.exe` | 4287 fps (mode=2) | ff26408c |
| `d3d11_bench` | `./lysis run tools/gfx/out/d3d11_bench.exe` | 658 fps | cc3a40ff / 080b0fff |

`d3d11_bench` (#132) is the heavier sample: 512 instanced textured lambert-lit cubes in one
`DrawIndexedInstanced` call, 64 textured quads with per-draw dynamic constant buffers, an
offscreen 960×540 RGBA8 target with D32_FLOAT depth, and a fullscreen vignette post pass.
CPU record times observed in re-runs: `d3d11_scene` DRAW_US 817–1008, RECORD_US 19–40;
`d3d11_bench` DRAW_US 1769–2103, RECORD_US 154–211.

### doomgeneric (D3D11 → DXVK → MoltenVK vs native SDL2)

```text
$ cd ~/.capy/work/lysis-gfx/doomgeneric-w61/run && ./lysis run doomgeneric_d3d11.exe
$ cd ~/.capy/work/lysis-gfx/doomgeneric-w61/nrun && ./doomgeneric_native
```

| Build | fps (fps_x100) |
|---|---|
| main `b8bd8b8` (no PE T2 promotion) | 38–41 fps (3676–3891) |
| `feat/t2-promotion-2` (#119, pending) | 69–71 fps (6834–7156) |
| native SDL2 | 69–71 fps (6799–7212) |

With PE Tier-2 promotion (#119) doomgeneric D3D11 matches native SDL2; `DOOMREADBACK px==game`
on every frame.

Re-runs on the same build while other threads were compiling (host load avg 25–96) gave
variable numbers: `d3d11_tri` 1058–1437, `d3d11_clear` 1016–1196, `d3d11_scene` 967–1208,
`d3d11_bench` 465–561, `vk_clear` 3371–4528 fps, OpenLara 727–1000 fps (dips under load
spikes); pixels identical.
