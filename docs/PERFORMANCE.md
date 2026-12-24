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
| TSO litmus pass | all pass | — | — | — |
| AVX2 NEON speed | > 90% | — | — | — |
| Linux ELF (SDL2/GL/Vulkan) | near native | — | — | — |
| Windows PE (DXVK/VKD3D) | near native | — | — | — |
| RSS during games | < 16 MiB | — | — | — |
