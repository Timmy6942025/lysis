# Toolchain and oracle (status)

Pending W0-2 handoff. Known environment facts on the development device (Apple M4 Pro, macOS
27.2.1, no sudo):

- Blood 0.0.21 at `~/.blood/bin/blood`; `export PATH="$HOME/.blood/bin:$PATH"`.
- Rosetta 2 runs x86-64 Mach-O binaries (`arch -x86_64`, `clang -arch x86_64`).
- Docker Desktop installed at `/Applications/Docker.app` (daemon must be started): real Linux
  x86-64 userland via `docker run --platform linux/amd64`.
- `clang` 21 + `ld.lld` cross-compile x86-64 ELF (`--target=x86_64-linux-gnu`) and Mach-O.
- qemu via user-level Homebrew (`~/.homebrew`) as a fallback full-system oracle.

The full oracle runner and corpus generator live under `tools/oracle/` (W0-2 / W1-17).
