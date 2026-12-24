# 0003 — Block exit protocol (next RIP in X0)

## Context

Direct `B` chaining between blocks is a Tier-1 goal, but a block must also return to the
runtime when it calls a helper, returns from the top-level snippet, or faults. The host `X30`
must stay intact so the block can `ret` to its caller.

## Decision

Every emitted block has a single shared epilogue that stores guest GPRs `X0..X15` to `Cpu`,
saves `NZCV` (`MRS`/`STR`), writes the next guest RIP into `Cpu.rip` and into `X0`, and `ret`s
to the `@indirect` caller. Terminators set `X16` to the next RIP and branch to the epilogue.
`next_rip == 0` is the halt sentinel (`HALT_RIP`). Guest `ret` pops the return address from the
guest stack into `X16`. Guest `call` pushes the return address to the guest stack and exits
with the target as next RIP. The runtime loop looks the next RIP up in the block table and
re-enters the matching block; Wave 1 replaces the table lookup with direct chaining and IBTC.

## Consequences

- No host stack frames inside a block; guest stack lives in guest memory at `X4` (RSP).
- The block ABI is `fn(target: u64, state: *mut u64) -> next_rip: u64` (AAPCS64).
- A chained branch will patch the `B` to the epilogue (or to the next block directly) and skip
  the store/reload of all GPRs only where the translator proves it safe.
