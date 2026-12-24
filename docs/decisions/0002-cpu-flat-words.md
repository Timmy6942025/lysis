# 0002 — Cpu as a flat u64 word array

## Context

The JIT block receives a pointer to the guest CPU state in `X0` and accesses fields at fixed
offsets. Blood struct layouts are LLVM-defined and a struct with many mixed-width fields is
awkward to pass through the `@indirect` FFI op, which only accepts flat values/slices.

## Decision

`lysis.runtime.Cpu` is `{ words: [u64; 96] }`. All guest state lives in 64-bit words at frozen
byte offsets (`OFF_*` constants in `src/runtime/cpu.blood`, byte offset = word index × 8). The
block is invoked as `@indirect fn call_indirect(target: u64, mut state: [u64]) -> u64`, so
`X0` holds the pointer to `words[0]`. Fields narrower than 64 bits (MXCSR, flags metadata) are
stored in the low bits of their word.

## Consequences

- Emitted code uses only unsigned-offset `LDR`/`STR` on `X28` (the Cpu pointer).
- Layout is trivial to test (`size_of<Cpu>() == 768`).
- Adding a field means claiming one of the reserved words; offsets are frozen in `docs/SPEC.md`.
