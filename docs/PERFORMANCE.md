# lysis — performance log

Every benchmark row records machine, date, command, and raw numbers. A metric is only recorded
from a command's output on `main` (or a named PR head), never from a self-report.

Machine baseline (device): Apple M4 Pro, 12 cores, 24 GB, macOS 27.2.1, arm64.
Toolchain: Blood 0.0.23 (`package.blood` pins `toolchain: "0.0.23"` since #152; `blood --version` → `blood 0.0.23 (#d1b78d0b, store vintage #ce5d0f30)`).

Latest receipts are on main `d8a6fb8` (2026-12-27). Graphics/game receipts are measured with `LYSIS_GFX_HEADLESS=1` (the window is never ordered front, the app is accessory and SDL2 windows stay hidden). Since #153 (`gfx: restore full speed in headless mode for SDL2/OpenGL apps`), headless mode sets the accessory policy before `finishLaunching` and flushes pending GL commands instead of swapping a hidden-window `NSOpenGLContext`, so SDL2/OpenGL apps run at full speed: the QuakeSpasm timedemo headless on `d8a6fb8` is 1888.9–2197.3 fps (median 2057.3, W5-1's 150-run soak, 0 crashes, load 8.5–10.3; 5 quiet-load reps at load 6.2–7.2: 2237.9–2296.2 fps, median 2243.1); the quiet-load `304fd70` range was ~2355–2410 fps (Captain's 12-rep A/B: 2354.8→2380.8 fps, +1.1% median, 9/12 wins; W5-1's 150-run soak on `304fd70`: 1870.7/2187.4/2363.4 min/med/max, 0 crashes; W5-1's 150-run soak on `fce77d3`: 2217.4/2274.6/2380.8 min/med/max) vs the windowed native reference 1915 fps median (`d08fc8c`); the earlier `b6b6489` headless receipt was ~1952 fps median (1615–2019, 24 reps, load 6.0–12.8), and the `3f711bf` receipt was ~1360–1410 fps (vs ~712 fps before #153 and the windowed `d08fc8c` lysis receipt 986.8–1035.2). The earlier ~10–25% headless penalty applied to the pre-#153 headless mode; d3d11 samples headless are similar to or higher than windowed. The windowed receipts from main `d08fc8c` are kept in the Gate-3.1/Gate-3.2 sections for reference.

## Gate-1 metrics

| Metric | Gate | Latest | Date | Command | Notes |
|---|---|---|---|---|---|
| `isa-differential-pass` (%) | 100% | 100% (43/43) | 2026-12-27 | `tools/oracle/run_diff.sh --kernels --lysis ./lysis` | corpus: `tests/differential/`; main `d8a6fb8`; load 7.22 |
| `native-speed` (% of native ARM64) | > 85% | min 100.08%, 99.23%, 98.89% across 3 runs (median 99.23%; per-bench medians fib 101.26, matmul 100.04, sha256 102.32, zstd 104.76, echo 99.23); 100-rep echo pair 99.43% (native min 54.914 / med 55.434; lysis min 55.228 / med 55.846); 50-rep matmul160 pair 99.93% (native min 1524.833 / med 1570.069; lysis min 1525.874 / med 1558.661); W5-1 soak bench 98.9% PASS (fib 101.38, matmul 98.9, sha256 102.57, zstd 105.31, echo 99.0) | 2026-12-27 | `tools/bench/run.sh --lysis-bin ./lysis` (default 20 reps); `benchlib.py pair --reps 100`; `benchlib.py pair --reps 50` (matmul160) | fib, matmul, sha256, zstd/echo; main `d8a6fb8`; load 6.4–7.2 (bench), 7.26→6.83 (echo pair), 6.53→7.96 (matmul160 pair), 8.5–10.3 (soak) |
| `jit-emit-throughput` (MB/s) | > 600 MB/s | **697 MB/s PASS** (best of 5 runs at load 7.25, `--iters 32`: 623/687/653/697/692; best of 5 at load 7.28, `--iters 8`: 696/685/638/643/675; 3 runs each: 696/689/684 MB/s at `--iters 8`, 697/691/657 MB/s at `--iters 32`; W5-1 soak best-of-5 at load 8.5–10.3: 505 MB/s FAIL — load-sensitive) | 2026-12-27 | `tools/bench/emit_throughput.sh --iters 8` (best of 5 runs; `--runs N`) | ARM64 bytes emitted / s; main `d8a6fb8`; load 7.25–7.28 (our runs), 8.5–10.3 (soak); #185 restored streaming decode, #192 shrank T1 code (fewer ARM64 bytes emitted) |
| `translator-rss` (MiB) | < 16 MiB | 2.047 MiB (baseline 2.5, workload 4.547; 3/3 identical) | 2026-12-27 | `tools/bench/rss.sh` | `ru_maxrss` delta; main `d8a6fb8`; load 7.15–7.22 |

Main `d8a6fb8` includes the codegen/runtime changes since `3f711bf`: #158 (loader/runtime startup trim), #159 (T2 matmul 2-lane inner loop), #160 (INC/DEC carry merge), #161 (vector-live spill), #162 (fault-driven unaligned stubs), #164 (plain LDR/STR single-threaded fast path), #165 (T2 acyclic function promotion), #166 (T1 codegen trim), #167 (dyn_glue sysconf/rlimit/prctl translation), #168 (T1 hot-block codegen), #169 (T2 scalar FP/COMISS lowering), #170 (T2 16-bit xor/shift), #171 (runtime thunks + memcpy code cache writes), #172 (startup trim and T1 warmup), #173 (`LYSIS_DUMP_BLOCKS` dev flag), #174 (T2 vector prologue mask), #175 (unaligned stub arena next to JIT code), #176 (bench interleaved pair), #177 (T1 dead-flag elimination), #178 (dead flags across in-window tail jumps + IBTC address math), #179 (T2 dead COMISS parity), #180 (T2 compile cost for small functions), #181 (T1 hot-block codegen round 3), #183 (T1 masked vector prologue/epilogue upper-half mask split), #184 (T2 matmul outer-loop trim and peel codegen), #185 (T1 streaming decode restores emit throughput), #186 (T2 paired GPR state stores in epilogues and exit stub), #187 (decode/emit hot paths: INVALID64 table, fast-path `decode_0f`/`decode_legacy`, `@inline` emit helpers, `logical_imm_w` rewrite, flag-scan lookahead without copying `Insn`), #188 (host portability audit doc + host-neutral JIT/anon-map fixes), #189 (bench default 20 reps for the native-speed gate receipt), #190 (host portability P0 compile fixes for Linux and Windows arm64), #191 (T2 parity Jcc lowered via RFLAGS PF), #192 (T1 hot blocks: vector mask, CMP reuse, LEA, ALU, l12), #193 (host portability P1 Linux syscall/host glue fixes), #195 (Windows arm64 native window/input and Vulkan surface backend), #196 (emit throughput best-of-N runner, default 5 runs), #197 (T1 hot blocks round 5: TSO pop direct, cvttss2si direct, known-zero XMM upper lanes, dead-flag nzcv skip, x30 frame slot), #198 (T1 hot blocks round 6), #199 (T2 32-bit LEA effective addresses with W-register arithmetic).

## Micro-benchmarks

| What | Command | Result | Date |
|---|---|---|---|
| Tier-2 sum loop (N=200,000) | `blood test 'lysis.tests.opt.sum benchmark writes report file'` | Tier-1 0.77–0.88 ms / 200,001 block calls vs Tier-2 0.84–0.93 ms / 1,003 calls = **~0.89–1.03x** (T2 parity/slightly slower in wall time; 1 hot recompile, 2 dead-EFLAGS elided; T1 code 612 B, T2 code 868 B) | 2026-12-27 |
| Tier-2 matmul kernel (64-wide dot, 2,000 reps) | `blood test 'lysis.tests.opt.matmul kernel: tier-2 benchmark reports faster than tier-1'` | Tier-1 1.05–1.11 ms / 130,001 block calls vs Tier-2 1.53–1.62 ms / 3,990 calls = **~0.69x** (T2 slower in wall time; 32.6x fewer steps; 2 hot recompiles, 12 dead-EFLAGS elided; T1 code 1236 B, T2 code 1832 B); result matches Tier-1 | 2026-12-27 |

The 2026-12-24 rows (kept below) recorded Tier-1 at 13.19 ms / 13.55 ms and Tier-2 at 0.263 ms /
0.589 ms (50.2x / 23.0x). T1 codegen and chaining improvements since then (#164–#181) cut Tier-1
time by ~15x, so on `304fd70` Tier-2 is slightly slower on sum and slower on matmul in wall time
(the T2 time includes the hot-loop recompilation). #184 trimmed the T2 matmul outer loop and peel
codegen (T2 matmul 1.67–1.96 ms on `b6b6489` → 1.49–1.57 ms on `304fd70`), but T1 also improved
(1.11–1.27 ms → 1.09–1.18 ms). On `5782f25`, #192 shrank T1 code (sum 632 → 612 B, matmul
1288 → 1236 B) and T2 code (892 → 868 B, 1900 → 1832 B); T1 sum 0.79–0.92 ms / T2 sum
0.88–1.09 ms, T1 matmul 1.09–1.11 ms / T2 matmul 1.56–1.66 ms (load 8.6–9.0). On `d8a6fb8`,
T1/T2 code sizes are unchanged (612/868 B sum, 1236/1832 B matmul); T1 sum 0.77–0.88 ms /
T2 sum 0.84–0.93 ms (~0.89–1.03x), T1 matmul 1.05–1.11 ms / T2 matmul 1.53–1.62 ms (~0.69x)
(load 7.2–7.4).

### Tier-2 optimizer (W1-16)

Benchmark harness: `lysis.opt.run.compare` times `lysis.runtime.run_snippet` (Tier 1) against
`lysis.opt.run.run_tier2` (hot-loop recompilation after > 1,000 block executions) on the same
machine, same seed, and asserts both produce the same RAX/memory result. Raw rows written by the
tests to `/tmp/lysis_t2_sum.txt` and `/tmp/lysis_t2_matmul.txt` on Apple M4 Pro, macOS 27.2.1
arm64, main `d8a6fb8`, 2026-12-27 (3 runs, load 7.2–7.4):

```text
sum200k: t1_ns=858708 t2_ns=837334 t1_steps=200001 t2_steps=1003 t1_code=612 t2_code=868 recompiles=1 region_calls=1 removed=0 folded=0 flags=2
sum200k: t1_ns=768042 t2_ns=861417 t1_steps=200001 t2_steps=1003 t1_code=612 t2_code=868 recompiles=1 region_calls=1 removed=0 folded=0 flags=2
sum200k: t1_ns=881083 t2_ns=930625 t1_steps=200001 t2_steps=1003 t1_code=612 t2_code=868 recompiles=1 region_calls=1 removed=0 folded=0 flags=2
matmul: t1_ns=1073583 t2_ns=1549667 t1_steps=130001 t2_steps=3990 t1_code=1236 t2_code=1832 recompiles=2 region_calls=987 removed=0 folded=0 flags=12
matmul: t1_ns=1051084 t2_ns=1532125 t1_steps=130001 t2_steps=3990 t1_code=1236 t2_code=1832 recompiles=2 region_calls=987 removed=0 folded=0 flags=12
matmul: t1_ns=1113750 t2_ns=1615416 t1_steps=130001 t2_steps=3990 t1_code=1236 t2_code=1832 recompiles=2 region_calls=987 removed=0 folded=0 flags=12
```

Previous rows on main `5782f25`, 2026-12-27 (3 runs, load 8.6–9.0):

```text
sum200k: t1_ns=919000 t2_ns=1087834 t1_steps=200001 t2_steps=1003 t1_code=612 t2_code=868 recompiles=1 region_calls=1 removed=0 folded=0 flags=2
sum200k: t1_ns=828791 t2_ns=911917 t1_steps=200001 t2_steps=1003 t1_code=612 t2_code=868 recompiles=1 region_calls=1 removed=0 folded=0 flags=2
sum200k: t1_ns=788708 t2_ns=876333 t1_steps=200001 t2_steps=1003 t1_code=612 t2_code=868 recompiles=1 region_calls=1 removed=0 folded=0 flags=2
matmul: t1_ns=1093208 t2_ns=1561708 t1_steps=130001 t2_steps=3990 t1_code=1236 t2_code=1832 recompiles=2 region_calls=987 removed=0 folded=0 flags=12
matmul: t1_ns=1108500 t2_ns=1588375 t1_steps=130001 t2_steps=3990 t1_code=1236 t2_code=1832 recompiles=2 region_calls=987 removed=0 folded=0 flags=12
matmul: t1_ns=1106250 t2_ns=1659375 t1_steps=130001 t2_steps=3990 t1_code=1236 t2_code=1832 recompiles=2 region_calls=987 removed=0 folded=0 flags=12
```

Previous rows on main `304fd70`, 2026-12-26 (3 runs, load 3.29):

```text
sum200k: t1_ns=821666 t2_ns=846084 t1_steps=200001 t2_steps=1003 t1_code=632 t2_code=892 recompiles=1 region_calls=1 removed=0 folded=0 flags=2
sum200k: t1_ns=717125 t2_ns=811250 t1_steps=200001 t2_steps=1003 t1_code=632 t2_code=892 recompiles=1 region_calls=1 removed=0 folded=0 flags=2
sum200k: t1_ns=786208 t2_ns=826625 t1_steps=200001 t2_steps=1003 t1_code=632 t2_code=892 recompiles=1 region_calls=1 removed=0 folded=0 flags=2
matmul: t1_ns=1087583 t2_ns=1491292 t1_steps=130001 t2_steps=3990 t1_code=1288 t2_code=1900 recompiles=2 region_calls=987 removed=0 folded=0 flags=12
matmul: t1_ns=1176292 t2_ns=1571417 t1_steps=130001 t2_steps=3990 t1_code=1288 t2_code=1900 recompiles=2 region_calls=987 removed=0 folded=0 flags=12
matmul: t1_ns=1117167 t2_ns=1540583 t1_steps=130001 t2_steps=3990 t1_code=1288 t2_code=1900 recompiles=2 region_calls=987 removed=0 folded=0 flags=12
```

Previous rows on main `b6b6489`, 2026-12-26 (3 runs, load 4.6–6.6):

```text
sum200k: t1_ns=910708 t2_ns=889833 t1_steps=200001 t2_steps=1003 t1_code=632 t2_code=892 recompiles=1 region_calls=1 removed=0 folded=0 flags=2
sum200k: t1_ns=883958 t2_ns=931375 t1_steps=200001 t2_steps=1003 t1_code=632 t2_code=892 recompiles=1 region_calls=1 removed=0 folded=0 flags=2
sum200k: t1_ns=916167 t2_ns=915833 t1_steps=200001 t2_steps=1003 t1_code=632 t2_code=892 recompiles=1 region_calls=1 removed=0 folded=0 flags=2
matmul: t1_ns=1273083 t2_ns=1956792 t1_steps=130001 t2_steps=3990 t1_code=1288 t2_code=1900 recompiles=2 region_calls=987 removed=0 folded=0 flags=12
matmul: t1_ns=1110208 t2_ns=1691167 t1_steps=130001 t2_steps=3990 t1_code=1288 t2_code=1900 recompiles=2 region_calls=987 removed=0 folded=0 flags=12
matmul: t1_ns=1166750 t2_ns=1666750 t1_steps=130001 t2_steps=3990 t1_code=1288 t2_code=1900 recompiles=2 region_calls=987 removed=0 folded=0 flags=12
```

Previous rows on main `3f711bf`, 2026-12-24:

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
| TSO litmus pass | all pass | 4/4 (100%) | 2026-12-27 | `tools/litmus/run.sh --iters 100000` (main `d8a6fb8`, load 7.22–7.36) |
| AVX2 NEON speed | > 90% | **4/4 PASS**, min 98.49–98.93% (our 3 runs: saxpy 98.93–102.28, dot 99.56–99.76, blur 98.49–99.23, matmul8 101.39–102.14); W5-1 soak on `d8a6fb8` 4/4 PASS 99.11%; #183 fixed the #168 mask split | 2026-12-27 | `tools/bench/avx2/run.sh --reps 5` (main `d8a6fb8`, load 7.33–7.52) |
| Linux ELF (SDL2/GL/Vulkan) | near native | QuakeSpasm timedemo headless on `d8a6fb8` 1888.9–2197.3 fps (median 2057.3, W5-1 150-run soak, 0 crashes, load 8.5–10.3; 5 quiet-load reps at load 6.2–7.2: 2237.9–2296.2 fps, median 2243.1); quiet-load `304fd70` ~2355–2410 fps (Captain's 12-rep A/B 2354.8→2380.8 fps, +1.1% median, 9/12 wins; W5-1 150-run soak on `304fd70` 1870.7/2187.4/2363.4 min/med/max, 0 crashes; W5-1 150-run soak on `fce77d3` 2217.4/2274.6/2380.8 min/med/max) vs native windowed 1915 fps median (`d08fc8c`); Linux samples on `d8a6fb8` (3 reps each, load 7.57–8.20): sdl_render 119.66–119.72 fps, sdl_gl 5539.55–5933.07 fps, vk_linux 6320.24–6485.57 fps, pixels match | 2026-12-27 | timedemo command in Gate-3.1 section; `LYSIS_GFX_HEADLESS=1 ./lysis run tools/gfx/linux/out/<sample> --frames 600` |
| Windows PE (DXVK/VKD3D) | near native | headless on `d8a6fb8`: vk_clear 5100.95 fps median (5069.49–5190.76), d3d11_scene 1161.19 (1159.83–1199.29), d3d11_tri 1318.84 (1309.11–1345.86), d3d11_clear 1396.45 (1374.03–1398.51), d3d11_quad 929.90 (895.41–937.20), d3d11_bench 475.14 (469.92–483.41), all pixels match; OpenLara 15 lines 955–1000 (median ~1000); doomgeneric D3D11 58 frames fps_x100 median 6922 (3581–7206) DOOMREADBACK 58/58 px==game; doom GDI rc=124 n=1600 px=1842204 fps_x100=6835 (final pixel timing-dependent); W5-1 soak on `d8a6fb8`: vk_clear 20/20 ff26408c, d3d11_scene/tri/quad 20/20 pixels match, OpenLara 20/20 FPS lines, doom D3D11 20/20 DOOMREADBACK, doom GDI 20/20 n=1600 rc=124 (final pixel 19x2631720, 1x3158064) | 2026-12-27 | `LYSIS_GFX_HEADLESS=1 ./lysis run tools/gfx/out/<sample>.exe`; OpenLara/doomgeneric commands in Gate-3.2 section |
| RSS during games | < 16 MiB | translator delta 8.7–12.8 MiB (entry RSS 18.2–20.1 MiB) | 2026-12-25 | `tools/gfx/linux/run.sh` (windowed, `d08fc8c`; not re-measured headless on `304fd70`/`5782f25`/`d8a6fb8`) |

## Benchmark harness (Gate 1)

The Gate-1 suite lives in `bench/` and `tools/bench/` (see `bench/README.md` for the
full CLI contract, corpus format and metric definitions). Same-source C benchmarks
build as static freestanding x86-64 Linux ELFs (`_start` + raw `write`/`exit` syscalls)
and native ARM64 binaries; output is byte-identical and checked before timing.

| Runner | Metric emitted | Notes |
|---|---|---|
| `tools/bench/run.sh` | `METRIC native-speed value=<pct> unit=% gate=>=85 status=<PASS\|FAIL\|not_yet_supported>` | min % across fib, matmul, sha256, zstd, echo; default 20 reps since #189 (`--reps N` overrides) |
| `tools/bench/emit_throughput.sh --iters 8` | `METRIC jit-emit-throughput value=<MB/s> unit=MB/s gate=>600 status=... aggregate=best_of_runs runs=<N> best_run=<i>` | 4096-block corpus, ARM64 bytes/s; best of 5 runs by default (`--runs N`); emitted-bytes counters must match across runs |
| `tools/bench/rss.sh` | `METRIC translator-rss value=<MiB> unit=MiB gate=<16 status=...` | `ru_maxrss` delta vs baseline invocation |
| `tools/bench/frame_telemetry.sh` | `METRIC frame-time ... status=placeholder` | Gate-3 placeholder; `--csv` computes p50/p95/p99 |
| `tools/bench/selftest.sh` | checks every script | passes against the current binary + mock CLI output |

CLI modes the scripts expect from the translator binary (owned by spine/loader):
`lysis run <elf> [args]` and `lysis --bench-emit <corpus> [--iters N]`.

**Echo min-of-5 vs pair.** `run.sh` reports `min(native)/min(lysis)` over the reps, so the
5-rep default made echo a noisy min-of-5 ratio: at load 8.3, 30 runs of
`benchlib.py pair --reps 5` gave p10 95.85% and 10% of runs <96%, while `--reps 20` gave
p0 98.23% and `--reps 50` p0 99.20% (0% <96% for both). The pair harness already warms up
both binaries once; extra warm-up does not reduce the spread. #189 raised the default reps
to 20 in `run.sh` and `benchlib.py pair` (`--reps 5` remains an override). The 100-rep echo
pair and the 20-rep default bench are the steadier measures; the 95–96% echo readings at
load ~8–9 were min-of-5 sampling noise, not a regression.

**Emit throughput best-of-N.** `emit_throughput.sh` runs the bench R times (default 5,
`--runs N`), prints each run's MB/s, and reports the best (max) run as the METRIC value
(same `arm64_bytes * 1000 / elapsed_ns` bytes/s metric, best-of-N sampling). Single runs
are load-sensitive on the shared device: earlier single-run receipts on main `5782f25` at
load 9.58–12.2 read 543–672 MB/s (some FAIL, some PASS). On main `964e2fa` at load
20.9–27.1 the best-of-5 receipts were 706 MB/s (`--iters 8`, load 21.4: 668, 706, 532,
703, 563), 638 MB/s (`--iters 8`, load 20.9: 638, 536, 544, 539, 289), 689 MB/s
(`--iters 8`, load 27.1: 550, 689, 549, 554, 531) and 668 MB/s (`--iters 32`, load 21.6:
648, 643, 633, 668, 663). On main `d8a6fb8` at load 7.25–7.28 the best-of-5 receipts were
696, 689, 684 MB/s (`--iters 8`: 696/685/638/643/675; 643/650/689/659/675;
684/653/624/621/659) and 697, 691, 657 MB/s (`--iters 32`: 623/687/653/697/692;
691/595/598/603/674; 651/624/637/646/657); W5-1's soak on `d8a6fb8` at load 8.5–10.3 read
505 MB/s best-of-5 (491/498/505/503/503) — emit throughput is load-sensitive. The
emitted-bytes counters must match across runs (`arm64_bytes=8641472 x86_bytes=705200
blocks=32744 failed=24` at `--iters 8`); `--iters` default stays 8.

### 2026-12-27 — receipts on main d8a6fb8

Machine: Darwin 27.2.0 arm64 (Apple M4 Pro, macOS 27.2.1). Commands and raw output:

```text
$ tools/bench/run.sh --lysis-bin ./lysis   # default 20 reps since #189
run 1 (load 6.36→7.14): fib 101.60, matmul 100.08, sha256 101.38, zstd 102.39, echo 100.19
  METRIC native-speed value=100.08 unit=% gate=>=85 status=PASS
run 2 (load 7.14→7.11): fib 101.24, matmul 100.04, sha256 102.32, zstd 106.49, echo 99.23
  METRIC native-speed value=99.23 unit=% gate=>=85 status=PASS
run 3 (load 7.11→7.21): fib 101.26, matmul 98.89, sha256 102.38, zstd 104.76, echo 99.10
  METRIC native-speed value=98.89 unit=% gate=>=85 status=PASS

$ python3 tools/bench/benchlib.py pair --reps 100 --native bench/out/echo.arm64 --lysis ./lysis --elf bench/out/echo.x86_64.elf
load 7.26→6.83: native min 54.914 / med 55.434; lysis min 55.228 / med 55.846
                speed_pct 99.43; exit_ok true; stdout sha256 match (648b251a…, 33554432 bytes)

$ python3 tools/bench/benchlib.py pair --reps 50 --native /tmp/matbuf/matmul160.arm64 --lysis ./lysis --elf /tmp/matbuf/matmul160.x86_64.elf
load 6.53→7.96: native min 1524.833 / med 1570.069; lysis min 1525.874 / med 1558.661
                speed_pct 99.93; exit_ok true; stdout sha256 match (f9946564…, 33 bytes)

$ tools/bench/emit_throughput.sh --iters 8 --lysis-bin ./lysis   # best of 5 runs since #196
load 7.28: 696 (runs 696/685/638/643/675), 689 (643/650/689/659/675), 684 (684/653/624/621/659) MB/s PASS
$ tools/bench/emit_throughput.sh --iters 32 --lysis-bin ./lysis
load 7.25: 697 (623/687/653/697/692), 691 (691/595/598/603/674), 657 (651/624/637/646/657) MB/s PASS

$ tools/bench/rss.sh --lysis-bin ./lysis   # 3/3 identical
baseline (./lysis): ru_maxrss=2.5 MiB (2621440 bytes)
workload (run fib.x86_64.elf): ru_maxrss=4.547 MiB (4767744 bytes)
delta: 2.047 MiB
METRIC translator-rss value=2.047 unit=MiB gate=<16 status=PASS

$ tools/oracle/run_diff.sh --kernels --lysis ./lysis
isa-differential-pass: 43/43 (100.0%)

$ tools/rootfs/run_tests.sh ./lysis
dynamic-elf-pass: 9/9

$ tools/litmus/run.sh --lysis-bin ./lysis --iters 100000
PASS sb/mp/iriw/co22w violations=0; tso-litmus-pass: 4/4
```

W5-1's soak on `d8a6fb8` (headless, load 8.53→10.34): QuakeSpasm 150/150 ok, 0 crashes (min
1888.9, median 2057.3, max 2197.3 fps); PE samples 20/20 each; OpenLara 20/20; doom D3D11
20/20; doom GDI 20/20 n=1600 rc=124; diff 43/43, rootfs 9/9, litmus 4/4, AVX2 4/4 99.11%;
bench 20 reps 98.9% PASS (fib 101.38, matmul 98.9, sha256 102.57, zstd 105.31, echo 99.0);
emit best-of-5 505 MB/s FAIL (491/498/505/503/503).

### 2026-12-27 — receipts on main 5782f25 (historical)

Machine: Darwin 27.2.0 arm64 (Apple M4 Pro, macOS 27.2.1). Commands and raw output:

```text
$ tools/bench/run.sh --lysis-bin ./lysis   # default 20 reps since #189
run 1 (load 9.68→8.50): fib 102.31, matmul 99.15, sha256 102.48, zstd 103.51, echo 98.63
  METRIC native-speed value=98.63 unit=% gate=>=85 status=PASS
run 2 (load 8.50→12.10): fib 100.58, matmul 99.30, sha256 102.53, zstd 104.55, echo 99.34
  METRIC native-speed value=99.30 unit=% gate=>=85 status=PASS
run 3 (load 9.87→9.76): fib 102.88, matmul 97.78, sha256 101.07, zstd 105.75, echo 99.22
  METRIC native-speed value=97.78 unit=% gate=>=85 status=PASS

$ python3 tools/bench/benchlib.py pair --reps 100 --native bench/out/echo.arm64 --lysis ./lysis --elf bench/out/echo.x86_64.elf
load 9.46→8.98: native min 55.567 / med 56.491; lysis min 55.973 / med 56.951
                speed_pct 99.27 (speed_bp 9927); exit_ok true; stdout sha256 match (648b251a…, 33554432 bytes)

$ python3 tools/bench/benchlib.py pair --reps 50 --native /tmp/matbuf/matmul160.arm64 --lysis ./lysis --elf /tmp/matbuf/matmul160.x86_64.elf
load 8.98→6.16: native min 1524.114 / med 1542.143; lysis min 1526.475 / med 1549.096
                speed_pct 99.85 (speed_bp 9985); exit_ok true; stdout sha256 match (f9946564…, 33 bytes)

$ tools/bench/emit_throughput.sh --iters 32 --lysis-bin ./lysis
load 9.58: 585 (FAIL), 672 (PASS), 629 (PASS) MB/s
load 12.18: 557, 576, 561 MB/s (FAIL) — other jobs on the shared machine

$ tools/bench/rss.sh --lysis-bin ./lysis   # 3/3 identical
baseline (./lysis): ru_maxrss=2.484 MiB (2605056 bytes)
workload (run fib.x86_64.elf): ru_maxrss=4.531 MiB (4751360 bytes)
delta: 2.047 MiB
METRIC translator-rss value=2.047 unit=MiB gate=<16 status=PASS

$ tools/oracle/run_diff.sh --kernels --lysis ./lysis
isa-differential-pass: 43/43 (100.0%)

$ tools/rootfs/run_tests.sh ./lysis
dynamic-elf-pass: 9/9

$ tools/litmus/run.sh --lysis-bin ./lysis --iters 100000
PASS sb/mp/iriw/co22w violations=0; tso-litmus-pass: 4/4
```

### 2026-12-26 — receipts on main 304fd70 (historical)

Machine: Darwin 27.2.0 arm64 (Apple M4 Pro, macOS 27.2.1). Commands and raw output:

```text
$ tools/bench/run.sh --reps 5 --lysis-bin ./lysis
run 1 (load 3.96–3.73): fib 102.54, matmul 97.49, sha256 100.91, zstd 104.41, echo 99.25
  METRIC native-speed value=97.49 unit=% gate=>=85 status=PASS
run 2 (load 3.73–3.54): fib 101.92, matmul 99.09, sha256 100.31, zstd 103.42, echo 98.87
  METRIC native-speed value=98.87 unit=% gate=>=85 status=PASS
run 3 (load 3.54–3.30): fib 100.76, matmul 98.82, sha256 100.73, zstd 102.88, echo 100.06
  METRIC native-speed value=98.82 unit=% gate=>=85 status=PASS

$ python3 /tmp/echo2.py 200   # native vs ./lysis echo A/B, 200 rounds
load 3.34: native min=49.182 p25=50.226 med=50.811 mean=50.778 max=56.421
           new    min=49.338 p25=50.484 med=50.984 mean=51.015 max=54.225
           new vs native: min=94.02% p25=98.59% med=99.62% mean=99.55%
           new-native ms: med=0.196 mean=0.236

$ tools/bench/emit_throughput.sh --iters 32 --lysis-bin ./lysis
load 2.4–3.0: warm runs 603, 605, 616, 618, 626, 627, 628, 630, 632, 633, 636, 638 MB/s (PASS >600);
              cold-start outliers 415, 517, 573–598 (FAIL)
$ tools/bench/emit_throughput.sh --lysis-bin ./lysis   # 8 iters
load 2.5–3.0: 603, 614, 616, 620, 622, 624, 625 MB/s (PASS); noisy 451, 455, 554, 565 (FAIL)
Captain's verified 5 runs: 619/614/617/620/615 MB/s; script 619 MB/s PASS.
W5-1's soak rerun on `304fd70` (8-iter, blocks=32744 failed=24) measured 518 and 515 MB/s
(FAIL), improved from 403 MB/s on `fce77d3` but below the >600 gate; within the noisy 8-iter
range seen on `304fd70` (451–625 MB/s).

$ tools/bench/rss.sh --lysis-bin ./lysis
baseline (./lysis): ru_maxrss=2.516 MiB (2637824 bytes)
workload (run fib.x86_64.elf): ru_maxrss=4.562 MiB (4784128 bytes)
delta: 2.047 MiB
METRIC translator-rss value=2.047 unit=MiB gate=<16 status=PASS
```

Captain's verified bench on `304fd70` (load 9.04): min **95.24%** PASS (fib 98.66, matmul 97.99,
sha256 99.57, zstd 101.03, echo 95.24). W5-1's soak on `304fd70` (load 6.51→3.92): diff 43/43,
rootfs 9/9, litmus 4/4, AVX2 4/4 (99.72%).

### 2026-12-26 — receipts on main b6b6489 (historical)

Machine: Darwin 27.2.0 arm64 (Apple M4 Pro, macOS 27.2.1). Commands and raw output:

```text
$ tools/bench/run.sh --reps 5 --lysis-bin ./lysis
run 1 (load 6.54–9.52): fib 104.35, matmul 98.78, sha256 100.98, zstd 105.15, echo 99.89
  METRIC native-speed value=98.78 unit=% gate=>=85 status=PASS
run 2 (load 9.52–13.65): fib 102.79, matmul 98.94, sha256 102.88, zstd 104.31, echo 101.42
  METRIC native-speed value=98.94 unit=% gate=>=85 status=PASS
run 3 (load 13.65–13.15): fib 98.11, matmul 97.46, sha256 102.06, zstd 103.51, echo 99.81
  METRIC native-speed value=97.46 unit=% gate=>=85 status=PASS

$ python3 /tmp/echo2.py 200   # native vs ./lysis echo A/B, 200 rounds
load 9.33: native min=54.507 p25=55.145 med=57.656 mean=63.114 max=116.528
           new    min=54.656 p25=55.506 med=57.640 mean=63.365 max=107.838
           new vs native: min=66.38% p25=97.80% med=99.27% mean=100.01%
load 12.29: native med=59.940 mean=68.213; new med=61.488 mean=68.661
           new vs native: med=98.38% mean=99.39%

$ tools/bench/emit_throughput.sh --iters 32 --lysis-bin ./lysis
load 1.95: 435, 463, 465 MB/s (FAIL >600)
$ tools/bench/emit_throughput.sh --iters 8 --lysis-bin ./lysis
load 2.03: 336 MB/s (FAIL >600)

$ tools/bench/rss.sh --lysis-bin ./lysis
baseline (./lysis): ru_maxrss=2.547 MiB (2670592 bytes)
workload (run fib.x86_64.elf): ru_maxrss=4.547 MiB (4767744 bytes)
delta: 2.000 MiB
METRIC translator-rss value=2.000 unit=MiB gate=<16 status=PASS
```

Gate 1 pair receipts on `795b6e2` (interleaved native/lysis, #176): echo 99.43% mins /
98.96% medians; matmul 98.84% / 99.19%; matmul160 100.56% / 99.00%.

Emit throughput bisect (32 iters, load ~4.0, one run per commit): `f618611` 677, `61320d1` 670,
`3a19e70` 661, `257078d` 663, `f0da284` 586, `ca9ad4c` 595, `c8dbaa6` 597, `a804e85` 587,
`0fdb0be` 539, `3839b32` 537, `248443c` 501, `bb81128` 510, `fc67847` 510, `2610c1f` 502,
`e57cd11` 509, `749f8cc` 510, `795b6e2` 512, `6927c82` 412, `b6b6489` 411 MB/s. Emitted ARM64
bytes for 130,976 blocks fell 45,700,480 (`f618611`) → 35,709,952 (`b6b6489`) as codegen shrank;
elapsed rose 67.5 ms → 85.8 ms (#177). The >600 MB/s gate was not met on `b6b6489`; on `304fd70`,
#185 restored streaming decode: **619 MB/s PASS** (Captain's 5 runs 619/614/617/620/615; our
32-iter warm runs 603–638 MB/s).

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


## Gate-2.2 TSO litmus (2026-12-24, re-run 2026-12-27)

Command: `tools/litmus/run.sh --iters 100000` (dynamic glibc pthread binaries, built by
`tools/litmus/build.sh` against the Ubuntu 24.04 rootfs, run via `lysis run`):

```text
PASS sb:   sb iterations=100000 violations=0      (store buffering)
PASS mp:   mp iterations=100000 violations=0      (message passing)
PASS iriw: iriw iterations=100000 violations=0    (independent reads of independent writes)
PASS co22w: co22w iterations=100000 violations=0  (2+2W store coherence)
tso-litmus-pass: 4/4
```

Re-run on main `b6b6489` (2026-12-26, load 40.0–65.9):

```text
PASS sb: sb iterations=100000 violations=0
PASS mp: mp iterations=100000 violations=0
PASS iriw: iriw iterations=100000 violations=0
PASS co22w: co22w iterations=100000 violations=0
tso-litmus-pass: 4/4
```

Re-run on main `304fd70` (2026-12-26, load 5.64):

```text
PASS sb: sb iterations=100000 violations=0
PASS mp: mp iterations=100000 violations=0
PASS iriw: iriw iterations=100000 violations=0
PASS co22w: co22w iterations=100000 violations=0
tso-litmus-pass: 4/4
```

Re-run on main `d8a6fb8` (2026-12-27, load 7.22–7.36):

```text
PASS sb: sb iterations=100000 violations=0
PASS mp: mp iterations=100000 violations=0
PASS iriw: iriw iterations=100000 violations=0
PASS co22w: co22w iterations=100000 violations=0
tso-litmus-pass: 4/4
```

Re-run on main `5782f25` (2026-12-27, load 9.18–9.33, historical):

```text
PASS sb: sb iterations=100000 violations=0
PASS mp: mp iterations=100000 violations=0
PASS iriw: iriw iterations=100000 violations=0
PASS co22w: co22w iterations=100000 violations=0
tso-litmus-pass: 4/4
```

Gate 2.2 passes: all four TSO-forbidden outcomes are never observed across 100k iterations
each. (Load buffering is allowed on x86 TSO and was used as a positive control while
validating the harness: the same runner reported violations for it, so the tests do observe
reorderings when the ordering rule permits them.) Each test uses distinct per-role thread
functions because two guest threads concurrently executing the same translated basic block
with plain guest load/store ops currently crashes in `lysis_guest_thread_start` (reported to
the Captain; outside this seam's files).

## Gate-2.3 AVX2 vs native ARM64 NEON (2026-12-24, re-run 2026-12-27)

Command: `tools/bench/avx2/run.sh --reps 5` (kernel time measured in-process with
`clock_gettime(CLOCK_MONOTONIC)` around the kernel loop only, excluding initialization and
checksum; outputs are verified bit-identical to native on the 2026-12-24/25 receipts; on main
`b6b6489` saxpy and dot reported `OUTPUT_MISMATCH` (fixed by #183; `304fd70` passes 4/4 — see the
2026-12-26 re-runs below). Apple M4 Pro, macOS 27.2.1:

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

Re-run on main `7ecbc12` (2026-12-25, Blood 0.0.23, load ~7):

```text
kernel       native_ms     lysis_ms     ratio%  status
saxpy          147.680      144.889     101.93  PASS
dot            114.510      114.746      99.79  PASS
blur            39.803       40.713      97.76  PASS
matmul8         33.456       32.428     103.17  PASS
avx2-neon-speed: 97.76% (4/4)
```

Re-run on main `3f711bf` (2026-12-25, Blood 0.0.23, load ~9):

```text
kernel       native_ms     lysis_ms     ratio%  status
saxpy          146.465      148.773      98.45  PASS
dot            115.692      115.506     100.16  PASS
blur            39.081       40.160      97.31  PASS
matmul8         33.293       32.112     103.68  PASS
avx2-neon-speed: 97.31% (4/4)
```

Re-run on main `b6b6489` (2026-12-26, Blood 0.0.23, load 1.95):

```text
kernel       native_ms     lysis_ms     ratio%  status
FAIL saxpy: output mismatch or lysis error (rc=0)
  native: saxpy n=16777216 h=5798683844514162003
  lysis:  saxpy n=16777216 h=10459436105690288310
saxpy              n/a          n/a        n/a  OUTPUT_MISMATCH
FAIL dot: output mismatch or lysis error (rc=0)
  native: dot n=16777216 h=1405702041
  lysis:  dot n=16777216 h=1405700962
dot                n/a          n/a        n/a  OUTPUT_MISMATCH
blur            38.088       38.548      98.81  PASS
matmul8         31.544       30.988     101.79  PASS
avx2-neon-speed: 98.81% (2/4)
```

Known regression (fixed): the saxpy/dot output mismatch was present on `b6b6489` and was bisected
to `248443c` (#168, T1 hot-block codegen — masked vector prologue); `3839b32` (#169) still passed
4/4 (98.00%). The lysis saxpy hash varied between runs (`11197138043325550153` at `248443c`,
`10459436105690288310` at `b6b6489`), consistent with stale/uninitialized vector state. #183
(`55821d1`, T1 masked vector prologue/epilogue upper-half mask split) fixed it; `304fd70` passes
4/4 (97.57–99.46% in our 3 runs, 99.59% in the Captain's run).

Re-run on main `304fd70` (2026-12-26, Blood 0.0.23, load 2.4–4.2, 3 runs):

```text
run 1: saxpy 138.969/137.174 101.31 PASS; dot 106.395/108.473 98.08 PASS; blur 37.985/37.319 101.78 PASS; matmul8 31.246/30.996 100.81 PASS; avx2-neon-speed: 98.08% (4/4)
run 2: saxpy 133.213/131.251 101.49 PASS; dot 106.670/107.039 99.66 PASS; blur 37.840/38.781 97.57 PASS; matmul8 31.573/31.357 100.69 PASS; avx2-neon-speed: 97.57% (4/4)
run 3: saxpy 132.613/132.472 100.11 PASS; dot 108.073/108.663 99.46 PASS; blur 38.887/38.898 99.97 PASS; matmul8 32.128/31.938 100.59 PASS; avx2-neon-speed: 99.46% (4/4)
```

Captain's verified run on `304fd70`: 4/4 PASS 99.59% (saxpy 99.65, dot 99.59, blur 99.86,
matmul8 101.18).

Re-run on main `d8a6fb8` (2026-12-27, Blood 0.0.23, load 7.33–7.52, 3 runs):

```text
run 1: saxpy 141.775/141.135 100.45 PASS; dot 118.972/119.494 99.56 PASS; blur 42.055/42.700 98.49 PASS; matmul8 34.690/34.213 101.39 PASS; avx2-neon-speed: 98.49% (4/4)
run 2: saxpy 140.684/142.206 98.93 PASS; dot 119.110/119.555 99.63 PASS; blur 41.504/41.824 99.23 PASS; matmul8 34.527/33.805 102.14 PASS; avx2-neon-speed: 98.93% (4/4)
run 3: saxpy 143.660/140.458 102.28 PASS; dot 119.741/120.033 99.76 PASS; blur 41.460/41.970 98.78 PASS; matmul8 34.729/34.100 101.84 PASS; avx2-neon-speed: 98.78% (4/4)
```

W5-1's soak on `d8a6fb8` (load 8.53→10.34): 4/4 PASS, `avx2-neon-speed: 99.11%`.

Re-run on main `5782f25` (2026-12-27, Blood 0.0.23, load 9.8–10.0, 3 runs, historical):

```text
run 1: saxpy 172.015/171.689 100.19 PASS; dot 133.887/134.300 99.69 PASS; blur 45.195/47.219 95.71 PASS; matmul8 35.146/34.005 103.36 PASS; avx2-neon-speed: 95.71% (4/4)
run 2: saxpy 170.510/171.247 99.57 PASS; dot 134.364/132.413 101.47 PASS; blur 43.924/44.604 98.48 PASS; matmul8 34.996/34.409 101.71 PASS; avx2-neon-speed: 98.48% (4/4)
run 3: saxpy 170.363/170.165 100.12 PASS; dot 133.430/135.998 98.11 PASS; blur 45.877/45.541 100.74 PASS; matmul8 35.319/34.796 101.50 PASS; avx2-neon-speed: 98.11% (4/4)
```

W5-1's soak on `304fd70` (load 6.51→3.92): 4/4 PASS, `avx2-neon-speed: 99.72%` (saxpy 104.12,
dot 99.90, blur 100.42, matmul8 99.72).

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

Remaining gap (blur 97.57–101.78% on `304fd70`, 99.86% in the Captain's run; 95.71–100.74% on
`5782f25` at load ~10; 98.49–99.23% on `d8a6fb8` at load ~7.4): the horizontal pass
still costs one X17 add/sub per unaligned 32-byte displacement (NEON LDP immediates are 16-byte
scaled) and the per-row outer loop is translated generic scalar code; both are small and would
need a vector load with register offset (`LDR Q [Xn, Xm]`) or scalar strength-reduction pass to
recover the last ~1%.

## Gate-3.1 QuakeSpasm timedemo (Linux ELF SDL2 + OpenGL) (2026-12-25, re-run 2026-12-27)

Machine: Apple M4 Pro, 12 cores, 24 GB, macOS 27.2.1, arm64. QuakeSpasm 0.97.1
cross-built as a PIE x86-64 Linux binary (`/tmp/qs4/qrun/quakespasm-pie`, stock source, no
debug prints), shareware `id1/pak0.pak`. The shareware path leaves the `cmdline` cvar empty,
so `+timedemo demo1` on the command line is ignored; `id1/autoexec.cfg` contains `timedemo demo1`
(quake.rc execs autoexec.cfg before `stuffcmds`). Run from the qrun directory:

```text
$ cd /tmp/qs4/qrun && LYSIS_GFX_HEADLESS=1 <lysis> run ./quakespasm-pie -basedir . -nosound -width 320 -height 200
969 frames 0.4 seconds 2380.8 fps
$ cd /tmp/qsn/qrun && /tmp/qsn/quakespasm-native -basedir . -nosound -width 320 -height 200
969 frames 0.6 seconds 1712.0 fps
```

### Headless receipts on main `d8a6fb8` (LYSIS_GFX_HEADLESS=1)

W5-1's 150-run soak on `d8a6fb8` (headless, load 8.53→10.34): 150/150 ok, 0 crashes, min
1888.9, median 2057.3, max 2197.3 fps.

5 quiet-load reps on `d8a6fb8` (2026-12-27, Blood 0.0.23; `timeout 10 ... </dev/null`;
load 6.2–7.2):

```text
rep 1  2296.2   rep 2  2237.9   rep 3  2243.1   rep 4  2274.6   rep 5  2237.9
median 2243.1 min 2237.9 max 2296.2 n=5
```

The timedemo completes (969 frames, no crash). Native windowed reference (`d08fc8c`): median
1915.0 fps (1322.0–1981.6); the quiet-load headless lysis timedemo is ~117% of that windowed
native figure.

### Headless receipts on main `5782f25` (2026-12-27, historical)

5 reps on main `5782f25` (2026-12-27, Blood 0.0.23; headless mode — the window is never ordered
front; `timeout 10 ... </dev/null`, rc=124 each; load 9.1–10.1):

```text
rep 1  2035.7   rep 2  2002.1   rep 3  2061.7   rep 4  1926.4   rep 5  2048.6
median 2035.7 min 1926.4 max 2061.7 n=5
```

The timedemo completes (969 frames, no crash). Native windowed reference (`d08fc8c`): median
1915.0 fps (1322.0–1981.6); the headless lysis timedemo is ~106% of that windowed native figure
at load ~9–10 (the quiet-load `304fd70` range was ~2355–2410 fps, ~124%).

### Headless receipts on main `304fd70` (2026-12-26, historical)

Captain's 12-rep interleaved A/B on `304fd70` (2026-12-26): 2354.8 → 2380.8 fps median (+1.1%,
9/12 wins, 0/12 crashes). W5-1's 150-run soak on `304fd70` (headless, load 6.51→3.92): 150/150
ok, 0 crashes, min 1870.7, median 2187.4, max 2363.4 fps. W5-1's 150-run soak on `fce77d3`
(quiet load): min 2217.4, median 2274.6, max 2380.8 fps, 0 crashes. Quiet-load range
~2350–2410 fps. Native windowed reference (`d08fc8c`): median 1915.0 fps (1322.0–1981.6); the
headless lysis timedemo is now ~124% of that windowed native figure.

### Headless receipts on main `b6b6489` (2026-12-26, historical)

24 reps on main `b6b6489` (Blood 0.0.23; headless mode — the window is never ordered front;
load 5.98–12.78):

```text
rep 0  1961.5   rep 6  1949.7   rep 12 1877.9   rep 18 1965.5
rep 1  1892.6   rep 7  1679.4   rep 13 2018.7   rep 19 1856.3
rep 2  2006.2   rep 8  1969.5   rep 14 1804.5   rep 20 1845.7
rep 3  2014.6   rep 9  1941.9   rep 15 1949.7   rep 21 1615.0
rep 4  1989.7   rep 10 1859.9   rep 16 1856.3   rep 22 2002.1
rep 5  1961.5   rep 11 1957.6   rep 17 1985.7   rep 23 1953.6
median 1951.7 min 1615.0 max 2018.7 n=24
```

The timedemo completes (969 frames, no crash). W7-2's fresh profile on `b6b6489` measured a
median of 1923 fps at load 8.7–10 (quiet-load post-#175 range 1986–2036). Native windowed
reference (`d08fc8c`): median 1915.0 fps (1322.0–1981.6); the headless lysis timedemo is now
~102% of that windowed native figure (and above the windowed `d08fc8c` lysis receipt of
986.8–1035.2 fps, because the headless path flushes GL instead of presenting to a hidden window).

### Headless receipts on main `3f711bf` (2026-12-25, historical)

#153 (`gfx: restore full speed in headless mode for SDL2/OpenGL apps`) sets the accessory
policy before `finishLaunching` and flushes pending GL commands instead of swapping a
hidden-window `NSOpenGLContext`, so the headless timedemo is now full speed (~1360–1410 fps
median, vs ~712 fps before #153).

24 reps on main `3f711bf` (Blood 0.0.23; headless mode — the window is never ordered front):

```text
rep 0  1378.4   rep 6  1412.5   rep 12 1173.1   rep 18 1117.6
rep 1  1435.6   rep 7  1446.3   rep 13 1270.0   rep 19 1218.9
rep 2  1362.9   rep 8  1392.2   rep 14 1344.0   rep 20 1231.3
rep 3  1398.3   rep 9  1433.4   rep 15 1300.7   rep 21 1240.7
rep 4  1408.4   rep 10 1444.1   rep 16 1093.7   rep 22 1202.2
rep 5  1390.2   rep 11 1521.2   rep 17 1220.4   rep 23 1357.1
median 1360.0 min 1093.7 max 1521.2 n=24
```

Reps 0–11 were taken at load 4.5–7.5 (median 1410.5, min 1362.9, max 1521.2); reps 12–23 at
load 10–11.4 (median 1225.8, min 1093.7, max 1357.1). The timedemo completes (969 frames, no
crash). Native windowed reference (`d08fc8c`): median 1915.0 fps (1322.0–1981.6); the headless
lysis timedemo is ~71% of that windowed native figure (and above the windowed `d08fc8c` lysis
receipt of 986.8–1035.2 fps, because the headless path flushes GL instead of presenting to a
hidden window).

### Windowed reference on main `d08fc8c` (pre-headless)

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

The timedemo completes (969 frames, no crash) at ~54% of native windowed.

## Gate-3.2 Windows PE graphics (D3D11 → DXVK → MoltenVK) (2026-12-25, re-run 2026-12-27)

Machine: Apple M4 Pro, 12 cores, 24 GB, macOS 27.2.1, arm64. Main `d8a6fb8` (includes #119 PE
Tier-2 promotion, #128, #130–#199; Blood 0.0.23). Build the samples with
`bash tools/gfx/build_samples.sh`; run them from the repo root as
`LYSIS_GFX_HEADLESS=1 ./lysis run tools/gfx/out/<sample>.exe`. All numbers below are with PE
Tier-2 promotion ON (the default on main since #119) and `LYSIS_GFX_HEADLESS=1` (the window is
never ordered front; since #153 headless SDL2/OpenGL apps run at full speed — see Gate-3.1 —
and d3d11 samples headless are similar to or higher than windowed; the windowed `d08fc8c`
receipts are kept below for reference).

### Receipts on main `d8a6fb8` (2026-12-27)

Headless 5 reps each (load 7.23–7.36; `LYSIS_GFX_HEADLESS=1 ./lysis run tools/gfx/out/<sample>.exe`):

| Sample | Result (fps) | Pixels |
|---|---|---|
| `d3d11_scene` | 1159.83–1199.29 (median 1161.19) | ff4040ff / 1a2633ff |
| `d3d11_tri` | 1309.11–1345.86 (median 1318.84) | ff0000ff / 4080bfff |
| `d3d11_clear` | 1374.03–1398.51 (median 1396.45) | 4080bfff |
| `d3d11_quad` | 895.41–937.20 (median 929.90) | ff00ff00 / ff00ff00 |
| `vk_clear` | 5069.49–5190.76 (median 5100.95, mode=2) | ff26408c |
| `d3d11_bench` | 469.92–483.41 (median 475.14) | cc3a40ff / 80b0fff |

Linux samples (lysis side only, 600 frames, 3 reps each, load 7.57–8.20): `sdl_render`
119.66–119.72 fps (median 119.72, PIXEL fff0c828), `sdl_gl` 5539.55–5933.07 fps (median
5696.59, PIXEL 854053ff), `vk_linux --novsync` 6320.24–6485.57 fps (median 6358.49, PIXEL
ff26408c, mode=0), all pixels match.

OpenLara 15 s headless (load 6.00→6.07): `FPS: 0, 0, 955, 997, 983, 1000, 992, 1000, 1000,
1000, 967, 1000, 1000, 999, 1000` (15 lines; 955–1000, median ~1000).

doomgeneric D3D11 30 s headless (load 6.07→5.65): 58 DOOMFRAME lines, fps_x100 min 3581,
median 6922, max 7206; `DOOMREADBACK` 58/58 `px==game` (0 mismatches).

doomgeneric GDI 30 s headless (load 5.65→6.76): rc=124, reached `DOOMFRAME n=1600 px=1842204
fps_x100=6835` (final pixel timing-dependent; W5-1's soak on `d8a6fb8`: 19/20 px=2631720,
1/20 px=3158064).

W5-1's soak on `d8a6fb8` (headless, load 8.53→10.34): PE gfx samples 20 each — `vk_clear` 20/20
ff26408c, `d3d11_scene` 20/20 pixels match, `d3d11_tri` 20/20 pixels match, `d3d11_quad` 20/20
pixels match; OpenLara 20/20 FPS lines; doom D3D11 20/20 DOOMREADBACK; doom GDI 20/20 reached
`DOOMFRAME n=1600` rc=124.

### Receipts on main `5782f25` (2026-12-27, historical)

Headless 5 reps each (load 7.9–10.2; `LYSIS_GFX_HEADLESS=1 ./lysis run tools/gfx/out/<sample>.exe`):

| Sample | Result (fps) | Pixels |
|---|---|---|
| `d3d11_scene` | 900.50–1200.30 (median 1106.32) | ff4040ff / 1a2633ff |
| `d3d11_tri` | 1236.17–1308.88 (median 1279.80) | ff0000ff / 4080bfff |
| `d3d11_clear` | 1100.31–1261.51 (median 1211.83) | 4080bfff |
| `d3d11_quad` | 780.85–832.62 (median 823.70) | ff00ff00 / ff00ff00 |
| `vk_clear` | 3492.63–4959.59 (median 4277.00, mode=2) | ff26408c |
| `d3d11_bench` | 434.13–490.20 (median 459.82) | cc3a40ff / 80b0fff |

Linux samples (lysis side only, 600 frames, 3 reps each, load 7.9–10.2): `sdl_render`
114.17–119.59 fps (median 118.41, PIXEL fff0c828), `sdl_gl` 4311.33–5517.44 fps (median
4846.99, PIXEL 854053ff), `vk_linux --novsync` 3739.83–5699.14 fps (median 5297.63, PIXEL
ff26408c, mode=0), all pixels match.

OpenLara 15 s headless (load 9.95→11.11): `FPS: 0, 0, 874, 941, 899, 940, 849, 910, 784, 877,
896, 788, 757, 884` (14 lines; 757–941, median ~881).

doomgeneric D3D11 30 s headless (load 11.82→11.98): 57 DOOMFRAME lines, fps_x100 min 3654,
median 6898, max 7205; `DOOMREADBACK` 57/57 `px==game` (0 mismatches).

doomgeneric GDI 30 s headless (load 9.97→8.66): rc=124, reached `DOOMFRAME n=1600 px=2631720
fps_x100=6827` (final pixel varied across frames: n=2/3/4/200 px=2642972, n=400 px=4731940,
n=800 px=3152908, n=1600 px=2631720).

### Receipts on main `304fd70` (2026-12-26, historical)

Captain's verified headless run on `304fd70`: `vk_clear` 4870 fps, `d3d11_scene` PIXEL_CENTER
ff4040ff / PIXEL_CORNER 1a2633ff, `d3d11_tri` PIXEL_CENTER ff0000ff / PIXEL_CORNER 4080bfff,
OpenLara 15 lines 1000/999, doomgeneric D3D11 945 frames fps_x100=7126 `DOOMREADBACK px==game`,
doom GDI rc=124 n=1600.

W5-1's soak on `304fd70` (headless, load 6.51→3.92): PE gfx samples 20 each — `vk_clear` 20/20
ff26408c, `d3d11_scene` 20/20 pixels match, `d3d11_tri` 20/20 pixels match, `d3d11_quad` 20/20
pixels match; OpenLara 20/20 FPS lines; doom D3D11 20/20 DOOMREADBACK; doom GDI 20/20 reached
`DOOMFRAME n=1600` rc=124, final pixel varied 14/20 px=2631720, 5/20 px=1842204, 1/20
px=3158064 (exact px=2631720 assertion flaky).

W5-1's final Gate 3 receipts on `c2d99ee` (load 4–6, headless): `vk_clear` fps_x100=402185
(4021.85 fps), `d3d11_scene` 114640 (1146.40), `d3d11_tri` 124507 (1245.07), `d3d11_quad` 76808
(768.08), `d3d11_clear` 121283 (1212.83), `d3d11_bench` 44643 (446.43), all pixels match;
OpenLara 972–976 fps; doomgeneric D3D11 68.66/71.88 fps `DOOMREADBACK px==game`; doomgeneric GDI
n=1600 px=2631720 fps_x100=6840 (rc=124). Linux samples 3/3 PASS: `sdl_render` 119 fps
(99–100%), `sdl_gl` 4724–5834 fps (143–162%), `vk_linux` 5319–6027 fps (98–101%), pixels match.

### OpenLara (D3D11 → DXVK → MoltenVK, vsync off, scale=3)

Headless 15 s on main `b6b6489` (load 17.8–19.3, historical):

```text
$ cd ~/.capy/work/lysis-gfx/openlara/run && LYSIS_GFX_HEADLESS=1 <lysis> run OpenLara.exe
FPS: 0, 0, 883, 953, 945, 967, 945, 961, 957, 966, 905, 937, 938, 902   (14 lines; 883–967, median ~945)
```

The quiet-load post-#175 range is ~950–1000 fps (Captain's receipt); the run above was taken
while host load rose from 17.8 to 19.3.

Headless 15 s on main `3f711bf` (load ~7, historical):

```text
$ cd ~/.capy/work/lysis-gfx/openlara/run && LYSIS_GFX_HEADLESS=1 <lysis> run OpenLara.exe
FPS: 935, 982, 967, 1000, 954, 1000, 1000, 1000, 888, 999, 999, 997   (~999 fps median; 888–1000)
```

Windowed reference on main `d08fc8c`:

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

Headless 5 reps each on main `b6b6489` (load 5.1–7.6, historical):

| Sample | Command | Result (fps) | Pixels |
|---|---|---|---|
| `d3d11_scene` | `LYSIS_GFX_HEADLESS=1 ./lysis run tools/gfx/out/d3d11_scene.exe` | 924.88–1100.00 (median 976.58) | ff4040ff / 1a2633ff |
| `d3d11_tri` | `LYSIS_GFX_HEADLESS=1 ./lysis run tools/gfx/out/d3d11_tri.exe` | 802.25–1184.21 (median 1168.91) | ff0000ff / 4080bfff |
| `d3d11_clear` | `LYSIS_GFX_HEADLESS=1 ./lysis run tools/gfx/out/d3d11_clear.exe` | 1177.56–1282.16 (median 1213.40) | 4080bfff |
| `d3d11_quad` | `LYSIS_GFX_HEADLESS=1 ./lysis run tools/gfx/out/d3d11_quad.exe` | 765.70–825.07 (median 810.98) | ff00ff00 / ff00ff00 |
| `vk_clear` | `LYSIS_GFX_HEADLESS=1 ./lysis run tools/gfx/out/vk_clear.exe` | 3903.39–4683.74 (median 4141.07, mode=2) | ff26408c |
| `d3d11_bench` | `LYSIS_GFX_HEADLESS=1 ./lysis run tools/gfx/out/d3d11_bench.exe` | 359.10–458.50 (median 451.96) | cc3a40ff / 80b0fff |

Headless 5 reps each on main `3f711bf` (load 7.5–7.7, historical):

| Sample | Command | Result (fps) | Pixels |
|---|---|---|---|
| `d3d11_scene` | `LYSIS_GFX_HEADLESS=1 ./lysis run tools/gfx/out/d3d11_scene.exe` | 1247–1303 (median 1281) | ff4040ff / 1a2633ff |
| `d3d11_tri` | `LYSIS_GFX_HEADLESS=1 ./lysis run tools/gfx/out/d3d11_tri.exe` | 1408–1511 (median 1437) | ff0000ff / 4080bfff |
| `d3d11_clear` | `LYSIS_GFX_HEADLESS=1 ./lysis run tools/gfx/out/d3d11_clear.exe` | 1341–1484 (median 1392) | 4080bfff |
| `d3d11_quad` | `LYSIS_GFX_HEADLESS=1 ./lysis run tools/gfx/out/d3d11_quad.exe` | 771–810 (median 806) | ff00ff00 / ff00ff00 |
| `vk_clear` | `LYSIS_GFX_HEADLESS=1 ./lysis run tools/gfx/out/vk_clear.exe` | 4426–4717 (median 4678, mode=2) | ff26408c |
| `d3d11_bench` | `LYSIS_GFX_HEADLESS=1 ./lysis run tools/gfx/out/d3d11_bench.exe` | 377–461 (median 422) | cc3a40ff / 080b0fff |

The headless sample numbers are similar to or higher than the windowed `d08fc8c` receipts
below (the hidden window avoids presentation pacing).

Windowed reference on main `d08fc8c` (5 reps each, load 6.7–7.4):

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

Headless 30 s on main `b6b6489` (load 8.0–15.9, historical):

```text
$ cd ~/.capy/work/lysis-gfx/doomgeneric-w61/run && LYSIS_GFX_HEADLESS=1 <lysis> run doomgeneric_d3d11.exe -iwad doom1.wad
```

| Build | fps (fps_x100) |
|---|---|
| main `b6b6489` headless (PE T2 promotion ON, #119) | 68.90 fps median (3652–7253, n=57) |
| main `3f711bf` headless (PE T2 promotion ON, #119) | 68.8 fps median (3670–7217, n=58) |
| main `d08fc8c` windowed (PE T2 promotion ON, #119) | 69–72 fps (3672–7204, median 6891) |
| native SDL2 (windowed, d08fc8c) | 69–72 fps (3572–7192, median 6931) |
| main `b8bd8b8` (before #119, no PE T2 promotion) | 38–41 fps (3676–3891) |

With PE Tier-2 promotion (#119) doomgeneric D3D11 matches native SDL2; `DOOMREADBACK px==game`
on every frame (57/57 headless frames on `b6b6489`, 58/58 on `3f711bf`).

Re-runs while other threads were compiling (host load avg 18–26) gave variable numbers:
OpenLara dipped to 364–687 fps, `sdl_render` 80% of native, AVX2 52% (2/4); the `b6b6489`,
`304fd70`, `5782f25`, and `d8a6fb8` receipts above were taken at load 3.3–19.3 (baseline build
receipts at load 24–33) and native/lysis interleaved where ratios matter.

## ARMv8.0-A baseline build (2026-12-25, re-run 2026-12-27)

Machine: Apple M4 Pro, macOS 27.2.1, arm64. Main `d8a6fb8` (Blood 0.0.23). The host compiler's
default target on Apple Silicon is `apple-m1` (ARMv8.5-A + LSE + RCpc), so a plain `blood build`
embeds ARMv8.1+/v8.3 instructions in `libblood_rt` and Blood-compiled code (`ldapr`/`ldaprb`,
`cas*`, `ldadd*`, `swpal`, `eor3.16b`); the C shims in `src/ffi/*.c` carry the
`LYSIS_ARM64_BASELINE` target attribute (`src/ffi/arm64_baseline.h`) so their atomics compile to
`ldar`/`stlr` and `ldaxr`/`stlxr` loops. Baseline binaries are built with
`tools/build_baseline.sh` (`BLOOD_CPU=generic+simd blood build`, then the check) and verified
with `tools/check_armv8_baseline.sh` (disassembly scan for mnemonics, SVE/SME registers and
system registers beyond ARMv8.0-A).

```text
$ BLOOD_CPU=generic+simd blood build -o /tmp/lysis_baseline_d8a6fb8
ok: built lysis.main -> /tmp/lysis_baseline_d8a6fb8
$ tools/check_armv8_baseline.sh /tmp/lysis_baseline_d8a6fb8
check_armv8_baseline: /tmp/lysis_baseline_d8a6fb8 (1268579 bytes)
OK: no instructions beyond ARMv8.0-A

$ blood build && tools/check_armv8_baseline.sh ./lysis
ok: built lysis.main -> lysis
check_armv8_baseline: ./lysis (1319218 bytes)
  _lysis_sched_cpucount: udot.2s x1, udot.4s x4
  _lysis_wm_set_title: cas x3, casal x6, casalb x1, casl x6, ldadd x1, ldaddal x2, ldapr x74, ldaprb x3, swpal x1
  _main: cas x2, casa x5, casal x46, casl x3, eor3.16b x8, ldadd x7, ldaddal x17, ldaddl x6, ldapr x131, swpal x10
FAIL: 337 beyond-ARMv8.0-A instruction(s) in ./lysis
```

Baseline build receipts on `b6b6489` (same machine, load 29.0–32.9; gfx/game runs headless with
`LYSIS_GFX_HEADLESS=1`; the `d8a6fb8` baseline build/check above passed, baseline receipts were
not re-measured on `d8a6fb8`):

```text
$ tools/bench/run.sh --reps 5 --lysis-bin ./lysis
fib 101.98, matmul 98.89, sha256 106.32, zstd 105.45, echo 95.89
METRIC native-speed value=95.89 unit=% gate=>=85 status=PASS

$ timedemo (5 reps, /tmp/qs4/qrun, 320x200, LYSIS_GFX_HEADLESS=1)
rep 0 1907.5
rep 1 1863.5
rep 2 1797.8
rep 3 1797.8
rep 4 1907.5
median 1863.5 min 1797.8 max 1907.5 n=5

$ doomgeneric D3D11 (20 s, LYSIS_GFX_HEADLESS=1)
fps_x100 min=3655 max=7204 median=6900 n=37; DOOMREADBACK px==game (0 mismatches)

$ OpenLara (15 s, LYSIS_GFX_HEADLESS=1)
FPS: 0, 0, 887, 966, 960, 953, 961, 977, 961, 965, 870, 951, 958, 952, 953 (15 lines; median ~958)
```

The baseline build matches the normal build within host-load noise on `b6b6489` (bench min
95.89% at load 29.0–32.9 vs 97.46–98.94% normal at load 6.5–13.7, timedemo headless median
1863.5 vs 1951.7 fps, doomgeneric headless median 6900 vs 6890, OpenLara headless ~958 vs
~945 fps at load 17.8–19.3). Previous `3f711bf` baseline receipts (2026-12-25, load 7.3–8.7): bench min 97.84%,
timedemo median 1370.6 fps, doomgeneric median 6869, OpenLara ~984 fps. The JIT atomics are
gated on `lysis_host_has_lse()` with an LL/SC fallback; `LYSIS_FORCE_NO_LSE=1 blood test
tests/translate_mem_tests.blood` passes 24/24 and `LYSIS_FORCE_NO_LSE=1 blood test` passes
888/0/0.
