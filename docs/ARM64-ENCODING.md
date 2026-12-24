# ARM64 encoding reference (status)

Pending W0-5 handoff. The core encoders implemented so far are in `src/emit/arm64.blood`
(`movz/movk/mov_imm`, `add/sub/ands`, `and/orr/eor`, `ldr/str` unsigned/imm9/register offset,
`b/bl/b.cond/cbz/cbnz/br/blr/ret`, `csel/cset`, `madd/mul`, `udiv/sdiv`, immediate and register
shifts, `mrs/msr nzcv`, `ldar/stlr`, `dmb/dsb/isb`, `nop/brk`). Register indices and vector
indices are refined types (`ArmReg`, `VReg`: `u64 where self <= 31`), and `Cond.of_x86` maps x86
condition codes to ARM64 (returning `None` for parity conditions, which NZCV cannot express).
