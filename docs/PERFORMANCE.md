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
