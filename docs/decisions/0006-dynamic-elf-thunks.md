# 0006 — Gate 2 dynamic ELF support: thunk libc/libm/pthread imports to the host libc

## Context

`lysis run <elf>` originally ran only static ELF64 x86-64 binaries (and loaded the PT_INTERP
`ld.so` of a dynamic binary as if it were the program, which failed because the host has no
`/lib64/ld-linux-x86-64.so.2`). Gate 2 asks for dynamically linked glibc binaries:
`printf`/`malloc`/`free`, `pthread_create`/`pthread_join`, libm (`sqrt`/`sin`/`cos`), and a TSO
stress test, run under `lysis run <elf>` and matching the qemu-x86-64 oracle.

Two paths were considered:

- **A. Run the guest glibc `ld.so` + `libc.so.6` under the DBT** (full dynamic-linker
  emulation: RELR/GNU hash, ifunc resolvers, TLS/`arch_prctl`, futex, signals, vDSO, glibc's
  AVX2 string routines).
- **B. Thunk imports to the native macOS libc** (intercept the binary's dynamic imports at load
  time and resolve them to host libc/libm/libpthread through JIT-generated SysV → AAPCS64
  thunks).

## Decision

**Path B: import thunking.** Guest glibc is not loaded; the dynamic executable runs from its
own `_start` and every undefined import is bound by `lysis.loader.elf.dyn_setup()`.

Mechanism:

1. `dyn_setup` parses `PT_DYNAMIC` (`DT_SYMTAB`, `DT_STRTAB`, `DT_RELA`, `DT_JMPREL`) and walks
   both relocation tables (`R_X86_64_RELATIVE`, `R_X86_64_64`, `R_X86_64_GLOB_DAT`,
   `R_X86_64_JUMP_SLOT`, `R_X86_64_COPY`).
2. Each undefined *function* symbol gets a 16-byte guest x86-64 stub in a RW mmap:
   `mov eax, 0x4C590000 + idx; syscall; ret` (the two exit-return sentinels prepend
   `mov r10, rax` so the guest's return value survives the magic syscall). The relocation slot
   is written with the stub address, so PLT/GOT calls enter the DBT and execute the stub.
3. The magic syscall number re-enters `lysis.syscall.dispatch` → `dyn_dispatch`, which calls the
   host symbol through a JIT-emitted SysV AMD64 → AAPCS64 thunk (`lysis.thunk.abi.emit_thunk`,
   all 6 integer + 8 FP argument registers, `RetKind.IntFloat` so integer and FP results are
   both returned in RAX/XMM0) and writes the result back into the guest Cpu.
4. Host symbols are resolved with `dlsym(RTLD_DEFAULT, name)` in `src/ffi/dyn_glue.c`.
   Weak undefined symbols (`__gmon_start__`, `_ITM_*`) bind to 0; unresolved non-weak symbols are
   reported on stderr.
5. Special imports are handled explicitly:
   - `__libc_start_main` → lysis pushes an exit sentinel onto the guest stack and enters the
     guest `main(argc, argv, envp)` directly.
   - `exit`/`_exit`/`exit_group` and the return sentinel set `SyscallState.exited`/`exit_code`.
   - `printf`/`fprintf`/`snprintf`/`sprintf` (+ `_chk` variants) are formatted by the C glue from
     the guest Cpu register file in SysV order (the guest format string decides whether the next
     argument is an integer or FP register; variadic arguments cannot be forwarded to host
     `printf` because Apple arm64's va_list is a stack layout).
   - `stdout`/`stderr`/`stdin` are glibc `FILE *` variables: a `COPY` relocation writes the
     sentinel value 1/2/0 into the executable's data cell, and a `GLOB_DAT`/`R_X86_64_64`
     reference gets the address of a context-allocated cell holding that sentinel (the guest
     loads the `FILE *` value from it). `fflush` (NULL → flush all, sentinel 1/2 → host
     stdout/stderr, unknown → 0) and `fputs`/`fputc`/`putc`/`fwrite` map sentinel streams to
     host streams in the glue instead of forwarding the sentinel to host libc.
   - `pthread_create` allocates a 1 MiB guest stack and runs a host pthread whose entry is the
     exported Blood root `lysis_guest_thread_start` (`@export`, C-ABI). That root owns a fresh
     Cpu, a small Tier-1 block cache, and a minimal extern-service-only syscall bridge
     (`dispatch_thread`/`dyn_dispatch_thread`). The guest start routine returns through the
     thread-exit sentinel; `pthread_join` joins the host thread and writes `*retval`.
   - `pthread_mutex_lock/unlock/trylock` are compare-exchange spinlocks on the guest word at
     offset 0 of `pthread_mutex_t`; `pthread_self`/`pthread_equal`, `__errno_location`,
     `__stack_chk_fail`, `__cxa_finalize`/`atexit` (no-ops) are handled in the glue.

Why not Path A: executing glibc's ld.so would require ifunc resolution, GNU/RELR relocation
handling, guest TLS/FS-base ABI, futex, and glibc's large AVX2 string/`_dl_*` code paths to be
translated correctly — a much larger surface than the five behaviours the gate measures, and
the result would still have to host glibc internally. Path B reuses the host's own libc for
all algorithms and only bridges the calling convention; the x86-64 memory model is still
exercised by guest code (TSO via LDAR/STLR in the JIT).

## Limits

- Only dynamically linked PIE and ET_EXEC glibc executables whose imports resolve on macOS are
  supported; code that reaches into glibc internals (e.g. `__libc_start_main` internals, glibc
  `stdio` FILE struct access, TLS variables other than `errno`) is not.
- Non-variadic imports pass up to 6 integer and 8 FP arguments in registers (no stack
  arguments); pair returns (`IntPair`/`FloatPair`) are not stored back beyond RAX/XMM0.
- The guest's own `DT_INIT_ARRAY` constructors are not run; pthread TLS is not populated.

## Verification

```sh
tools/rootfs/fetch_rootfs.sh            # Ubuntu 24.04 x86-64 base + libc6-dev (in ~/.capy/work)
tools/rootfs/build_dyn.sh               # 5 glibc dynamic binaries -> tools/rootfs/bin
tools/rootfs/oracle_run.sh tools/rootfs/bin/hello_dyn   # qemu-system x86-64 oracle
tools/rootfs/run_tests.sh ./lysis       # lysis run vs expected/ -> dynamic-elf-pass: 5/5
```

`hello_dyn` (printf/exit code), `libc_dyn` (malloc/realloc/calloc/string/snprintf),
`math_dyn` (libm), `pthread_dyn` (4 threads + atomic counter), `tso_dyn` (message-passing
litmus: `mp violations 0`, `counter 200000`), `fflush_dyn` (printf + fflush(stdout)/fflush(NULL)
+ fputs/fputc/fwrite on stdout, exit 3) — `dynamic-elf-pass: 6/6`.
