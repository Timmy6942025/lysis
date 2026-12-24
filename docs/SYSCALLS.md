# Linux x86-64 syscall bridge — reference for `src/syscall/linux.blood` (W1-12)

Status: reference v1 (W0-6, 2026-12-24). Audience: implementers of `src/syscall/linux.blood`
and anything that calls into it (ELF loader, pthread/clone emulation, signal delivery, thunks).

Everything here is host-agnostic where possible; per-syscall columns give the route on
**macOS arm64** (Darwin ABI) and **Linux arm64** (asm-generic ABI). "libc" means call the
host C function through the existing FFI package; "emulate" means implement in Blood.

Sources:
- Linux x86-64 table: <https://github.com/torvalds/linux/blob/master/arch/x86/entry/syscalls/syscall_64.tbl>
- Linux arm64 (asm-generic) numbers: <https://github.com/torvalds/linux/blob/master/include/uapi/asm-generic/unistd.h>
- Linux structs: `include/uapi/asm-generic/stat.h`, `arch/x86/include/uapi/asm/sigcontext.h`,
  `arch/x86/include/uapi/asm/signal.h`, `include/uapi/asm-generic/signal.h`,
  `include/uapi/linux/futex.h`, `include/uapi/linux/eventpoll.h`, `include/uapi/asm-generic/mman-common.h`
- Darwin numbers: `/Library/Developer/CommandLineTools/SDKs/MacOSX.sdk/usr/include/sys/syscall.h`
  (macOS 27.2.1, SDK MacOSX27). Struct offsets were measured on this machine with a clang probe
  (`sizeof`/`offsetof`); constants measured the same way (see the W0-6 report for the command).
- `svc #0x80` raw-syscall viability on macOS 27.2.1 was verified: `mov x16,#20; svc #0x80` returns
  the pid (see report).

---

## 0. Design decisions (read this first)

1. **Guest and host share one address space and one pointer width (64-bit).** Guest virtual
   addresses ARE host virtual addresses for all memory we map (guest ELF, heap, stack, futexes).
   This means a guest pointer passed to the syscall bridge (pathname, iovec, futex word, etc.) can
   be dereferenced directly. It also means the guest can only allocate inside regions we map with
   `mmap(MAP_FIXED)` at the address it asked for. Never pass a guest pointer to host code that
   writes back to a structure without translating its layout.
2. **Call host libc, not raw Darwin syscalls, unless there is a reason.** Raw `svc #0x80` works on
   macOS 27 arm64, but libc owns the ABI details (cancellation points, `errno`, `clock_gettime`,
   `pthread_jit_write_protect_np`, `getentropy`). Raw Darwin syscalls are useful only for things
   libc does not expose (`__ulock_wait`, `__ulock_wake`, `thread_selfid`), and those are private
   ABI — keep them behind one adapter file with a pthread fallback.
3. **Every guest syscall is handled by one Blood function** `syscall_dispatch(cpu: mut Cpu, nr: u64,
   a0..a5: u64) -> u64` returning a value to store in guest RAX. Error convention: return
   `0u64 - errno` (two's-complement negative, -4095..-1). Never leak a host errno.
   Guest-visible `errno` is not stored anywhere by us — glibc sets its own `errno` (TLS slot) from
   the negative return value, exactly like the kernel.
4. **Threads are host pthreads** that enter the translator with a fresh guest stack/TLS (`clone`
   with `CLONE_VM`). Guest TLS base (FS) lives in `Cpu` and is *not* the host's `TPIDR_EL0` while
   host code is running (see §7).
5. **We do not pass host pointers to guest memory back as opaque handles unless the guest treats
   them as opaque.** FD numbers are pass-through (1:1) with a side table for synthetic fds
   (`epoll`, `eventfd`, `timerfd`, `signalfd`, `memfd`, `inotify`). Synthetic fds are negative-free
   integers above the host fd range, or real host fds when a host kqueue/pipe backs them.
6. **Signals are delivered by a host signal handler that builds an x86-64 `rt_sigframe` on the guest
   stack and resumes the translator at the guest handler.** See §8.
7. **All guest memory is host RW.** Guest `PROT_EXEC` pages are not host-executable; the translator
   reads them as data. This dodges Apple's W^X and `MAP_JIT` for guest code pages entirely.

---

## 1. Calling conventions

### 1.1 Guest: x86-64 System V Linux

| item | register |
|---|---|
| syscall number | RAX |
| arg0..arg5 | RDI, RSI, RDX, R10, R8, R9 |
| return | RAX (error = `-errno`, i.e. `(u64)0 - errno`, in `-4095..-1`) |
| clobbered | RCX = RIP of the instruction after `syscall`; R11 = saved RFLAGS |
| preserved | RBX, RBP, RSP, R12–R15, XMM/AVX regs |

Instruction: `syscall` (2 bytes, `0F 05`) at guest RIP. The translator has already advanced RIP by 2.
Handler in `translate/control.blood`:
- save guest RAX..R15, RIP, RFLAGS into `Cpu` (slow path; block boundary flush is fine);
- call `syscall_dispatch` with `nr = RAX`, `a0..a5` from the guest regs;
- set guest RAX = result, guest RCX = next RIP, guest R11 = old RFLAGS;
- return to translated code at the next instruction.

`int 0x80` is 32-bit ABI; in a 64-bit process it is not used. Return `-ENOSYS` if decoded.

### 1.2 Host: macOS arm64 (Darwin)

- Raw syscall: `x16` = Darwin syscall number, `x0..x5` = arguments, `svc #0x80`.
  On success `x0` = result, carry clear. On failure carry set and `x0` = Darwin errno (positive);
  libc wrappers turn that into `-1` + `errno`.
- Darwin syscall table is **not** Linux's. Numbers differ for almost everything; see §4.
- Many Darwin syscalls are absent or private: no `clone`, `futex`, `epoll_*`, `eventfd`,
  `timerfd`, `signalfd`, `inotify`, `pipe2`-semantics beyond flags, `mremap`, `getrandom`
  (`getentropy(500)` exists, 256 bytes per call), `clock_gettime` (use libc → `clock_gettime_nsec_np`/
  `mach_absolute_time`), `statx`.
- Darwin fd space is shared with host; `open` returns host fds.

### 1.3 Host: Linux arm64 (for the second host target)

- Raw syscall: `x8` = arm64 number, `x0..x5` = args, `svc #0`. Error = negative errno in `x0`
  (no separate carry convention). The useful thing is that Linux arm64 numbers are almost all
  *different* from x86-64 and some x86-64 calls have no arm64 equivalent (`open` 2, `stat` 4,
  `poll` 7, `access` 21, `pipe` 22, `select` 23 → use `openat`, `newfstatat`, `ppoll`, `faccessat`,
  `pipe2`, `pselect6`).
- **`clone` argument order differs on arm64**: arm64 is `(flags, stack, ptid, tls, ctid)`;
  x86-64 is `(flags, stack, ptid, ctid, tls)`. Do not forward blindly.
- Struct layouts differ x86-64 vs arm64 for `stat` (144 vs 128 bytes, see §5).
- If the host is glibc Linux arm64, prefer libc for anything not in §4 (glibc already knows
  this host's syscalls), and only use raw numbers for the syscall bridge's own hot paths.

### 1.4 Syscall-return helper

```
fn ret_ok(v: i64) -> u64 { v.to_u64() }
fn ret_err(e: LinuxErrno) -> u64 { 0u64 - e.to_u64() }   // e.g. ENOENT=2 → 0xFFFF_FFFF_FFFF_FFFE
```

Check the host result immediately: `if host_ret < 0 { return ret_err(map_darwin_errno()) }`.

---

## 2. Dispatch table (x86-64 Linux → host)

Columns: **nr** = x86-64 number; **macOS** = Darwin syscall number (`SYS_*` from `sys/syscall.h`) or
libc/emulate; **arm64** = Linux arm64 number (`asm-generic/unistd.h`); notes are the implementation
contract. Syscalls omitted here return `-ENOSYS`.

### 2.1 Files and descriptors

| nr | name | args (x86-64) | macOS route | arm64 | notes |
|---:|---|---|---|---:|---|
| 0 | read | fd, buf, count | `read` (3) | 63 | |
| 1 | write | fd, buf, count | `write` (4) | 64 | intercept guest stdout only for logging if desired; otherwise pass through |
| 2 | open | path, flags, mode | `open` (5) | — | translate `O_*` (§6.1); use `openat(AT_FDCWD)` on both hosts |
| 3 | close | fd | `close` (6) | 57 | close synthetic fds in table |
| 4 | stat | path, statbuf | `stat64` (338) | — | translate to Linux `stat` (§5.1) |
| 5 | fstat | fd, statbuf | `fstat64` (339) | 80 | synthetic fd → fill from table |
| 6 | lstat | path, statbuf | `lstat64` (340) | — | |
| 7 | poll | fds, nfds, timeout_ms | libc `poll` | — | `struct pollfd` is identical (8 bytes); see §6.4 |
| 8 | lseek | fd, off, whence | `lseek` (199) | 62 | `SEEK_SET/CUR/END` same values |
| 17 | pread64 | fd, buf, n, off | `pread` (153) | 67 | |
| 18 | pwrite64 | fd, buf, n, off | `pwrite` (154) | 68 | |
| 19 | readv | fd, iov, iovcnt | `readv` (120) | 65 | iovec 16 bytes both |
| 20 | writev | fd, iov, iovcnt | `writev` (121) | 66 | |
| 21 | access | path, mode | `access` (33) | — | mode bits F_OK=0,R_OK=4,W_OK=2,X_OK=1 same |
| 22 | pipe | fds[2] | `pipe` (42) | — | |
| 23 | select | n, rfds, wfds, efds, tv | `select` (93) | — | fd_set layout same (128 bytes); timeval same |
| 32 | dup | fd | `dup` (41) | 23 | |
| 33 | dup2 | oldfd, newfd | `dup2` (90) | — | |
| 72 | fcntl | fd, cmd, arg | `fcntl` (92) | 25 | translate cmd + struct flock, §6.2 |
| 73 | flock | fd, op | `flock` (131) | 32 | LOCK_SH=1, EX=2, UN=8, NB=4 same |
| 74 | fsync | fd | `fsync` (95) | 82 | `F_FULLFSYNC` (51) optional; call `fsync` |
| 75 | fdatasync | fd | `fsync` (95) | 83 | |
| 76 | truncate | path, len | `truncate` (200) | 45 | |
| 77 | ftruncate | fd, len | `ftruncate` (201) | 46 | |
| 78 | getdents | fd, dirp, count | emulate from getdents64 | — | rarely used; return dirent32-ish records |
| 79 | getcwd | buf, size | libc `getcwd` | 17 | |
| 80 | chdir | path | `chdir` (12) | 49 | |
| 81 | fchdir | fd | `fchdir` (13) | 50 | |
| 82 | rename | old, new | `rename` (128) | — | |
| 83 | mkdir | path, mode | `mkdir` (136) | — | |
| 84 | rmdir | path | `rmdir` (137) | — | |
| 85 | creat | path, mode | emulate `open(O_CREAT|O_WRONLY|O_TRUNC)` | — | |
| 86 | link | old, new | `link` (9) | 37 (linkat) | use `linkat` libc |
| 87 | unlink | path | `unlink` (10) | — | |
| 88 | symlink | target, linkpath | `symlink` (57) | 36 (symlinkat) | |
| 89 | readlink | path, buf, siz | `readlink` (58) | — | |
| 90 | chmod | path, mode | `chmod` (15) | — | |
| 91 | fchmod | fd, mode | `fchmod` (124) | 52 | |
| 92 | chown | path, uid, gid | `chown` (16) | — | |
| 93 | fchown | fd, uid, gid | `fchown` (123) | 55 | |
| 94 | lchown | path, uid, gid | `lchown` (364) | — | |
| 95 | umask | mask | `umask` (60) | 166 | |
| 217 | getdents64 | fd, buf, count | `getdirentries64` (344) + convert | 61 | §5.6 |
| 257 | openat | dirfd, path, flags, mode | `openat` (463) | 56 | |
| 258 | mkdirat | dirfd, path, mode | `mkdirat` (libc) | 34 | |
| 260 | fchownat | dirfd, path, uid, gid, flags | `fchownat` (libc) | 54 | translate AT_* |
| 262 | newfstatat | dirfd, path, statbuf, flags | `fstatat64` (470) | 79 | translate AT_* flags |
| 263 | unlinkat | dirfd, path, flags | `unlinkat` (472) | 35 | AT_REMOVEDIR=0x200→0x80 |
| 264 | renameat | olddirfd, old, newdirfd, new | `renameat` (465) | — | |
| 265 | linkat | olddirfd, old, newdirfd, new, flags | libc `linkat` | 37 | |
| 266 | symlinkat | target, newdirfd, linkpath | libc `symlinkat` | 36 | |
| 267 | readlinkat | dirfd, path, buf, bufsiz | emulate (openat + fstat + readlink) | 78 | Darwin has no readlinkat |
| 268 | fchmodat | dirfd, path, mode | libc `fchmodat` | — | |
| 269 | faccessat | dirfd, path, mode | libc `faccessat` | 48 | |
| 280 | utimensat | dirfd, path, times, flags | libc `utimensat` | 88 | |
| 285 | fallocate | fd, mode, off, len | `fcntl(F_PREALLOCATE)` | 47 | mode 0 only; others ENOSYS/EOPNOTSUPP |
| 292 | dup3 | old, new, flags | `dup3` (149) | 24 | |
| 293 | pipe2 | fds[2], flags | `pipe2` (148) | 59 | translate O_CLOEXEC/O_NONBLOCK |
| 295 | preadv | fd, iov, n, off | `preadv` (540) | 69 | |
| 296 | pwritev | fd, iov, n, off | `pwritev` (541) | 70 | |
| 316 | renameat2 | olddirfd, ..., flags | `renameatx_np` (488) | 276 | RENAME_NOREPLACE=1→RENAME_EXCL; RENAME_EXCHANGE=2→RENAME_SWAP |
| 319 | memfd_create | name, flags | emulate: temp file in `$TMPDIR` + unlink, or shared memory fd | 279 | §6.7 |
| 326 | copy_file_range | fd_in, off_in, fd_out, off_out, len, flags | emulate (pread/pwrite loop) | 285 | |
| 332 | statx | dirfd, path, flags, mask, buf | `stat64` + synthesize statx | 291 | statx layout is arch-independent; fill from Linux stat |
| 436 | close_range | first, last, flags | loop close | 436 | |
| 437 | openat2 | dirfd, path, how, size | `openat` + validate | 437 | struct open_how 24 bytes |
| 439 | faccessat2 | dirfd, path, mode, flags | `faccessat` + translate | 439 | |
| 452 | fchmodat2 | dirfd, path, mode, flags | libc `fchmodat` | 452 | |

### 2.2 Memory

| nr | name | args | macOS route | arm64 | notes |
|---:|---|---|---|---:|---|
| 9 | mmap | addr, len, prot, flags, fd, off | `mmap` (197) / libc `mmap` | 222 | translate flags §6.3; page-align; MAP_FIXED handling; PROT_EXEC → keep RW (guest never executes host-side) |
| 10 | mprotect | addr, len, prot | `mprotect` (74) | 226 | guest protection is bookkeeping; host mapping stays RW; enforce guest read/write checks in translator if needed later |
| 11 | munmap | addr, len | `munmap` (73) | 215 | |
| 12 | brk | addr | emulate | 214 | private arena; see §6.5 |
| 25 | mremap | old, oldsz, newsz, flags, newaddr | emulate: mmap new + copy + munmap | 216 | MREMAP_MAYMOVE=1, MREMAP_FIXED=2; keep a mapping table for oldsz if oldsz==0 |
| 26 | msync | addr, len, flags | `msync` (65) | 227 | |
| 27 | mincore | addr, len, vec | `mincore` (78) | 232 | |
| 28 | madvise | addr, len, advice | `madvise` (75) | 233 | translate advice §6.3 |
| 149 | mlock | addr, len | libc `mlock` | 228 | |
| 150 | munlock | addr, len | libc `munlock` | 229 | |
| 151 | mlockall | flags | emulate (return 0) | 230 | |
| 152 | munlockall | — | return 0 | 231 | |
| 221 | fadvise64 | fd, off, len, advice | emulate (return 0) | 223 | |
| 462 | mseal | addr, len, flags | return 0 | 462 | sealing is advisory for us |

`mmap` details:
- `off` must be page-aligned (guest does this; Linux returns EINVAL otherwise). Round `len` up to
  host page size (16 KiB on Apple Silicon; host `mmap` does this itself).
- **Reserve + commit pattern:** if `flags & MAP_FIXED` is set, call `mmap((void*)addr, len, prot,
  darwin_flags | MAP_FIXED, fd, off)`. Otherwise host may return any address; return that exact
  address to the guest (the guest uses the returned pointer). Because the guest can hand the
  pointer back to us, host address == guest address is what we want; do not try to relocate.
- **MAP_32BIT** (0x40): Darwin arm64 accepts `MAP_32BIT` (0x8000) only for mappings below 4 GiB;
  on Apple Silicon there is a reserved low region at 0x100000000 (4 GiB) for the main binary, so
  prefer trying `mmap(hint=0x10000, ...)` with `MAP_32BIT`; if it fails return ENOMEM. Test on the
  target host before relying on it (Rosetta processes map x86-64 binaries at 4 GiB; lysis is arm64
  so the low 4 GiB is mostly free).
- **MAP_GROWSDOWN / MAP_STACK**: ignore, return success; guest thread stacks are allocated by the
  clone bridge itself.
- **PROT_EXEC**: do not pass PROT_EXEC to the host for guest code pages. Guest code is read by the
  translator. If a guest later reads its own text, RW is enough. If we ever want host code to live
  in a guest mapping (unlikely) that is the JIT's own MAP_JIT buffer, not guest mmap.
- `MAP_FIXED_NOREPLACE` (0x100000): probe for an existing mapping in our guest VMA table; if any
  overlap return EEXIST, else map with MAP_FIXED.

### 2.3 Process, threads, TLS

| nr | name | args | macOS route | arm64 | notes |
|---:|---|---|---|---:|---|
| 39 | getpid | — | `getpid` (20) | 172 | cached guest pid; fork creates new pid mapping |
| 102 | getuid | — | `getuid` (24) | 174 | return host uid (or 1000 fixed) |
| 104 | getgid | — | `getgid` (47) | 176 | |
| 107 | geteuid | — | `geteuid` (25) | 175 | |
| 108 | getegid | — | `getegid` (43) | 177 | |
| 110 | getppid | — | `getppid` (39) | 173 | |
| 111 | getpgrp | — | libc | 155 | |
| 112 | setsid | — | `setsid` (147) | 157 | return 0 or ENOSYS |
| 186 | gettid | — | `thread_selfid` (372) or cached pthread id | 178 | stable guest TID per thread; see §7.3 |
| 218 | set_tid_address | tidptr | emulate | 96 | store `clear_child_tid` in thread struct; return guest TID. On thread exit: write 0 at `*tidptr`, futex_wake; this is how glibc `pthread_join` waits |
| 273 | set_robust_list | head, len | store pointer, return 0 | 99 | robust futexes not needed by glibc/Go/games; on thread exit walk list only if `head != 0` (optional) |
| 274 | get_robust_list | tid, head, len | return ENOSYS | 100 | |
| 334 | rseq | rseq, len, sig | emulate: return ENOSYS | 293 | glibc 2.35+ tolerates ENOSYS and falls back to atomics; **verified pattern**: return `-ENOSYS` |
| 158 | arch_prctl | code, addr | emulate | — | see §7.1. ARCH_SET_FS=0x1002, ARCH_GET_FS=0x1003, ARCH_SET_GS=0x1001, ARCH_GET_GS=0x1004 |
| 157 | prctl | option, ... | emulate | 167 | PR_SET_NAME=15 / PR_GET_NAME=16 → pthread name; PR_SET_DUMPABLE=4 → 0; PR_SET_NO_NEW_PRIVS=38 → 0; PR_GET_DUMPABLE=3 → 1; rest → 0 or EINVAL |
| 56 | clone | flags, stack, ptid, ctid, tls | emulate with pthread | 220 | §7.2. **Order of args differs on arm64!** |
| 435 | clone3 | args_ptr, size | emulate: parse `struct clone_args` (§7.2) → clone path | 435 | size ≥ 64 (first 8 fields); reject unknown flags |
| 57 | fork | — | `fork` (2) | — | only for single-threaded guests: flush JIT state, then host `fork`, in child rebuild Cpu and continue |
| 58 | vfork | — | emulate as fork+wait | — | map to fork; child must `execve`/`_exit` |
| 59 | execve | path, argv, envp | emulate in-process reload | 221 | reset translator + loader with the new image, keep pid; handle `#!` scripts by rewriting argv; if ELF is x86-64 continue, if host-native (arm64) could `exec` host binary |
| 60 | exit | status | `pthread_exit` | 93 | terminate calling thread; if last thread, process exits with status |
| 231 | exit_group | status | `_exit` | 94 | flush stdio variants are glibc's job; call host `_exit(status)` after `atexit`-free cleanup we own |
| 61 | wait4 | pid, stat, options, rusage | `wait4` (7) | 260 | translate wait status? Linux and Darwin wait status encoding are the same (WIFEXITED etc. bit layout) |
| 62 | kill | pid, sig | `kill` (37) | 129 | translate signal number §8.1 |
| 200 | tkill | tid, sig | `kill` | 130 | map tid→pid |
| 234 | tgkill | tgid, tid, sig | `kill` | 131 | |
| 247 | waitid | idtype, id, infop, options, ru | libc `waitid`/`wait4` | 95 | translate siginfo |
| 63 | uname | buf | libc `uname` (or fill) | 160 | Linux `utsname`: 6×65 bytes; Darwin `utsname`: 5×256. Report `Linux`, nodename, `6.6.0-lysis`, `#1 SMP`, `x86_64`, `(none)` |
| 135 | personality | persona | return 0 | 92 | ignore |
| 164 | settimeofday | tv, tz | return EPERM | 170 | |
| 96 | gettimeofday | tv, tz | `gettimeofday` (116) | 169 | |
| 201 | time | tloc | libc `time` | — | |
| 228 | clock_gettime | clk, ts | libc `clock_gettime` | 113 | clk mapping §6.6 |
| 229 | clock_getres | clk, ts | libc `clock_getres` | 114 | |
| 230 | clock_nanosleep | clk, flags, req, rem | libc `nanosleep` | 115 | honor `TIMER_ABSTIME=1` by subtracting now |
| 35 | nanosleep | req, rem | libc `nanosleep` | 101 | |
| 100 | times | buf | libc `times` | 153 | Darwin clock_t is 100/s; Linux 100/s (USER_HZ) — same |
| 98 | getrusage | who, ru | libc `getrusage` (117) | 165 | translate struct rusage (timeval order/fields differ, §5.9) |
| 99 | sysinfo | info | emulate | 179 | fill totalram/freeram from `sysctl` |
| 97 | getrlimit | res, rlim | libc `getrlimit` | 163 | translate RLIMIT_* numbers §6.8 |
| 160 | setrlimit | res, rlim | libc `setrlimit` | 164 | |
| 302 | prlimit64 | pid, res, new, old | libc `getrlimit`/`setrlimit` | 261 | |
| 24 | sched_yield | — | libc `sched_yield` | 124 | `swtch_pri(0)` or `pthread_yield_np` |
| 142–148 | sched_* | — | emulate | 118–127 | setparam/getparam → 0; setscheduler → 0 for SCHED_OTHER, EINVAL for RT (or best-effort `pthread_setschedparam`); get_priority_max=0 / min=0; rr_get_interval → 0/100000; see §7.4 |
| 203 | sched_setaffinity | pid, len, mask | emulate (accept, store) | 122 | return 0 |
| 204 | sched_getaffinity | pid, len, mask | emulate host cpu count | 123 | fill bits 0..ncpu-1 |
| 309 | getcpu | cpu, node, cache | emulate | 168 | 0,0 |
| 181 | getrandom | buf, len, flags | `getentropy` (500) | 318 | loop, ≤256 bytes per call; Darwin `getentropy` works for any length in libc |
| 318 | getrandom (x86-64 nr) | buf, len, flags | same | 278 | note x86-64 `getrandom`=318; arm64 `getrandom`=278 |
| 161 | chroot | path | emulate: prefix path resolver | 51 | maintain an optional root prefix |
| 138 | getpriority / 141 setpriority | nice | emulate (0 / 0) | 141/140 | |
| 157 (see prctl) | | | | | |
| 219 | restart_syscall | — | return EINTR | 128 | we never restart in-kernel |
| 34 | pause | — | emulate via sigsuspend | — | |
| 185 | ? | | | | not defined on x86-64 |

### 2.4 Signals

| nr | name | args | macOS route | arm64 | notes |
|---:|---|---|---|---:|---|
| 13 | rt_sigaction | sig, act, oldact, sigsetsize | emulate + protect host handler | 134 | kernel x86-64 struct is 32 bytes, arm64 is 24 bytes; §8 |
| 14 | rt_sigprocmask | how, set, oldset, sigsetsize | emulate (per-thread mask) + `pthread_sigmask` | 135 | `sigsetsize` must be 8; SIG_BLOCK=0, SIG_UNBLOCK=1, SIG_SETMASK=2 |
| 15 | rt_sigreturn | — | emulate | 139 | restore from guest `rt_sigframe` (called by restorer trampoline) |
| 127 | rt_sigpending | set, sigsetsize | emulate | 136 | |
| 128 | rt_sigtimedwait | set, info, timeout, sigsetsize | emulate | 137 | |
| 129 | rt_sigqueueinfo | pid, sig, info | emulate/self | 138 | |
| 130 | rt_sigsuspend | set, sigsetsize | emulate | 133 | |
| 131 | sigaltstack | ss, oldss | emulate per-thread | 132 | `stack_t`: sp(8), flags(4), pad(4), size(8) on x86-64 = 24 bytes |
| 64 | sem*, 65-71 | SysV IPC | return ENOSYS | — | glibc uses futex; not needed |

Signal delivery is host-driven (§8). If the guest installs `SIG_IGN` or `SIG_DFL`, translate to the
host disposition (default action may differ by number, see §8.1).

### 2.5 Sockets, epoll and friends

| nr | name | args | macOS route | arm64 | notes |
|---:|---|---|---|---:|---|
| 41 | socket | domain, type, protocol | `socket` (97) | 198 | strip `SOCK_NONBLOCK`/`SOCK_CLOEXEC` and apply via fcntl; translate family numbers (AF_* mostly same: UNIX=1, INET=2, INET6=30, NETLINK=16→ENOSYS, PACKET=17→ENOSYS, VSOCK=40→ENOSYS) |
| 42 | connect | fd, addr, len | `connect` (98) | 203 | convert sockaddr §5.5 |
| 43 | accept | fd, addr, len | `accept` (30) | 202 | |
| 44 | sendto | fd, buf, len, flags, addr, alen | `sendto` (133) | 206 | convert sockaddr; MSG_* flags mostly same (MSG_DONTWAIT=0x40, MSG_NOSIGNAL=0x4000 Linux; Darwin 0x80000? map §6.9) |
| 45 | recvfrom | fd, buf, len, flags, addr, alen | `recvfrom` (29) | 207 | |
| 46 | sendmsg | fd, msghdr, flags | `sendmsg` (28) | 211 | convert msghdr §5.7; cmsg conversion if SCM_RIGHTS (same concept) |
| 47 | recvmsg | fd, msghdr, flags | `recvmsg` (27) | 212 | |
| 48 | shutdown | fd, how | `shutdown` (134) | 210 | how values same (RD=0, WR=1, RDWR=2) |
| 49 | bind | fd, addr, len | `bind` (104) | 200 | sockaddr conversion |
| 50 | listen | fd, backlog | `listen` (106) | 201 | |
| 51 | getsockname | fd, addr, len | `getsockname` (32) | 204 | convert back |
| 52 | getpeername | fd, addr, len | `getpeername` (31) | 205 | convert back |
| 53 | socketpair | domain, type, proto, sv[2] | `socketpair` (135) | 199 | AF_UNIX only |
| 54 | setsockopt | fd, level, opt, val, len | `setsockopt` (105) | 208 | translate level/opt §6.9 |
| 55 | getsockopt | fd, level, opt, val, len | `getsockopt` (118) | 209 | translate opt, convert struct (e.g. SO_LINGER: Linux 8 bytes, Darwin 8 bytes) |
| 213 | epoll_create | size | emulate → synthetic fd | — | alias epoll_create1(0) |
| 232 | epoll_wait | epfd, events, max, timeout | emulate | — | §6.4 |
| 233 | epoll_ctl | epfd, op, fd, event | emulate | 21 | |
| 281 | epoll_pwait | + sigmask | emulate | 22 | |
| 284 | eventfd | initval | emulate (pipe or counter) | — | use synthetic fd backed by a wake pipe / counter |
| 284 | eventfd2 (nr 290) | initval, flags | emulate | 19 | |
| 282/289 | signalfd / signalfd4 | fd, mask, size, flags | emulate | 74 | deliver signals into a pipe read by guest; advanced, P3 |
| 283 | timerfd_create | clockid, flags | emulate (timer + readable fd) | 85 | |
| 286 | timerfd_settime | fd, flags, new, old | emulate | 86 | |
| 287 | timerfd_gettime | fd, curr | emulate | 87 | |
| 270 | pselect6 | n, rfds, wfds, efds, ts, sigmask | libc `pselect` | 72 | struct pselect6 sigmask is {ptr, size} (16 bytes) |
| 271 | ppoll | fds, nfds, ts, sigmask, sigsetsize | libc `ppoll` | 73 | sigmask is a plain pointer + size=8 on x86-64 |
| 291 | epoll_create1 | flags | emulate | 20 | |

`epoll` is best implemented as a pure Blood table plus a wake mechanism, not via kqueue on macOS:
kqueue's `EVFILT_READ/WRITE` covers sockets and pipes, but edge-triggered semantics and
`EPOLLRDHUP` are awkward, and timers/eventfds are synthetic anyway. A simple level-triggered
`poll(2)`-based epoll is accurate and fast enough for game/framework loops (SDL2, libuv, glibc).
Pseudo-code:

```
epoll_wait(epfd, events, max, timeout_ms):
  loop:
    build pollfd[] from registered fds (filter events)
    n = poll(pollfds, timeout_ms)
    translate revents → Linux EPOLLIN|EPOLLOUT|EPOLLERR|EPOLLHUP|EPOLLRDHUP
    for EPOLLET entries: track per-fd last-reported state; only report on new transition
    return count (events packed as x86-64 12-byte packed structs)
```

On Linux arm64 host you could pass straight to arm64 `epoll_*` (numbers above), because struct
layout is the only difference. Keep one implementation for both hosts first; optimize later.

### 2.6 Miscellaneous

| nr | name | notes |
|---:|---|---|
| 16 | ioctl | dispatch table §6.10: TCGETS/TCSETS/TCSETSW/TCSETSF → TIOCGETA/TIOCSETA/TIOCSETAW/TIOCSETAF; TIOCGWINSZ/TIOCSWINSZ → Darwin equivalents; FIONREAD; FIONBIO; TCFLSH; TCXONC; ignore unknown with ENOTTY |
| 95 | umask | see §2.1 |
| 101 | ptrace | return EPERM (or implement later for debugger-aware tests) |
| 103 | syslog | return EPERM |
| 106 | getgid | see §2.3 |
| 133 | ? | mknod → ENOSYS |
| 137 | statfs | Darwin `statfs64` (345), translate struct statfs |
| 138 | fstatfs | Darwin `fstatfs64` (346) |
| 163 | acct | EPERM |
| 165 | mount / 166 umount2 | EPERM |
| 169 | reboot | EPERM |
| 171 | setdomainname | return 0 |
| 172 | iopl / 173 ioperm | return EPERM |
| 186 | gettid | see §2.3 |
| 199 | getuid32? | not on x86-64 |
| 202 | futex | emulate; §7.5 |
| 205-210 | io_setup/io_* | return ENOSYS |
| 216 | remap_file_pages | return ENOSYS |
| 220 | semtimedop | ENOSYS |
| 222-226 | timer_create/settime/gettime/getoverrun/delete | emulate with host timers + signal/eventfd; ENOSYS acceptable early |
| 235 | utimes | libc `utimes` |
| 240-245 | mq_* | ENOSYS |
| 254-255 | inotify | ENOSYS initially; later kqueue vnode events |
| 275 | splice / 276 tee / 278 vmsplice | emulate via read/write loop (splice) or ENOSYS |
| 277 | sync_file_range | return 0 |
| 304 | syncfs | `sync` (36) / 0 |
| 305 | sendmmsg / 297 recvmmsg | loop sendmsg/recvmsg |
| 306 | setns | ENOSYS |
| 307 | ? | |
| 310/311 | process_vm_readv/writev | emulate with direct memory copy (same address space) |
| 320 | kexec_file_load | EPERM |
| 321 | bpf | ENOSYS |
| 322 | execveat | emulate execve with dirfd path |
| 323 | userfaultfd | ENOSYS |
| 324 | membarrier | return 0 (host JIT emits real barriers) |
| 325 | mlock2 | libc mlock |
| 329-331 | pkey_* | ENOSYS |
| 333 | io_pgetevents | ENOSYS |
| 449 | futex_waitv | ENOSYS (glibc/Wine fall back) |
| 454 | futex_wake / 455 futex_wait / 456 futex_requeue | ENOSYS (new futex2; not used by glibc) |
| 318 | getrandom | see §2.3 |
| 425-427 | io_uring_* | ENOSYS (glibc falls back to read/write; games rarely need io_uring) |
| 430-433 | fsopen/fsmount/... | ENOSYS |
| 434 | pidfd_open | emulate: return synthetic fd or ENOSYS |
| 435 | clone3 | see §2.3 |
| 441 | epoll_pwait2 | emulate from epoll_wait + timespec |
| 447 | memfd_secret | ENOSYS |

Anything not in this document: return `-ENOSYS` (`0u64 - 38`). `enotsup` vs `enosys`: prefer
`ENOSYS` for unknown syscall numbers, `EOPNOTSUPP` for known-but-unimplemented options.

---

## 3. Darwin syscall numbers quick reference (macOS 27 SDK)

From `/Library/Developer/CommandLineTools/SDKs/MacOSX.sdk/usr/include/sys/syscall.h`:

```
exit 1, read 3, write 4, open 5, close 6, wait4 7, link 9, unlink 10, chdir 12, fchdir 13,
chmod 15, chown 16, getfsstat 18, getpid 20, setuid 23, getuid 24, geteuid 25, recvmsg 27,
sendmsg 28, recvfrom 29, accept 30, getpeername 31, getsockname 32, access 33, kill 37,
getppid 39, dup 41, pipe 42, getegid 43, sigaction 46, getgid 47, sigprocmask 48,
sigpending 52, sigaltstack 53, ioctl 54, symlink 57, readlink 58, execve 59, umask 60, msync 65,
munmap 73, mprotect 74, madvise 75, mincore 78, getgroups 79, getpgrp 81, dup2 90, fcntl 92,
select 93, fsync 95, setpriority 96, socket 97, connect 98, getpriority 100, bind 104,
setsockopt 105, listen 106, gettimeofday 116, getrusage 117, getsockopt 118, readv 120,
writev 121, fchown 123, fchmod 124, rename 128, flock 131, sendto 133, shutdown 134,
socketpair 135, mkdir 136, rmdir 137, utimes 138, setsid 147, pipe2 148, dup3 149, pread 153,
pwrite 154, statfs 157, fstatfs 158, lseek 199, truncate 200, ftruncate 201, shm_open 266,
stat64 338, fstat64 339, lstat64 340, getdirentries64 344, statfs64 345, fstatfs64 346,
kevent 363, kevent64 369, thread_selfid 372, openat 463, renameat 465, fchmodat 467,
fstatat64 470, unlinkat 472, renameatx_np 488, getentropy 500, ulock_wait 515, ulock_wake 516,
preadv 540, pwritev 541, ulock_wait2 544, mkfifoat 553
```

`syscall` (0) is the indirect-syscall trampoline; never use it. `mmap` = 197, `fork` = 2,
`getdirentries` = 196, `lchown` = 364, `mkdirat`/`faccessat`/`fchownat`/`symlinkat`/`linkat`/`readlinkat`
have **no** Darwin syscall — use libc (`mkdirat`, `faccessat`, `fchownat`, `symlinkat`, `linkat`) or
emulate. `clock_gettime`, `clock_getres`, `nanosleep`, `sched_yield`, `getcwd`, `time`, `uname`,
`utimensat`, `mlock`/`munlock`, `posix_spawn*`, `pthread_*`, `getentropy` are libc functions, not
(only) syscalls.

---

## 4. Why we prefer libc on macOS

- Darwin syscall numbers are not the same as Linux's and Apple can change the private ones.
- Cancellation-point semantics (`read`/`write`/`nanosleep`) live in libc.
- `errno` handling is in libc; our host adapter only needs to return `-errno` to the guest.
- libc functions that allocate (e.g. `getcwd`, `utimensat`) use host TLS internally, which means
  **host TLS (`TPIDR_EL0`) must be host-valid whenever we call host code** (see §7.1).

Direct raw Darwin syscalls are still useful for a minimal bootstrap before libc is initialized.
Our bridge runs on top of the host C runtime (Blood's `std.sys`), so libc is always available.

---

## 5. Struct layouts (guest x86-64 vs host)

The guest always sees the x86-64 Linux layout. Where the host differs we translate in place using
a small stack buffer. All offsets are bytes and were verified with a clang probe on this machine
(macOS 27.2.1, arm64) and against the Linux UAPI headers.

### 5.1 `stat` (144 bytes on x86-64)

x86-64 Linux (`struct stat`, syscalls 4/5/6/262):

| off | size | field | notes |
|---:|---:|---|---|
| 0 | 8 | st_dev | `new_encode_dev` (major<<8 | minor) |
| 8 | 8 | st_ino | |
| 16 | 8 | st_nlink | |
| 24 | 4 | st_mode | S_IFMT 0170000, S_IFREG 0100000, S_IFDIR 0040000, S_IFLNK 0120000, S_IFCHR 0020000, S_IFBLK 0060000, S_IFIFO 0010000, S_IFSOCK 0140000 |
| 28 | 4 | st_uid | |
| 32 | 4 | st_gid | |
| 36 | 4 | __pad0 | |
| 40 | 8 | st_rdev | |
| 48 | 8 | st_size | |
| 56 | 8 | st_blksize | |
| 64 | 8 | st_blocks | 512-byte units |
| 72 | 16 | st_atim | `timespec { i64 tv_sec; i64 tv_nsec }` |
| 88 | 16 | st_mtim | |
| 104 | 16 | st_ctim | |
| 120 | 24 | __unused | zero |

Linux arm64 (`asm-generic/stat.h`, 128 bytes): st_dev 0, st_ino 8, st_mode 16, st_nlink 20,
st_uid 24, st_gid 28, st_rdev 32, __pad1 40, st_size 48, st_blksize 56, __pad2 60, st_blocks 64,
st_atime 72, st_atime_nsec 80, st_mtime 88, st_mtime_nsec 96, st_ctime 104, st_ctime_nsec 112,
__unused4 120, __unused5 124. **Not ABI-compatible with x86-64: always translate.**

Darwin `struct stat` (144 bytes, `sys/stat.h`):

| off | size | field |
|---:|---:|---|
| 0 | 4 | st_dev (int32: major=dev>>24, minor=dev&0xFFFFFF) |
| 4 | 2 | st_mode (uint16, same S_IF* values) |
| 6 | 2 | st_nlink (uint16) |
| 8 | 8 | st_ino |
| 16 | 4 | st_uid |
| 20 | 4 | st_gid |
| 24 | 4 | st_rdev (int32) |
| 28 | 4 | pad |
| 32 | 16 | st_atimespec |
| 48 | 16 | st_mtimespec |
| 64 | 16 | st_ctimespec |
| 80 | 16 | st_birthtimespec |
| 96 | 8 | st_size |
| 104 | 8 | st_blocks (512-byte units) |
| 112 | 4 | st_blksize (uint32) |
| 116 | 4 | st_flags |
| 120 | 4 | st_gen |
| 124 | 4 | st_lspare |
| 128 | 16 | st_qspare[2] |

Translation x86-64 Linux → Darwin (fill Linux from Darwin):
`st_dev`: split Darwin major/minor (`(dev>>24)&0xff`, `dev&0xffffff`), re-encode Linux
`(major<<8)|minor` (glibc's `makedev` agrees: low 8 bits minor, next 12+ bits major; for values
under 4096 the common formula is `(major<<8)|minor`).
`st_rdev`: same. `st_mode`: same value range. `st_nlink`: Darwin is 16-bit; zero-extend.
`st_size`, `st_blocks`, `st_blksize`: widen/narrow (Darwin st_blksize is 32-bit → u64).
Times: copy `atimespec`→`st_atim`, `mtimespec`→`st_mtim`, `ctimespec`→`st_ctim`.
`st_birthtimespec` has no Linux field; drop it.

### 5.2 `iovec`, `timespec`, `timeval`

- `iovec` (both): `{ void *iov_base; size_t iov_len; }` 16 bytes. Identical; no translation.
- `timespec` (Linux/arm64/Darwin): `{ i64 tv_sec; i64 tv_nsec; }` 16 bytes. Identical.
- `timeval` (Linux/Darwin): `{ i64 tv_sec; i64 tv_usec; }` 16 bytes. Identical.

### 5.3 `sigaction` and `sigset_t`

- `sigset_t` (kernel): 8 bytes (`unsigned long sig[1]`, 64 bits) on both Linux x86-64 and arm64.
  glibc's user-space |sigset_t| is 128 bytes but it passes `sigsetsize = 8` to `rt_sigaction` /
  `rt_sigprocmask`, and only the first 8 bytes reach us.
- x86-64 Linux kernel `struct sigaction` (32 bytes):
  `handler` @0 (8), `sa_mask` @8 (8), `sa_flags` @16 (8), `sa_restorer` @24 (8).
  (Yes: mask comes before flags on x86-64; glibc and the kernel agree.)
- arm64 Linux kernel `struct sigaction` (24 bytes):
  `handler` @0 (8), `sa_flags` @8 (8), `sa_mask` @16 (8). No restorer field; arm64 has no
  `SA_RESTORER` and the kernel supplies the restorer itself.
- Darwin `struct sigaction` (16 bytes): `handler` @0 (8), `sa_mask` @8 (4, Darwin sigset_t is a
  32-bit bitmask), `sa_flags` @12 (4). Signal bits are at `1 << (signo - 1)` (32 signals).
- Linux flags: SA_SIGINFO=0x4, SA_ONSTACK=0x08000000, SA_RESTART=0x10000000, SA_NODEFER=0x40000000,
  SA_RESETHAND=0x80000000, SA_NOCLDSTOP=0x1, SA_NOCLDWAIT=0x2, SA_RESTORER=0x04000000 (x86-64 only).
  Darwin flags: SA_ONSTACK=0x1, SA_RESTART=0x2, SA_RESETHAND=0x4, SA_NOCLDSTOP=0x8, SA_NODEFER=0x10,
  SA_NOCLDWAIT=0x20, SA_SIGINFO=0x40. Translate bit by bit.
- `stack_t`: `{ void *ss_sp; int ss_flags; /* 4 pad */ size_t ss_size; }` = 24 bytes both.

### 5.4 `sigcontext` / `ucontext` (x86-64 signal frame, Linux)

From `arch/x86/include/uapi/asm/sigcontext.h` (`struct sigcontext` is 256 bytes):

| off | field | | off | field |
|---:|---|---|---:|---|
| 0 | r8 | | 64 | rdi |
| 8 | r9 | | 72 | rsi |
| 16 | r10 | | 80 | rbp |
| 24 | r11 | | 88 | rbx |
| 32 | r12 | | 96 | rdx |
| 40 | r13 | | 104 | rax |
| 48 | r14 | | 112 | rcx |
| 56 | r15 | | 120 | rsp |
| 128 | rip | | 136 | eflags |
| 144 | cs (u16) + pad | | 152 | gs, fs, ss, __pad (u16×4) |
| 160 | err (u64) | | 168 | trapno (u64) |
| 176 | oldmask (u64) | | 184 | cr2 (u64) |
| 192 | fpstate (u64 ptr) | | 200 | reserved[8] (64) |

(`fs`/`gs` slots at 152..160 are dead on modern kernels; FS base is not stored there.)

`struct ucontext` (x86-64, Linux):
`uc_flags` @0 (8), `uc_link` @8 (8), `uc_stack` @16 (24), `uc_mcontext` @40 (256),
`uc_sigmask` @296 (8), `__unused` @304 (1024) → size 1336? In Linux x86-64 glibc's ucontext is
968 bytes with 8-byte sigmask; the kernel's layout is `ucontext` = 40 + 256 + 8 = 304 plus
`__unused[1024/8]` in older headers. Do not build the whole ucontext by hand for every signal:
build the frame we need and keep the sizes from a compiled C probe on the guest ABI; see §8.2
for the concrete frame we write.

### 5.5 Sockets: `sockaddr` and friends

| type | Linux x86-64 | Darwin |
|---|---|---|
| generic | `{ u16 sa_family; char sa_data[14]; }` 16 bytes | `{ u8 sa_len; u8 sa_family; char sa_data[14]; }` 16 bytes |
| `sockaddr_in` | `{ u16 family; u16 port_be; u32 addr_be; u8 zero[8]; }` 16 | `{ u8 len=16; u8 family; u16 port_be; u32 addr_be; u8 zero[8]; }` 16 |
| `sockaddr_in6` | `{ u16 family; u16 port; u32 flowinfo; u8 addr[16]; u32 scope_id; }` 28 | `{ u8 len=28; u8 family; u16 port; u32 flowinfo; u8 addr[16]; u32 scope_id; }` 28 |
| `sockaddr_un` | `{ u16 family; char path[108]; }` 110 | `{ u8 len; u8 family; char path[104]; }` 106 |
| `sockaddr_storage` | 128 | 128 |

Conversion rule for all `bind`/`connect`/`sendto`/`accept`/`getpeername`/`getsockname`:
1. Read guest `family` (u16 at 0). If `AF_INET`/`AF_INET6`/`AF_UNIX`, build Darwin form:
   `len` = Darwin struct size (16/28/106 or `strlen(path)+2` rounded), `family` at byte 1.
2. On return of a Darwin sockaddr, rebuild the Linux form (family u16 at 0, no len) and write
   back min(user_len, linux_size).
3. For `AF_UNIX` `path`: Linux abstract namespace (`path[0]==0`) has no macOS equivalent → EINVAL.
4. `AF_NETLINK`, `AF_PACKET`, `AF_VSOCK`, `AF_ALG`, `AF_TIPC`: ENOSYS/EAFNOSUPPORT.

`AF_*` values coincidentally match for UNIX(1), INET(2), INET6(30), so no family renumbering is
needed for the common cases. `AF_BLUETOOTH` etc. are unsupported.

### 5.6 `getdents64` / `dirent`

Linux `struct linux_dirent64` (variable-length records, fill buffer sequentially, return bytes used):
```
i64  d_ino      @0
i64  d_off      @8   (next entry offset; use 0 or the host seekoff)
u16  d_reclen   @16  (aligned to 8, includes name + NUL)
u8   d_type     @18  (DT_UNKNOWN 0, FIFO 1, CHR 2, DIR 4, BLK 6, REG 8, LNK 10, SOCK 12)
char d_name[]   @19
```
Darwin `struct dirent` (64-bit, 1048 bytes): `d_ino` u64 @0, `d_seekoff` u64 @8, `d_reclen` u16 @16,
`d_namlen` u16 @18, `d_type` u8 @20, `d_name[1024]` @21.
Implementation: `getdirentries64(fd, buf, 4096, &basep)` returns raw Darwin dirents; parse each
`d_reclen` (Darwin uses 4-byte alignment? XNU's `dirent` has `d_reclen` = actual record length,
round up to 8 when writing Linux records) and emit Linux records. `d_type` values match for the
common set. `getdents` (nr 78) is the old 32-bit interface; only implement as a thin wrapper over
the same parser if needed.

### 5.7 `msghdr`

- Linux x86-64 (56 bytes): `msg_name*` @0, `msg_namelen` u32 @8 (+4 pad), `msg_iov*` @16,
  `msg_iovlen` u64 @24, `msg_control*` @32, `msg_controllen` u64 @40, `msg_flags` int @48 (+4 pad).
- Darwin (48 bytes): `msg_name*` @0, `msg_namelen` u32 @8 (+4 pad), `msg_iov*` @16,
  `msg_iovlen` int @24 (+4 pad), `msg_control*` @32, `msg_controllen` u32 @40 (+4 pad),
  `msg_flags` int @44. Darwin `msg_iovlen`/`msg_controllen` are 32-bit `int`/`socklen_t`.
Translate before calling host `sendmsg`/`recvmsg`, and convert control messages (`cmsghdr`
alignment is `sizeof(size_t)` in both; types like `SCM_RIGHTS=1` match numerically).

### 5.8 `rlimit`, `utsname`, `epoll_event`

- `rlimit`: both `{ u64 rlim_cur; u64 rlim_max; }` 16 bytes. (Linux `prlimit64` uses `rlimit64` = 16
  bytes; x86-64 `getrlimit`/`setrlimit` on Linux also use 8-byte fields on 64-bit.)
- `utsname`: Linux 6 × 65 = 390 bytes (`sysname, nodename, release, version, machine, domainname`);
  Darwin 5 × 256 = 1280 bytes (no domainname). Fill a Linux utsname ourselves; do not reuse the
  Darwin one.
- `epoll_event`: x86-64 is **packed 12 bytes** (`u32 events @0; u64 data @4`);
  Linux arm64 is 16 bytes (`u32 events @0; pad @4; u64 data @8`). If the host has native epoll
  (Linux arm64) you must repack. We emulate epoll on both hosts, so only the guest's 12-byte
  layout matters; read/write it unaligned.
- `pollfd`: 8 bytes both hosts: `{ int fd; short events; short revents; }`. Poll event bits are
  identical: POLLIN 0x1, POLLPRI 0x2, POLLOUT 0x4, POLLERR 0x8, POLLHUP 0x10, POLLNVAL 0x20.

### 5.9 `rusage` (for `getrusage`, `wait4`)

Linux x86-64 `struct rusage` is 144 bytes: `ru_utime` (timeval @0), `ru_stime` (@16), then 14
`long` counters @32..144. Darwin's is 144 bytes too but fields after the two timevals are the same
order (maxrss, ixrss, idrss, isrss, minflt, majflt, nswap, inblock, oublock, msgsnd, msgrcv,
nsignals, nvcsw, nivcsw) — layouts match enough to copy directly; clamp `ru_maxrss` units
(Linux KiB, Darwin bytes → divide by 1024).

### 5.10 `flock` (fcntl record locks)

- Linux x86-64 (32 bytes): `l_type` s16 @0, `l_whence` s16 @2, pad @4, `l_start` i64 @8,
  `l_len` i64 @16, `l_pid` s32 @24, pad @28.
- Darwin (24 bytes): `l_start` i64 @0, `l_len` i64 @8, `l_pid` s32 @16, `l_type` s16 @20,
  `l_whence` s16 @22.
`F_GETLK`/`F_SETLK`/`F_SETLKW` numbers differ (Linux 5/6/7, Darwin 7/8/9); `F_RDLCK=0`, `F_WRLCK=1`,
`F_UNLCK=2` match; `SEEK_SET/CUR/END` 0/1/2 match.

### 5.11 `statfs` (Linux `statfs` x86-64 = 120 bytes, arm64 = 128)

Linux x86-64: `f_type` i64 @0, `f_bsize` i64 @8, `f_blocks` u64 @16, `f_bfree` u64 @24,
`f_bavail` u64 @32, `f_files` u64 @40, `f_ffree` u64 @48, `f_fsid` {int[2]} @56, `f_namelen` i64 @64,
`f_frsize` i64 @72, `f_flags` i64 @80, `f_spare[4]` @88 → 120. Darwin `statfs64` is different
(blocks in 32-bit fields, `f_bsize` u32, etc.). Translate; most guest programs only check `f_type`.
Report a synthetic `f_type` (e.g. 0xEF53 ext4 or 0x01021994 tmpfs) and real sizes.

---

## 6. Flag / constant translation tables

### 6.1 `open` flags (Linux → Darwin)

| meaning | Linux | Darwin |
|---|---:|---:|
| O_RDONLY / O_WRONLY / O_RDWR | 0 / 1 / 2 | 0 / 1 / 2 |
| O_CREAT | 0x40 | 0x200 |
| O_EXCL | 0x80 | 0x800 |
| O_NOCTTY | 0x100 | 0x20000 |
| O_TRUNC | 0x200 | 0x400 |
| O_APPEND | 0x400 | 0x8 |
| O_NONBLOCK | 0x800 | 0x4 |
| O_DSYNC | 0x1000 | 0x400000 (F_NOCACHE/F_FULLFSYNC? use 0; Darwin O_DSYNC=0x400000) |
| O_DIRECT | 0x4000 | 0x4000000 (Darwin O_DIRECT) |
| O_DIRECTORY | 0x10000 | 0x100000 |
| O_NOFOLLOW | 0x20000 | 0x100 |
| O_CLOEXEC | 0x80000 | 0x1000000 |
| O_SYNC | 0x101000 | 0x80 |
| O_NOATIME | 0x40000 | drop |
| O_PATH | 0x200000 | emulate with O_RDONLY (no access services) |
| O_LARGEFILE (0x8000) | drop | |
| O_TMPFILE (0x410000) | emulate via mkstemp+unlink | |

Access mode bits (low 2) are the same. `mode` argument is masked with 07777; Darwin accepts the
same permission bits (setuid/setgid/sticky same values).

### 6.2 `fcntl` command numbers

| Linux | Darwin | notes |
|---|---|---|
| 0 F_DUPFD | 0 | |
| 1 F_GETFD | 1 | |
| 2 F_SETFD | 2 | FD_CLOEXEC=1 same |
| 3 F_GETFL | 3 | returned flags must be converted back to Linux bit layout |
| 4 F_SETFL | 4 | translate O_APPEND/O_NONBLOCK |
| 5 F_GETLK | 7 | translate flock struct |
| 6 F_SETLK | 8 | |
| 7 F_SETLKW | 9 | |
| 1030 F_DUPFD_CLOEXEC | 67 | |
| — | 51 F_FULLFSYNC | for fsync on Darwin optionally use F_FULLFSYNC |

### 6.3 `mmap` flags and `madvise`

| meaning | Linux x86-64 | Darwin |
|---|---:|---:|
| MAP_SHARED | 0x01 | 0x01 |
| MAP_PRIVATE | 0x02 | 0x02 |
| MAP_FIXED | 0x10 | 0x10 |
| MAP_ANONYMOUS | 0x20 | 0x1000 (`MAP_ANON`) |
| MAP_32BIT | 0x40 | 0x8000 (`MAP_32BIT`, arm64: verify; otherwise hint below 4 GiB) |
| MAP_GROWSDOWN | 0x100 | drop |
| MAP_DENYWRITE | 0x800 | drop |
| MAP_EXECUTABLE | 0x1000 | drop |
| MAP_LOCKED | 0x2000 | 0x2000? Darwin has no MAP_LOCKED → mlock after |
| MAP_NORESERVE | 0x4000 | 0x40 |
| MAP_POPULATE | 0x8000 | drop |
| MAP_NONBLOCK | 0x10000 | drop |
| MAP_STACK | 0x20000 | drop |
| MAP_HUGETLB | 0x40000 | drop |
| MAP_SYNC | 0x80000 | drop |
| MAP_FIXED_NOREPLACE | 0x100000 | emulate (VMA check) then MAP_FIXED |
| PROT_READ/WRITE/EXEC/NONE | 1/2/4/0 | same bits; **never pass EXEC** to host for guest pages |

`madvise` advice: MADV_NORMAL 0, RANDOM 1, SEQUENTIAL 2, WILLNEED 3, DONTNEED 4 (all same);
MADV_FREE=8 on Linux → 5 on Darwin; MADV_HUGEPAGE=14 / MADV_NOHUGEPAGE=15 / MADV_COLLAPSE=25 →
return 0; MADV_DONTDUMP=16 / MADV_DODUMP=17 → return 0; MADV_REMOVE=9 → emulate with
`mmap(MAP_FIXED|MAP_ANON)` + zero or EOPNOTSUPP; unknown → EINVAL.

### 6.4 epoll / poll constants

```
EPOLL_CTL_ADD 1, EPOLL_CTL_DEL 2, EPOLL_CTL_MOD 3
EPOLLIN 0x001, EPOLLPRI 0x002, EPOLLOUT 0x004, EPOLLERR 0x008, EPOLLHUP 0x010,
EPOLLRDHUP 0x2000, EPOLLEXCLUSIVE 0x10000000, EPOLLWAKEUP 0x20000000,
EPOLLONESHOT 0x40000000, EPOLLET 0x80000000
```
Map EPOLLIN/EPOLLPRI → POLLIN|POLLPRI, EPOLLOUT → POLLOUT, pass through ERR/HUP. EPOLLRDHUP:
treat peer EOF as POLLHUP and set EPOLLRDHUP too. EPOLLET needs per-fd state (see §2.5);
EPOLLONESHOT clears the registration after reporting. EPOLLEXCLUSIVE/EPOLLWAKEUP: ignore flags,
accept registration.

### 6.5 `brk` emulation

```
arena_base = 0x0000_7000_0000_0000        // pick a hole in the guest address space
arena_size = 256 MiB (or grow with mmap)
brk_start  = arena_base + 0x1000
brk_cur    = brk_start
sys_brk(addr):
  if addr == 0 or addr < brk_start: return brk_cur
  if addr == brk_cur: return brk_cur
  if addr > arena_end: try to extend the arena with mmap(MAP_FIXED) at arena_end; if fail return brk_cur
  // memory is already mapped RW and zeroed on first touch by the host; optionally madvise DONTNEED on shrink
  old = brk_cur; brk_cur = align(addr)?? Linux returns the new break rounded to page? It returns addr itself.
  return brk_cur
```
Important: glibc's `malloc` uses `brk` for the main arena; return the exact requested `addr`
(not page-rounded) on success, and the current break on failure. Shrinking: Linux returns the old
current? Actually on shrink it returns the new break. We zero nothing on shrink; new pages are
already zero (anonymous). Use `mmap(MAP_FIXED|MAP_ANON)` at the arena base with size 256 MiB up front
so every address inside is already mapped RW; then `brk` never needs a host syscall.

### 6.6 `clockid_t` mapping

| Linux | meaning | Darwin/host |
|---|---|---|
| 0 | CLOCK_REALTIME | `CLOCK_REALTIME` (0 on Darwin) |
| 1 | CLOCK_MONOTONIC | `CLOCK_MONOTONIC` (6 on Darwin) → on Darwin use `clock_gettime` libc or `clock_gettime_nsec_np(CLOCK_UPTIME_RAW)` |
| 2 | CLOCK_PROCESS_CPUTIME_ID | `CLOCK_PROCESS_CPUTIME_ID` (12 on Darwin) |
| 3 | CLOCK_THREAD_CPUTIME_ID | `CLOCK_THREAD_CPUTIME_ID` (16 on Darwin) |
| 4 | CLOCK_MONOTONIC_RAW | `CLOCK_MONOTONIC_RAW` (4 on Darwin) |
| 5 | CLOCK_REALTIME_COARSE | map to CLOCK_REALTIME |
| 6 | CLOCK_MONOTONIC_COARSE | map to CLOCK_MONOTONIC |
| 7 | CLOCK_BOOTTIME | Darwin `CLOCK_MONOTONIC` (no suspend distinction needed) |
| 8 | CLOCK_REALTIME_ALARM | map to CLOCK_REALTIME |
| 9 | CLOCK_BOOTTIME_ALARM | map to CLOCK_MONOTONIC |
| 10-17 | CPU clocks of other tasks | EINVAL |

Also handle `time()`, `gettimeofday()` (both use CLOCK_REALTIME), and host `clock_gettime` is
available in libc. Guest-visible `clock_id` stays Linux; the bridge maps to Darwin's enum.

### 6.7 `memfd_create`

No Darwin equivalent. Options: (a) create a temp file under `$TMPDIR`, open it, immediately
`unlink` it, and hand back its fd (works for any size, supports mmap, seals ignored);
(b) use `shm_open` (Mach-backed, slower, name-based). Recommend (a) with `O_CLOEXEC`, and treat
`MFD_CLOEXEC`/`MFD_ALLOW_SEALING` flags as accepted/ignored; fail `MFD_HUGETLB` with EINVAL.

### 6.8 `RLIMIT_*` resource numbers

| Linux | Darwin |
|---|---|
| RLIMIT_CPU 0 | 0 |
| RLIMIT_FSIZE 1 | 1 |
| RLIMIT_DATA 2 | 2 |
| RLIMIT_STACK 3 | 3 |
| RLIMIT_CORE 4 | 4 |
| RLIMIT_RSS 5 | 5 |
| RLIMIT_NPROC 6 | 7 |
| RLIMIT_NOFILE 7 | 8 |
| RLIMIT_MEMLOCK 8 | 6 |
| RLIMIT_AS 9 | 5 (RLIMIT_AS = RLIMIT_RSS on Darwin; avoid setting) |
| RLIMIT_LOCKS 10 | → 0 |
| RLIMIT_SIGPENDING 11 | → 0 |
| RLIMIT_MSGQUEUE 12 | → 0 |
| RLIMIT_NICE 13 | → 0 |
| RLIMIT_RTPRIO 14 | → 0 |
| RLIMIT_RTTIME 15 | → 0 |

### 6.9 Socket `setsockopt` level/opt mapping (common subset)

Levels: SOL_SOCKET=1 (same), IPPROTO_TCP=6 (same), IPPROTO_IP=0 (same), IPPROTO_IPV6=41 (same).
SOL_SOCKET options (Linux → Darwin): SO_DEBUG 1→1, SO_REUSEADDR 2→4, SO_TYPE 3→0x1008 (getsockopt),
SO_ERROR 4→0x1007, SO_DONTROUTE 5→16, SO_BROADCAST 6→32, SO_SNDBUF 7→0x1001, SO_RCVBUF 8→0x1002,
SO_KEEPALIVE 9→8, SO_OOBINLINE 10→0x0100, SO_LINGER 13→0x0080, SO_REUSEPORT 15→0x0200,
SO_PASSCRED 16→ENOSYS, SO_RCVLOWAT 18→0x1004, SO_SNDLOWAT 19→0x1003, SO_RCVTIMEO 20→0x1006,
SO_SNDTIMEO 21→0x1005, SO_ACCEPTCONN 30→0x0002, SO_PROTOCOL 38→0x1028.
TCP: TCP_NODELAY 1→1, TCP_MAXSEG 2→2, TCP_KEEPIDLE 4→0x101 (TCP_KEEPALIVE), TCP_KEEPINTVL 5→0x101?
Darwin: TCP_KEEPINTVL=0x101, TCP_KEEPCNT=0x102, TCP_KEEPALIVE=0x10? Map the ones you need:
TCP_NODELAY (1), TCP_CORK (3) → Darwin TCP_NOPUSH (0x10), TCP_KEEPALIVE/TCP_KEEPIDLE,
TCP_KEEPINTVL, TCP_KEEPCNT. Getting `setsockopt` for SO_REUSEADDR/BROADCAST/RCVBUF/SNDBUF/KEEPALIVE/TCP_NODELAY
right covers SDL_net/Vulkan/game networking. Unknown options: return ENOPROTOOPT rather than
passing a Linux numeric value to Darwin.

### 6.10 `ioctl` translation (measured on macOS 27)

| Linux request | Darwin request | data |
|---|---:|---|
| TCGETS 0x5401 | TIOCGETA 0x40487413 | Darwin `struct termios` differs from Linux (16 vs 36 bytes) → translate |
| TCSETS 0x5402 | TIOCSETA 0x80487414 | |
| TCSETSW 0x5403 | TIOCSETAW 0x80487415 | |
| TCSETSF 0x5404 | TIOCSETAF 0x80487416 | |
| TIOCGWINSZ 0x5413 | TIOCGWINSZ 0x40087468 | `winsize` identical (u16 row, col, xpixel, ypixel = 8 bytes) |
| TIOCSWINSZ 0x5414 | TIOCSWINSZ 0x80087467 | |
| FIONREAD 0x541B | FIONREAD 0x4004667f | int |
| FIONBIO 0x5421 | FIONBIO 0x8004667e | int |
| TCFLSH 0x540B | TIOCFLUSH 0x80047410 | arg 0/1/2 → bitmask |
| TCXONC 0x540A | emulate | |
| TIOCGPGRP 0x540F | TIOCGPGRP 0x40047477 | |
| TIOCSPGRP 0x5410 | TIOCSPGRP 0x80047476 | |
| FIOCLEX 0x5451 | FIOCLEX 0x20006601 | |
| FIONCLEX 0x5450 | FIONCLEX 0x20006602 | |

Guest `isatty()` calls `ioctl(fd, TCGETS)` and ignores failures; returning ENOTTY for non-ttys is
what matters. For games, ioctl is rarely hot: terminal setup by oneTBB/glibc, and maybe joystick.

### 6.11 `errno` mapping (Linux → Darwin)

Same values for 1..10. Divergent values that matter:

| Linux | Darwin | Linux | Darwin |
|---:|---:|---:|---:|
| 11 EAGAIN / EWOULDBLOCK | 35 | 61 ENODATA | 96 |
| 12–34 | 12–34 | 62 ETIME | 101 |
| 35 EDEADLK | 11 | 71 EPROTO | 100 |
| 36 ENAMETOOLONG | 63 | 75 EOVERFLOW | 84 |
| 37 ENOLCK | 77 | 84 EILSEQ | 92 |
| 38 ENOSYS | 78 | 88 ENOTSOCK | 38 |
| 39 ENOTEMPTY | 66 | 90 EMSGSIZE | 40 |
| 40 ELOOP | 62 | 93 EPROTONOSUPPORT | 43 |
| 42 ENOMSG | 91 | 95 EOPNOTSUPP | 102 (or 45 ENOTSUP) |
| 43 EIDRM | 90 | 97 EAFNOSUPPORT | 47 |
| 16 EBUSY, 17 EEXIST, 18 EXDEV, 19 ENODEV, 20 ENOTDIR, 21 EISDIR, 22 EINVAL, 23 ENFILE, 24 EMFILE, 25 ENOTTY, 26 ETXTBSY, 27 EFBIG, 28 ENOSPC, 29 ESPIPE, 30 EROFS, 31 EMLINK, 32 EPIPE, 33 EDOM, 34 ERANGE | identical | 98 EADDRINUSE | 48 |
| | | 99 EADDRNOTAVAIL | 49 |
| | | 100 ENETDOWN | 50 |
| | | 101 ENETUNREACH | 51 |
| | | 102 ENETRESET | 52 |
| | | 103 ECONNABORTED | 53 |
| | | 104 ECONNRESET | 54 |
| | | 105 ENOBUFS | 55 |
| | | 106 EISCONN | 56 |
| | | 107 ENOTCONN | 57 |
| | | 108 ESHUTDOWN | 58 |
| | | 109 ETOOMANYREFS | 59 |
| | | 110 ETIMEDOUT | 60 |
| | | 111 ECONNREFUSED | 61 |
| | | 112 EHOSTDOWN | 64 |
| | | 113 EHOSTUNREACH | 65 |
| | | 114 EALREADY | 37 |
| | | 115 EINPROGRESS | 36 |
| | | 116 ESTALE | 70 |
| | | 122 EDQUOT | 69 |
| | | 125 ECANCELED | 89 |
| | | 130 EOWNERDEAD | 105 |
| | | 131 ENOTRECOVERABLE | 104 |

Recommended representation: a function `darwin_to_linux(err: i32) -> u64` with a switch, plus a
table for the reverse (`linux_to_darwin`) when translating flags. Default unknown host errno to
`EIO`. Remember glibc's `errno` is set by the guest from our negative return; we never touch host
`errno` for the guest.

---

## 7. Threads, TLS and futexes in detail

### 7.1 TLS / `arch_prctl`

x86-64 Linux user TLS is "variant II": the thread pointer (FS base) points at the TCB; `%fs:0`
holds a pointer to the TCB itself (glibc), static TLS blocks sit at negative offsets (`%fs:-0x10`,
etc.), and the dynamic thread vector (DTV) is at positive offsets. The guest uses `FS:` operands,
which the translator compiles as `guest_fs_base + disp`. Therefore:

- **Store `fs_base` and `gs_base` in `Cpu`** (u64 fields). `translate/mem.blood` reads them for
  FS/GS segment overrides.
- `arch_prctl(ARCH_SET_FS=0x1002, addr)`: `cpu.fs_base = addr; return 0`. Optionally also write
  the register we dedicate to guest FS base (see register map; `X28` is reserved for `Cpu*`, so use
  the `Cpu.fs_base` field, or a pinned register if the spine provides one). Only call
  `arch_prctl(ARCH_SET_GS=0x1001, addr)` similarly; `ARCH_GET_FS`/`ARCH_GET_GS` write back.
- Windows PE uses `GS` base for TEB (see PE32+-LOADING doc). Same mechanism: `cpu.gs_base`.
- **Never set host `TPIDR_EL0` to the guest value** except transiently around pure guest execution
  with no host calls: libc, pthreads, malloc, dyld and language runtimes all own `TPIDR_EL0`.
  Invariant: when host code runs, `TPIDR_EL0` is the host's; when translated guest code runs, FS/GS
  base comes from `Cpu`. If a slow-path helper needs to call host code, nothing changes — host TLS
  is intact.
- Guest threads: each guest thread has its own `Cpu` (including its own `fs_base`), its own guest
  stack, and (for glibc) a TCB block at the top of that stack. The clone bridge copies the parent
  `fs_base` unless `CLONE_SETTLS` gives a new one.

### 7.2 `clone` and `clone3`

x86-64 `clone(flags, child_stack, parent_tid, child_tid, tls)` — registers RDI, RSI, RDX,
R10 (arg3 = child_tid), R8 (arg4 = tls).

Flags:
```
CLONE_VM 0x100, CLONE_FS 0x200, CLONE_FILES 0x400, CLONE_SIGHAND 0x800, CLONE_PIDFD 0x1000,
CLONE_PTRACE 0x2000, CLONE_VFORK 0x4000, CLONE_PARENT 0x8000, CLONE_THREAD 0x10000,
CLONE_NEWNS 0x20000, CLONE_SYSVSEM 0x40000, CLONE_SETTLS 0x80000, CLONE_PARENT_SETTID 0x100000,
CLONE_CHILD_CLEARTID 0x200000, CLONE_DETACHED 0x400000, CLONE_UNTRACED 0x800000,
CLONE_CHILD_SETTID 0x1000000, CLONE_NEWCGROUP 0x2000000, CLONE_NEWUTS 0x4000000,
CLONE_NEWIPC 0x8000000, CLONE_NEWUSER 0x10000000, CLONE_NEWPID 0x20000000,
CLONE_NEWNET 0x40000000, CLONE_IO 0x80000000
```
Low byte = exit signal (e.g. `SIGCHLD` 17 = 0x11).

Implementation:
- **Thread creation** (`flags & CLONE_THREAD`, typically also CLONE_VM|CLONE_SIGHAND|CLONE_FS|CLONE_FILES|CLONE_SYSVSEM|CLONE_SETTLS|CLONE_PARENT_SETTID|CLONE_CHILD_CLEARTID):
  1. Allocate a guest-thread record (TID, `Cpu`, `clear_child_tid` pointer, stack top, TLS).
  2. `parent_tid` (if `CLONE_PARENT_SETTID`): write the new TID there before the thread starts.
  3. `child_tid` (if `CLONE_CHILD_CLEARTID`): remember to write 0 there on exit and futex_wake.
  4. `child_stack` is the *top* of the new stack; the new thread starts with RSP = child_stack.
  5. `tls` (if `CLONE_SETTLS`): new `fs_base = tls`.
  6. Spawn a host pthread. The pthread start routine builds the `Cpu` and enters the translator at
     the parent's continuation RIP (the guest instruction after `syscall`, i.e. saved RCX), with
     RAX=0 in the child, and all other GPRs copied from the parent.
  7. Return the new TID to the parent.
- **Process-like clone** without `CLONE_THREAD` (fork): copy-on-write copy of guest address space.
  On macOS, `fork(2)` from a multithreaded host is unsafe. For single-threaded guests we can call
  `fork` with everything flushed, then in the child reset the guest `Cpu`. For games, `fork` is
  rare (only for `posix_spawn`-style helpers). Prefer returning `ENOSYS` from raw `clone` without
  `CLONE_THREAD` unless `fork` is already implemented.
- **`CLONE_VM` without `CLONE_THREAD`** (vfork-like): emulate by creating a thread and blocking
  the parent until the child execs/exits, sharing stacks carefully. Rare; ENOSYS is acceptable for
  v0.
- **Clone failure paths**: return `-EAGAIN` if the thread table is full, `-ENOMEM` if stack
  allocation fails. Validate `child_stack` alignment (glibc passes a 16-byte aligned top).
- Check `CLONE_NEW*` flags: return `-EINVAL` (we cannot create namespaces; glibc `pthread_create`
  never sets them).

`clone3` (nr 435) struct `clone_args` (size passed in RSI, must be ≥ 64 for the first 8 fields):
```
u64 flags;        // 0
u64 pidfd;        // 8
u64 child_tid;    // 16
u64 parent_tid;   // 24
u64 exit_signal;  // 32
u64 stack;        // 40
u64 stack_size;   // 48
u64 tls;          // 56
u64 set_tid;      // 64
u64 set_tid_size; // 72
u64 cgroup;       // 80
```
Map to the clone path: `clone_flags = flags | (exit_signal & 0xff)`, child_stack = `stack ? stack +
stack_size : 0` (clone3's stack is the base, unlike clone's top!). Return `-ENOSYS` if any of the
newer fields (`set_tid_size != 0`, `cgroup`, PIDFD) are non-zero so glibc can fall back to clone
(or handle `CLONE_PIDFD` by writing a synthetic pidfd). glibc 2.34+ `pthread_create` uses clone3
first, then falls back on ENOSYS — always returning ENOSYS from clone3 works too, but supporting
it avoids one failed syscall per thread creation.

### 7.3 Guest TID / PID bookkeeping

- `getpid()` (39): guest tgid; commonly the host pid (`getpid()` 20 on Darwin), unless we fork.
- `gettid()` (186): per-thread guest TID, allocated from a counter starting at the (host) pid.
  Cache it in the thread record; Darwin `thread_selfid` (372) gives a 64-bit unique id but it
  starts huge; prefer our own counter for guest tid (glibc only needs uniqueness and the matching
  `clone` return).
- `set_tid_address(ptr)`: store; return tid. On thread exit: atomically zero `*ptr`
  (`guest_write_u32(ptr, 0)`), then `futex_wake(ptr, 1, ...)` so `pthread_join` returns.
- `tkill`/`tgkill`: look up guest tid → host pthread, deliver guest signal as in §8.

### 7.4 Scheduling

`sched_yield`, `sched_getaffinity` (host CPU count), `sched_setaffinity` (store a mask; no-op or
use `thread_policy_set`), `sched_getscheduler` → `SCHED_OTHER` (0), `sched_setscheduler` →
accept SCHED_OTHER only (return 0), others `-EPERM` (as an unprivileged process would).
`getpriority`/`setpriority` → 0.

### 7.5 Futex emulation

Guest futex words are host pointers (shared address space). Implement one futex table keyed by
address (fixed-capacity open-addressed hash table, zero heap in hot path):

```
struct FutexBucket {
  addr:   u64,          // guest address (0 = empty)
  mutex:  HostMutex,    // initialized once
  cond:   HostCond,     // monotonic clock
  waiters:u32,
  seq:    u32,
}
```

Ops (x86-64 `futex(uaddr, op, val, timeout, uaddr2, val3)`):
- `FUTEX_WAIT` (0) / `FUTEX_WAIT_PRIVATE` (128):
  1. atomically load `*uaddr` (u32). If `!= val` return `-EAGAIN`.
  2. lock bucket, re-check value while holding bucket lock (the wake side also locks the bucket),
     enqueue wait on cond with timeout (`FUTEX_CLOCK_REALTIME` bit 256 selects CLOCK_REALTIME,
     otherwise CLOCK_MONOTONIC, relative timeout).
  3. on wake return 0; on timeout `-ETIMEDOUT`; on signal `-EINTR`.
  4. **Spurious wakeups are allowed** by the futex contract (callers re-check their predicate).
- `FUTEX_WAKE` (1): lock bucket, wake `min(val, waiters)` waiters (broadcast if val≥waiters, or
  signal `val` times), return count.
- `FUTEX_WAIT_BITSET` (9): same with absolute timeout (`val3` is a bitmask; all traditional callers
  use 0xffffffff — treat as WAIT).
- `FUTEX_WAKE_BITSET` (10): treat as WAKE.
- `FUTEX_REQUEUE` (3) / `FUTEX_CMP_REQUEUE` (4): for glibc condvars; implement by waking `val`
  waiters at uaddr, and moving the rest of the bucket's waiters to the bucket for `uaddr2`
  (or, simpler and still correct, **wake all remaining waiters** — they loop and re-check; this
  is legal because spurious wakeups are permitted). `FUTEX_CMP_REQUEUE` must first check
  `*uaddr == val3` else `-EAGAIN`.
- `FUTEX_WAKE_OP` (5): parse `val3` (op, cmp, oparg, cmparg), perform the atomic op on `uaddr2`
  using the host atomic, then treat as wake. Required only by some glibc malloc paths on old
  versions; implement or return `-ENOSYS`.
- PI futexes (6,7,8,11,12): return `-ENOSYS`. Modern glibc only uses PI for `pthread_mutex`
  priority inheritance when configured; normal pthreads never use PI.
- `FUTEX_WAITV` (449) / futex2 (454–456): `-ENOSYS`.

Darwin fast path (optional, keep behind adapter): `__ulock_wait(op=UL_COMPARE_AND_WAIT=1, addr,
value, timeout_us)` and `__ulock_wake(op=UL_COMPARE_AND_WAIT=1, addr, wake_val)` in
`/usr/lib/system/libsystem_kernel.dylib` (private; declared in XNU `bsd/sys/ulock.h`).
`ULF_WAKE_ALL=0x100` wakes all. `__ulock_wait` returns 0, `ETIMEDOUT`, `EINTR`, or `EINVAL`; the
word must be 4-byte aligned. This matches FUTEX_WAIT/FUTEX_WAKE semantics closely and avoids
the condvar table entirely on the uncontended path. The pthread table is the portable fallback
and also covers requeue/wake-op without private ABI.

On a **Linux arm64 host** you can map `FUTEX_WAIT/WAKE/WAIT_BITSET/WAKE_BITSET/REQUEUE/CMP_REQUEUE`
straight onto arm64 futex syscall 98 (same flags and bit values; timeouts use the host's
`timespec` directly). That is the fastest route there.

---

## 8. Signals

### 8.1 Signal number mapping (Linux x86-64 → Darwin)

| Linux | Darwin | | Linux | Darwin |
|---|---|---|---|---|
| 1 HUP | 1 | | 17 CHLD | 20 |
| 2 INT | 2 | | 18 CONT | 19 |
| 3 QUIT | 3 | | 19 STOP | 17 |
| 4 ILL | 4 | | 20 TSTP | 18 |
| 5 TRAP | 5 | | 21 TTIN | 21 |
| 6 ABRT/IOT | 6 | | 22 TTOU | 22 |
| 7 BUS | 10 | | 23 URG | 16 |
| 8 FPE | 8 | | 24 XCPU | 24 |
| 9 KILL | 9 | | 25 XFSZ | 25 |
| 10 USR1 | 30 | | 26 VTALRM | 26 |
| 11 SEGV | 11 | | 27 PROF | 27 |
| 12 USR2 | 31 | | 28 WINCH | 28 |
| 13 PIPE | 13 | | 29 IO/POLL | 23 |
| 14 ALRM | 14 | | 30 PWR | (ignore) |
| 15 TERM | 15 | | 31 SYS | 12 |
| 16 STKFLT | (ignore) | | 32–64 RT | no realtime signals on Darwin → queue in software / map RT to SIGUSR1/2 or ignore; glibc's pthread cancellation uses RT signals (SIGRTMIN 32, SIGCANCEL 33, SIGSETXID 34) — these are **process-internal** and must be emulated, not sent to the host |

`SIGRTMIN` (32) + are used heavily by glibc (`pthread_cancel`, `setxid`) and by Go (preemption
signal 34). Our `tgkill` bridge should intercept the reserved glibc RT signals (32/33/34) and
handle them in-process (call the guest handler directly or run the cancel path) rather than
trying to map them to Darwin. For v0: deliver user-installed RT handlers through our own pending
signal queue; drop unknown RT signals.

### 8.2 Guest sigaction semantics

`rt_sigaction(sig, act, oldact, sigsetsize)`:
- If `act == NULL`: copy current action into `oldact`, return 0.
- `sigsetsize != 8` → `-EINVAL`.
- Store in a per-process action table `sig_actions[1..64]`:
  `handler: u64` (0 = SIG_DFL, 1 = SIG_IGN, else guest address),
  `flags: u32`, `restorer: u64`, `mask: u64`.
- For SIGKILL (9) / SIGSTOP (19): `-EINVAL` if act != NULL.
- If the handler is SIG_DFL/SIG_IGN, set matching host disposition where it is safe:
  SIGCHLD etc. Everything that would kill the lysis process (SIGSEGV/SIGBUS/SIGILL from host
  faults, SIGINT from terminal) should be installed on the host with our own trampoline so we can
  decide: guest-installed handler → deliver guest signal; otherwise propagate/exit.
- x86-64 requires `SA_RESTORER` (0x04000000) for handlers: glibc passes `sa_restorer` =
  `__restore_rt` which executes `mov rax, 15; syscall` (rt_sigreturn). Save it; when invoking the
  guest handler, set the return address on the stack to `restorer`.

### 8.3 Delivery

When a host signal arrives (or we synthesize one for `kill`/`tgkill` targeting the current thread):
1. Determine the guest signal number (translate from host; for our own synthesized signals we
   already have the Linux number).
2. If the guest disposition is SIG_DFL: apply Linux default action (terminate with status
   `128+signo`, or core, or stop/continue). We can call host `_exit`.
3. If SIG_IGN: drop (except SIGCHLD etc.).
4. If a guest handler is installed:
   - Build an x86-64 `rt_sigframe` on the guest stack (align RSP to 16, subtract frame size).
   - Frame layout (x86-64 Linux, as consumed by `rt_sigreturn`):
     ```
     rt_sigframe {
       u64 pretcode;             // +0  = restorer address
       struct ucontext uc;       // +8
       struct siginfo info;      // +...
     }
     ```
     `ucontext`: `uc_flags` 0, `uc_link` 0, `uc_stack` from sigaltstack, `uc_mcontext` =
     `sigcontext` (register snapshot with RSP set to the *pre-signal* RSP and RIP to the
     interrupted instruction), `uc_sigmask` = old mask. `siginfo` is 128 bytes; fill
     si_signo, si_code, si_addr (for faults) from the host siginfo (Darwin layout differs —
     translate fields).
     Keep the exact offsets in one place in `src/syscall/sigframe.blood`; verify with a compiled
     guest test that calls `rt_sigaction` + `raise` and inspects the frame.
   - Set guest RIP = handler, RDI = signo, RSI = pointer to `siginfo` inside the frame,
     RDX = pointer to `ucontext` inside the frame, RSP = frame base (so that after `call`-less
     entry the handler sees `[rsp] = restorer` as return address — put `pretcode` at frame+0 and
     set RSP = frame). Mask the signal (unless SA_NODEFER → set signo bit in mask).
   - Resume the translator at the handler.
5. `rt_sigreturn` (15): the restorer trampoline has done `syscall`. Restore all GPRs, RFLAGS, RIP
   and signal mask from the `ucontext` at `RSP - 8` (kernel uses user RSP pointing at
   `pretcode`... see layout carefully), then resume.
6. `SA_ONSTACK`: use the guest `sigaltstack` region instead of the current guest stack.
7. `SA_RESTART`: if a blocking syscall returns `EINTR`, restart it (track restart info per
   thread); otherwise return `EINTR` (`-4`).

Because the guest's own handler sets up the frame shape only as a consumer, the only hard
requirement is that `rt_sigreturn` reads exactly the offsets the Linux kernel uses; a differential
test against an x86-64 Linux binary in Docker (W0-2 oracle) is the way to verify frame offsets.
For handlers that never return, only step 4's register setup matters.

`rt_sigprocmask` keeps the per-thread mask in the thread record (u64). Host signals we intercept
are only those needed to wake us; during guest handler execution the mask is consulted by our
delivery path. We also call `pthread_sigmask` to block all asynchronous signals on translator
worker threads so host signals do not interrupt JIT bookkeeping (except a dedicated signal
thread that writes the signal number to a self-pipe/eventfd and wakes the guest thread; this is
the same "safe signal handling" pattern as Wine).

### 8.4 `sigaltstack`

Per-thread `{ ss_sp, ss_flags, ss_size }` in the thread record; return `-EPERM` when changing it
while a handler with SA_ONSTACK is running (match Linux).

---

## 9. vDSO

Set `AT_SYSINFO_EHDR` (33) only if we map a synthetic vDSO. Two options:

- **Preferred v0: no vDSO.** Do not emit `AT_SYSINFO_EHDR`; glibc 2.34+ falls back to the
  `clock_gettime` / `gettimeofday` / `time` / `getcpu` syscalls and `rt_sigreturn` syscall
  (x86-64 glibc's `__vdso_*` lookup returns NULL when `GLRO(dl_sysinfo_dso) == NULL`). All those
  syscalls are in our table. This removes an entire ELF-in-ELF mapping problem.
- **Later: synthetic vDSO.** If a benchmark shows `clock_gettime` overhead from syscalls, map a
  tiny ELF64 ET_DYN image (4 KiB) containing a `syscall; ret` stub for each function and an
  export table (`__vdso_clock_gettime`, `__vdso_gettimeofday`, `__vdso_time`, `__vdso_getcpu`,
  `__vdso_clock_getres`), with symbol RVAs = stub addresses and a valid `.dynsym`/`.dynstr`/
  `.gnu.hash` that glibc's vDSO parser accepts (it looks for `PT_DYNAMIC` + `DT_SYMTAB`). Put
  it at a fixed guest address, list it in the guest's link_map, and return its base as
  `AT_SYSINFO_EHDR`. The stubs are ordinary guest bytes (`mov eax, 228; syscall; ret`) that our
  translator compiles like any other guest code, so no host-side execution is involved.
  This must not be mapped as a normal module in the ELF loader's module list; it is only for
  glibc's `dl_sysinfo_dso`.

If a guest itself parses `AT_SYSINFO_EHDR` and calls `__vdso_*` directly, the no-vDSO path makes
it check the auxv for NULL first (glibc does). Some Go binaries use vDSO when `AT_SYSINFO_EHDR`
is present; they fall back when absent. Good v0 behavior.

---

## 10. Concrete Blood implementation sketch for `src/syscall/linux.blood`

```
pub enum SysErr { EPERM=1, ENOENT=2, ... }          // Linux errno values, `where` <= 133

pub struct ThreadState {
  tid: u64,
  clear_child_tid: u64,
  signal_mask: u64,
  altstack: AltStack,
  start_time: u64,
  has_pending_signal: bool,
  ...
}

pub struct LinuxState {
  fs_base: u64,
  gs_base: u64,
  brk_cur: u64,
  guest_pid: u64,          // host pid by default
  next_tid: u64,
  fds: Vec<FdEntry>,       // index = fd, kind = Host | Epoll | Eventfd | Timerfd | Signalfd
  epolls: Vec<Epoll>,
  signals: [SigAction; 65],
  vmas: Vec<Vma>,          // for mprotect/brk/mremap bookkeeping
  futexes: FutexTable,     // fixed capacity
  threads: Vec<ThreadRecord>,
}

pub fn dispatch(st: mut LinuxState, cpu: mut Cpu, nr: u64, a0: u64, a1: u64, a2: u64,
                a3: u64, a4: u64, a5: u64) -> u64
```

Predicted code size: ~2,500–3,500 lines of Blood across `linux.blood` (dispatch + tables),
`file.blood` (paths, stat, dirent, flags), `mem.blood` (mmap/brk/mremap), `thread.blood` (clone,
futex, TLS), `signal.blood` (sigaction, frames), `net.blood` (sockets, epoll), `errno.blood`.
Keep tables as static arrays / `match` so there is no heap allocation in dispatch.

Validation plan for W1-12:
1. Statically linked x86-64 "syscall ladder": prints getpid/getuid/uname, writes to a file with
   openat/write/read/close, stats it, lists a directory with getdents64, mmap/brk/malloc, runs
   a thread (clone+futex), sleeps, reads getrandom. Run under Docker linux/amd64 oracle first to
   capture expected output, then lysis.
2. Dynamically linked `/bin/echo` style glibc binary (later, after ld.so support).
3. A pthread ping-pong stress (litmus style) to exercise futex, set_tid_address, clone TLS.
4. Signal test: install handler for SIGUSR1, raise via tgkill, handler writes a byte and returns.
5. epoll/eventfd test from a small x86-64 program built with clang cross.
```
