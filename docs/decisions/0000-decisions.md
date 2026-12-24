# Architecture decision records

One file per decision: `NNNN-short-title.md` with Context, Decision, Consequences.

## Index

- [0001 — Fixed-capacity CodeBuf, no heap in hot paths](0001-fixed-codebuf.md)
- [0002 — Cpu as a flat u64 word array](0002-cpu-flat-words.md)
- [0003 — Block exit protocol (next RIP in X0)](0003-block-exit.md)
- [0004 — Flags: ARM NZCV carried in Cpu word 18 for Tier 1](0004-nzcv-tier1.md)
- [0005 — TSO for guest memory accesses: LDAR/STLR everywhere, LSE for atomics](0005-tso.md)
