# Oracle and differential testing (W1-17)

- `gen_corpus.py` — assembles every x86-64 snippet in `tests/differential/corpus/cases.json`,
  runs it in a generated x86-64 Mach-O harness under Rosetta 2 (Apple Silicon's hardware
  translation of x86-64 Mach-O), and writes the final register state of each case to
  `tests/differential/fixtures/oracle_state.txt`. Each snippet's bytes are extracted from the
  assembled object with `otool -t`; a trailing `ret` is appended for the lysis snippet runtime.
- `gen_vectors.py` — converts the 610 W0-4 ISA-matrix decoder vectors
  (`tests/differential/vectors/test-vectors.json`) into `tests/differential/fixtures/vectors.tsv`.
- `run_diff.sh` — regenerate both fixtures, run `blood test tests/differential`, and print the
  pass / unsupported / mismatch summaries.

Signals:
- `tests/differential/fixtures/lysis_state.txt` — per-case status for the snippet corpus
  (`pass`, `unsupported`, `mismatch`, `known_bug`).
- `tests/differential/fixtures/vectors_lysis.txt` — per-vector decode status for the 610 vectors
  (`ok`, `err_<at>`, `len_mismatch`, `len_mismatch_known`).

Notes:
- The oracle harness zeroes RAX..R15 before each snippet so `setcc` partial writes match a fresh
  `Cpu`; RSP is not compared because the oracle uses the host stack and lysis uses a guest stack.
- Flags are validated end-to-end through `setcc`/`jcc` results in registers. Direct RFLAGS word
  comparison awaits W1-7 materializing `Cpu.words[17]`.
- `known_bug` cases are genuine defects in the current spine/stub decoder or translator found by
  this harness; see the W1-17 report for the list.
