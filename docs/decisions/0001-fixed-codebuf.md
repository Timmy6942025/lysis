# 0001 — Fixed-capacity CodeBuf, no heap in hot paths

## Context

The emitter runs for every translated block. Pillar 1 caps the translator footprint at 16 MiB
and forbids unbounded heap allocation. A growable byte buffer would allocate per block and add
an allocator dependency to the emitter.

## Decision

`lysis.emit.CodeBuf` owns a fixed `[u8; 4096]` and a `len: u64`. Emit functions append into it
and trap-free callers check `remaining()` or accept `BufferFull` from the translator. Branch
patching rewrites 32-bit instructions in place by buffer offset (`b_patch`, `b_cond_patch`).

## Consequences

- No allocation in decode / translate / emit.
- A single basic block is capped at 4096 bytes of ARM64 (≈ 1000 instructions); longer blocks
  split at the next control-flow boundary.
- A block translated into a `CodeBuf` is copied into the MAP_JIT code cache by
  `lysis.runtime.jitmem.write_code_buf`.
