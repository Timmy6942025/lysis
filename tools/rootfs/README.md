# tools/rootfs — Gate 2 dynamic x86-64 Linux (glibc) tests

Guest glibc is not run under the DBT: `lysis.loader.elf.dyn_setup()` binds every dynamic
import to a guest x86-64 stub that re-enters lysis and calls the host symbol through a
JIT SysV → AAPCS64 thunk (`docs/decisions/0006-dynamic-elf-thunks.md`).

- `fetch_rootfs.sh` — download Ubuntu 24.04 x86-64 base + libc6-dev into
  `~/.capy/work/lysis-rootfs/ubuntu` (not committed).
- `build_dyn.sh` — build `src/*.c` as dynamically linked glibc PIE binaries into `bin/`.
- `oracle_run.sh <elf>` — run a binary in the qemu-system-x86_64 VM with the rootfs
  ld.so/libc/libm in the initramfs (canonical oracle; `expected/` holds its output).
- `run_tests.sh [lysis]` — compare `lysis run <bin>` stdout + exit code against `expected/`.

```sh
tools/rootfs/fetch_rootfs.sh && tools/rootfs/build_dyn.sh
tools/rootfs/run_tests.sh ./lysis   # dynamic-elf-pass: 5/5
```
