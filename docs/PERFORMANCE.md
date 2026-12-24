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
| (none yet) | — | — | — |

## Gate-2 / Gate-3 metrics

| Metric | Gate | Latest | Date | Command |
|---|---|---|---|---|
| TSO litmus pass | all pass | — | — | — |
| AVX2 NEON speed | > 90% | — | — | — |
| Linux ELF (SDL2/GL/Vulkan) | near native | — | — | — |
| Windows PE (DXVK/VKD3D) | near native | — | — | — |
| RSS during games | < 16 MiB | — | — | — |
