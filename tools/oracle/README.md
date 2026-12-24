# Oracle and differential testing

Two differential corpora live under `tests/differential/`; both are kept and both are driven by
`tools/oracle/run_diff.sh`:

| Corpus | Files | Oracle | Runner |
|---|---|---|---|
| **43-kernel ELF corpus** (W0-2) | `tests/differential/kernels/` (`.c` + `asm_imm.S`), expected stdout/rc in `tests/differential/expected/` | qemu-system-x86_64 VM (canonical); Rosetta for cross-check | `tools/oracle/run_diff.sh --kernels --lysis ./lysis --build` runs each built `.x86_64-linux.elf` through `lysis run <elf>` and compares stdout + exit code; prints `isa-differential-pass: P/T (pct%)` |
| **49-snippet register corpus + 610 decoder vectors** (W1-17) | `tests/differential/corpus/cases.json`, `tests/differential/vectors/test-vectors.json`, fixtures in `tests/differential/fixtures/` | Rosetta 2 (x86-64 Mach-O harness) | `tools/oracle/run_diff.sh --snippets` regenerates fixtures with `gen_corpus.py` / `gen_vectors.py` and runs `blood test tests/differential` |

`tools/oracle/run_diff.sh` with no arguments runs both (the kernel half is skipped with a note
when no `lysis` binary is available). Key options: `--kernels`, `--snippets`, `--lysis PATH`,
`--build`, `--gen` (recapture expected from qemu), `--kernel GLOB`, `--timeout SEC`, `--verbose`,
`--list`, `--no-regen`.

## Oracle helpers (W0-2)

- `run_oracle.sh <binary>` — auto-dispatch: x86-64 Mach-O → Rosetta 2, x86-64 Linux ELF →
  Docker linux/amd64 if the daemon answers, else `qemu_run.sh`.
- `qemu_run.sh <elf>` — canonical ELF oracle: minimal Alpine-kernel qemu-system-x86_64 VM
  (~1.5–2.5 s/run). Assets in `qemu/` (`vmlinuz-virt`, `init.x86_64`); `build_qemu_assets.sh`
  fetches/builds them idempotently.
- `selftest.sh` — verifies Rosetta and qemu with real fib + AVX2 kernels (Docker probe is
  non-fatal). Uses `tools/cross/cross_build.sh` and `tools/cross/rt.h`.
- `build_qemu_assets.sh` — downloads the Alpine netboot kernel and compiles the init wrapper.
- `gen_corpus.py` — W1-17: assembles every snippet in `tests/differential/corpus/cases.json`,
  runs it in an x86-64 Mach-O harness under Rosetta, writes `tests/differential/fixtures/oracle_state.txt`.
- `gen_vectors.py` — converts the 610 W0-4 ISA-matrix vectors into `tests/differential/fixtures/vectors.tsv`.

Kernel generation: `tools/corpus/gen_corpus.py` regenerates the 10 systematic `gen_*.c` kernels
in `tests/differential/kernels/` (the other 32 kernels + `asm_imm.S` are hand-written).
Cross-compilation: `tools/cross/cross_build.sh` (ELF + Mach-O + optional arm64, `--run` oracle
capture, ELF-vs-Mach-O agreement check).

Signals:
- `tests/differential/fixtures/lysis_state.txt` — per-case snippet status
  (`pass`, `unsupported`, `mismatch`, `known_bug`).
- `tests/differential/fixtures/vectors_lysis.txt` — per-vector decode status for the 610 vectors.
- gate metric from the kernel runner: `isa-differential-pass: P/T (pct%)`.

Notes:
- The snippet oracle harness zeroes RAX..R15 before each snippet so `setcc` partial writes match
  a fresh `Cpu`; RSP is not compared (oracle uses the host stack, lysis a guest stack).
- Flags are validated end-to-end through `setcc`/`jcc` results in registers in the snippet
  corpus; the kernel corpus hashes architecturally defined EFLAGS bits.
- `known_bug` cases are genuine defects in the current spine/stub decoder or translator found by
  this harness; see the W1-17 report for the list.
- Full toolchain/oracle/cross-compile details and gotchas: `docs/TOOLCHAIN.md`.
