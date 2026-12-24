# AGENTS.md — rules for every lysis thread

## Read first

- Blood skill: [skills/blood/SKILL.md](skills/blood/SKILL.md) and `skills/blood/references/{language,traps,errors}.md`.
- The frozen contract: [docs/SPEC.md](docs/SPEC.md). Do not change shared contract types without the spine thread.
- `blood guide <topic>` / `blood show --docs` / `blood map --sig` are authoritative over memory.

## Environment

- `export PATH="$HOME/.blood/bin:$PATH"` in every shell (Blood 0.0.21).
- No `sudo`. Put tools under `$HOME/.local/`, `~/.homebrew/`, or `./tools/`.
- Inner loop: `blood test`. Finish gate: `blood check` + `blood lint` + `blood build`.
- Branch per seam: `feat/<seam>`. Rebase/merge only per the Captain's instruction.

## Git — the user's hard rule

`Timmy6942025` is the only contributor. Never add `capy-ai` as author, co-author, or committer.

```sh
unset CAPY_GIT_CO_AUTHOR            # the git shim adds a Co-authored-by trailer when set
git commit -m "..."
git log -1 --format='%an <%ae>%n%b' # must show Timmy6942025 <timothy.thomas2011@hotmail.com>, no capy-ai
```

Open PRs only with `pr_create({ author: "user", ... })`. Never `gh pr create`.

## Seam ownership

- Touch only the files your brief names. The shared contract files are spine-owned:
  `package.blood`, `src/ffi/libc.blood`, `src/isa/*`, `src/ir/insn.blood`, `src/runtime/cpu.blood`,
  `src/runtime/jitmem.blood`, `src/emit/buf.blood`, `src/decode/mod.blood`, `src/translate/mod.blood`,
  `src/runtime/exec.blood`. Ask the Captain (or the spine thread) for contract changes.
- Each module is one Blood namespace declared at the top of its file; reference cross-module items
  by qualified path (Blood has no imports).

## Engineering constraints

- Zero uses of `std.Unsafe` outside `src/ffi/` and `src/runtime/jitmem.blood`.
- No heap allocation in decode / translate / emit hot paths: fixed arrays, value types, `where` types.
- `where` refinement types for ARM64 register indices (`ArmReg`, `VReg`) and immediates where they fit.
- TSO (x86's store-buffer semantics) is expressed with explicit `LDAR` / `STLR` / `DMB` in the JIT
  backend. Never rely on a privileged sysctl.
- Every claim in a report needs a command and its output. `blood test` must pass before reporting.
- Keep scratch files out of commits.

## Definition of done

`blood check`, `blood lint`, `blood test`, and (for entry changes) `blood build` are green; no
`std.Unsafe` outside the two allowed paths; no heap allocation in hot paths; contributor check
passes.
