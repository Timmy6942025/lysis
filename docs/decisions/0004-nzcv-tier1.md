# 0004 — Flags: ARM NZCV carried in Cpu word 18 for Tier 1

## Context

The lazy-EFLAGS machinery (`translate/flags.blood`) tracks `(op, dst, lhs, rhs)` and
materializes CF/ZF/SF/OF/PF only when consumed. That is the right long-term design, but the first
runnable slice needs correct `cmp`/`jcc` in a single block and across block boundaries without
building the whole state machine first.

## Decision

For Tier 1, x86 flag-setting integer operations (`add`, `sub`, `cmp`, `test`, `and`) emit ARM
`ADDS`/`SUBS`/`ANDS` setting NZCV directly. The block prologue restores NZCV from `Cpu.words[18]`
(`LDR` + `MSR NZCV`) and the epilogue saves it back (`MRS` + `STR`), so NZCV flows across blocks.
Conditional branches use ARM condition codes via `Cond.of_x86`: x86 `B`/`AE`/`BE`/`A` map to ARM
`CC`/`CS`/`LS`/`HI` because ARM's C flag after `SUBS` is the *inverse* of x86's borrow-based CF.
Parity (`P`/`NP`) and the arithmetic flag (`AF`) are not representable in NZCV and are tracked
lazily by the flags seam; the Tier-1 slice reports `Unsupported` for parity-conditioned jumps.

## Consequences

- Fast path: one `MSR`/`MRS` per block; branch condition is a single `B.cond`.
- `translate/flags.blood` (W1-7) owns the lazy EFLAGS `words[88..91]` and may stop storing
  `words[18]` once every consumer materializes explicitly.
- OR/XOR do not set flags on ARM, so the translator follows them with `ANDS XZR, Xd, Xd`
  (which also clears C and V as x86 requires) to reproduce x86 flag semantics.
