# lysis Gate-1 benchmark suite

Everything here is owned by the benchmarks + telemetry seam (W1-18). The suite
measures the three Gate-1 performance metrics from `specs/verification.md`:

| Metric | Gate | Runner | What it measures |
|---|---|---|---|
| `native-speed` | > 85% | `tools/bench/run.sh` | native ARM64 time vs `lysis run <elf>` time for fib, matmul, sha256, zstd, echo |
| `jit-emit-throughput` | > 600 MB/s | `tools/bench/emit_throughput.sh` | ARM64 bytes emitted per second while decoding+translating the block corpus |
| `translator-rss` | < 16 MiB | `tools/bench/rss.sh` | `ru_maxrss` delta of the lysis process (workload minus baseline invocation) |

Gate-3 frame-time telemetry has a placeholder harness: `tools/bench/frame_telemetry.sh`.

## Benchmarks (`bench/*.c`)

One C source builds two ways, emitting byte-identical stdout so the runner can
compare the translated output with the native output:

- **x86-64 Linux**: static freestanding ELF, `-nostdlib`, `_start` + raw syscalls
  (`write` = 1, `exit` = 60), built by clang with `--target=x86_64-linux-gnu` and `ld.lld`.
- **native ARM64**: normal macOS Mach-O (`clang -arch arm64`) with libc `main`.

| Source | Workload | Output |
|---|---|---|
| `fib.c` | recursive `fib(40)` | `fib(40)=102334155` |
| `matmul.c` | 256×256 int32 matmul, 16 reps | `matmul(256)=<fnv1a64>` |
| `sha256.c` | SHA-256 over 4 MiB × 16 rounds | `sha256=<64 hex digits>` |
| `zstd.c` | self-contained LZ77 compress + decode roundtrip, 512 KiB × 64 rounds | `zstd=<compressed bytes>` |
| `echo.c` | 32 MiB stream copy through raw `write` syscalls | 32 MiB of deterministic bytes |

`zstd.c` is a deterministic LZ77 hash-table match finder standing in for zstd's
compression kernel (no vendored zstd dependency); the decoder verifies the
roundtrip on every run. Sizes can be overridden at compile time (`-DFIB_N=...`,
`-DMAT_N=...`, `-DSHA_BYTES=...`, `-DZSTD_ROUNDS=...`, `-DECHO_BYTES=...`).

Build both targets: `tools/bench/build.sh` → `bench/out/<name>.arm64` and
`bench/out/<name>.x86_64.elf`.

## CLI contract the translator binary must provide

These modes are owned by the CLI/spine + loader seams; the bench scripts detect
them and report `status=not_yet_supported` cleanly until they exist.

1. **Run an ELF**
   ```
   lysis run <elf> [args...]
   ```
   Executes the static x86-64 Linux ELF and writes the guest's stdout to stdout,
   exiting 0 on success. The benchmark ELFs use only `write(1, ...)` and `exit(0)`.

2. **Emit throughput**
   ```
   lysis --bench-emit <corpus> [--iters N]
   ```
   Reads the block corpus, runs decode+translate over every block N times, and
   prints one line:
   ```
   lysis-bench-emit: arm64_bytes=<n> x86_bytes=<n> blocks=<n> failed=<n> iters=<n> elapsed_ns=<n> emit_mbps=<n>
   ```
   Implemented in Blood by `lysis.bench.emit_bench.format_line(measure(corpus, iters))`
   (`bench/emit_bench.blood`); `emit_mbps` is computed by
   `lysis.bench.metrics.throughput_mb_s` (MB/s, 10^6 bytes/s).

## Corpus (`bench/corpus/`)

`tools/bench/gen_corpus.py` generates `blocks.bin` deterministically (seed
`0x175E5`, 4096 blocks, ~88 KB x86-64). Format:

```
u32 LE count
count × (u32 LE block_len, block_len bytes)
```

Every block starts at guest RIP `0x1000`, uses the Tier-0 integer/control-flow
subset, and ends in a terminator (`ret`, `jmp`, `jcc`, `call`). Regenerate with:

```sh
python3 tools/bench/gen_corpus.py --out bench/corpus/blocks.bin --manifest bench/corpus/manifest.json
```

`manifest.json` records seed, block count, byte totals, and the corpus SHA-256.

## Scripts (`tools/bench/`)

| Script | Purpose |
|---|---|
| `build.sh` | build the five benchmarks for both targets |
| `gen_corpus.py` | regenerate `bench/corpus/blocks.bin` + manifest |
| `benchlib.py` | timing (`time`), rusage RSS (`rss`), frame stats (`frames`), percent/throughput math |
| `run.sh` | native-speed runner; `--reps N` (default 20) `--rebuild --require --record` |
| `emit_throughput.sh` | emit-throughput runner; `--iters N --runs N --corpus PATH --cmd MOCK --require --record` |
| `rss.sh` | translator RSS runner; `--require --record` |
| `frame_telemetry.sh` | Gate-3 placeholder; `--csv FILE --budget-ms 16.667 --synthetic N --record` |
| `selftest.sh` | verifies every script against the current binary / mock output |

Environment overrides: `LYSIS_BIN`, `BENCH_OUT`, `BENCH_CORPUS`, `BENCH_REPS`,
`EMIT_ITERS`, `EMIT_RUNS`, `PYTHON`.

Metric definitions:

- `native-speed` = `100 * native_time / lysis_time` per benchmark; the reported
  value is the **minimum** across fib, matmul, sha256, zstd, echo (conservative).
  Timed with `time.perf_counter_ns` over `BENCH_REPS` runs, taking the minimum.
- `jit-emit-throughput` = `arm64_bytes * 1000 / elapsed_ns` MB/s, recomputed
  independently by `benchlib.py mbps` and compared with the binary's report.
  The bench is run R times (default 5, `--runs N`); each run's MB/s is printed
  and the best (max) run is reported as the METRIC value (best-of-N sampling,
  same bytes/s metric). The emitted-bytes counters (`arm64_bytes`, `x86_bytes`,
  `blocks`, `failed`, `iters`) must match across runs.
- `translator-rss` = `(workload_ru_maxrss - baseline_ru_maxrss) / MiB`, where
  the baseline is `lysis` invoked with no arguments and the workload is
  `lysis run bench/out/fib.x86_64.elf` (or `--bench-emit` when `run` is absent).
  `ru_maxrss` comes from `wait4` (bytes on macOS, KiB on Linux).

`--record` appends a dated run entry (machine, command, raw numbers) to
`docs/PERFORMANCE.md`. No metric is recorded until the runner reports
`status=PASS`/`FAIL` from an actual command output.

## Related oracle workloads

`tests/bench/*.c` (W0-2) are cross-compiled through `tools/cross/cross_build.sh --all` for
oracle cross-checks; `tools/oracle/selftest.sh` verifies Rosetta + qemu, and
`tools/bench/mock_lysis.sh` stands in for the `lysis` binary (`run` → qemu,
`--bench-emit` accepts `bench/corpus/blocks.bin` or an ELF directory). See `docs/TOOLCHAIN.md`.
