# lysis — host portability audit (Linux arm64, Windows arm64)

Scope: lysis runs x86-64 Linux ELF and Windows PE32+ guests on an ARM64 host. This audit covers
the **host** side — the lysis binary itself running on Linux arm64 or Windows arm64 — not the
guest ISA. It records what already works or is host-neutral, what is macOS-specific and why, and
the prioritized changes needed for each host.

Audit host: macOS 27.2.1 arm64 (Apple M4 Pro), Blood 0.0.23 (`blood --version` → `blood 0.0.23
(#d1b78d0b, store vintage #ce5d0f30)`), Apple clang 21.0.0, zig 0.17.1 (used only for
cross-header C syntax checks). No Linux arm64 or Windows arm64 hardware was available; every
"verified" claim below names the command that produced it.

## Verdict

| Host | Blood IR (`--emit ir`) | C shims compile | Blood host calls | Status |
|---|---|---|---|---|
| macOS arm64 | yes | yes | yes | verified on this device |
| Linux arm64 | yes (88 shards) | `host_platform.c`: no as written (`mcontext_t` feature macro); `dyn_glue.c`: no (5 errors); `win_mem.c`: yes; `gfx_metal.c`: yes (runtime dlopen fails) | macOS-only calls remain in the syscall bridge, inline syscall fast path, mmap constants, and graphics/windowing | not yet buildable or runnable; P0/P1 list below |
| Windows arm64 | yes (91 shards) | none of the four compile (POSIX headers) | POSIX externs, `MetalGfx`, `WinMem` POSIX glue | not yet buildable or runnable; needs a Windows host backend |

The Blood compiler already accepts both targets: `blood build --target foo` lists `linux-arm64`
and `windows-arm64` among the supported triples, and `blood build --target linux-arm64 --emit ir`
/ `--target windows-arm64 --emit ir` succeed (88 / 91 shards). The blockers are the host C shims
and the macOS-specific Blood host calls, not the Blood target itself.

Cross-target `blood build` from this macOS device fails before reaching lysis code because clang
has no Linux/Windows sysroot:

```
$ blood build --target linux-arm64 -o /tmp/lysis-linux-arm64
error: native link failed for lysis.main -> /tmp/lysis-linux-arm64
src/ffi/host_platform.c: clang exited 1
src/ffi/host_platform.c:8:10: fatal error: 'signal.h' file not found
$ blood build --target windows-arm64 -o /tmp/lysis-windows-arm64
error: native link failed for lysis.main -> /tmp/lysis-windows-arm64.exe
src/ffi/host_platform.c:8:10: fatal error: 'signal.h' file not found
```

That is an environment limitation (no cross sysroot), not a lysis bug. The C syntax checks below
use zig's bundled glibc/MinGW headers to find the real compile errors behind it.

## What is already host-neutral

These parts are pure Blood or already go through the `lysis_host_*` abstraction and do not care
which ARM64 OS is underneath:

- **Guest ISA, decoder, translator, emitter, IR, optimizer** (`src/isa/`, `src/ir/`,
  `src/decode/`, `src/translate/`, `src/emit/`, `src/opt/`): x86-64 → ARM64 lowering with no host
  OS calls, except the macOS-only inline syscall fast path in `src/translate/syscall.blood` (see
  below). The other host touch points are `lysis.ffi.Libc` for code-buffer/JIT helpers, which
  already route through `lysis_host_jit_*` in `src/runtime/jitmem.blood`.
- **Runtime CPU state, code cache, run loop** (`src/runtime/cpu.blood`, `src/runtime/cache.blood`,
  `src/runtime/exec.blood`): CPU state, block cache, and dispatch are host-neutral. Host
  interaction is `lysis_host_jit_alloc`, `lysis_host_jit_copy`, `lysis_host_jit_patch_u32`,
  `lysis_host_icache_flush`, `lysis_host_thread_count`, and the `@indirect` JIT call. (The
  Windows `lysis_host_thread_count` stub is a correctness gap — see below.)
- **Guest ELF64 loader logic** (`src/loader/elf.blood`): ELF header/phdr parsing, relocations
  (`DT_RELA`, `DT_RELR`), TLS setup, initial stack construction, and dynamic-import thunking are
  host-neutral. Host-specific pieces are `HOST_PAGE`, `map_segments`'s raw `mmap` flags,
  `map_exec_bias`/`pick_pie_base` address assumptions, and the `lysis_dyn_*` glue.
- **Guest PE32+ loader logic** (`src/loader/pe.blood`): PE parsing, section mapping, import
  binding, TLS, and relocation are host-neutral. It uses `lysis.runtime.map_hint` /
  `alloc_data` (host abstraction) and `std.sys.Fs.read`; no direct POSIX calls were found.
- **Win32/NT/CRT API emulation** (`src/win32/*.blood`): the exported API surface, state machine,
  registry, heap, TLS, SEH bookkeeping, and DXVK/VKD3D extra exports are Blood code. Host access
  goes through `WinMem` (`src/ffi/win_mem.c`), `HostMem`, `Libc.write`, and `MetalGfx` — those
  host layers are the macOS/POSIX part.
- **Guest graphics API routing** (`src/gfx/d3d11.blood`, `d3d12.blood`, `d3d9.blood`,
  `dxgi.blood`, `routing.blood`): the module routing table and COM proxy logic are host-neutral
  (the `NATIVE` `.dylib` table in `routing.blood` is the exception); the host backend
  (`src/gfx/metal.blood`, `src/gfx/vulkan.blood`, `src/ffi/gfx_metal.c`) is macOS-specific.
- **CLI entry** (`src/main.blood`): uses `std.os.args`, `std.sys.Fs`, `std.sys.Stdio`,
  `std.sys.Clock`, `std.os.exit`; `lysis_host_read_file` has a `std.sys.Fs.read` fallback when
  the fast path returns -1 (the Windows branch returns -1, so the fallback is the Windows path).
- **Host abstraction API** (`src/ffi/libc.blood` `lysis_host_*`): the intended portability seam.
  `host_platform.c` already has `_WIN32` / `__APPLE__` / `#else` branches for JIT allocation,
  anonymous mapping, W^X toggles, icache flush, random, CPU feature queries, thread count, crash
  handler, and file read. The gaps are inside those branches and in the Blood callers that
  bypass them.
- **ARMv8.0-A baseline machinery** (`src/ffi/arm64_baseline.h`, `tools/build_baseline.sh`,
  `tools/check_armv8_baseline.sh`): the `LYSIS_ARM64_BASELINE` target attribute is applied to
  the C shims on any `__aarch64__` host; the JIT atomics are gated on `lysis_host_has_lse` with
  an LL/SC fallback. (Verification on Linux/Windows compilers is still open — see P2.)

## What is macOS-specific and why

### Host C shims

- **`src/ffi/host_platform.c`** (680 lines) — the host abstraction, with macOS as the reference:
  - `#define _DARWIN_C_SOURCE 1` / `#define _XOPEN_SOURCE 700` (lines 5–6) and unconditional
    `#include <ucontext.h>` (line 9). On Linux, `_XOPEN_SOURCE 700` suppresses `_DEFAULT_SOURCE`,
    so glibc's `mcontext_t` exposes `__regs`/`__sp`/`__pc` instead of `regs`/`sp`/`pc`; the Linux
    branch at lines 312–318 uses `regs`/`sp`/`pc` and fails to compile. On Windows, `ucontext.h`
    does not exist at all.
  - `lysis_host_jit_alloc` (line 74): macOS uses `mmap(MAP_JIT, RWX)`; Linux uses anonymous RWX
    `mmap` with an RW-only fallback that never becomes executable; Windows uses
    `VirtualAlloc(PAGE_EXECUTE_READWRITE)`.
  - `lysis_host_anon_map` (line 100): POSIX `mmap(hint, len, prot, MAP_PRIVATE|MAP_ANONYMOUS)`;
    Windows `VirtualAlloc(hint, len, MEM_COMMIT|MEM_RESERVE, fl)` — a non-null `hint` that is
    occupied fails instead of returning another base (the POSIX hint contract that
    `src/loader/pe.blood` `map_image` relies on).
  - `lysis_host_jit_writable` / `lysis_host_jit_executable` (lines 117/128): macOS
    `pthread_jit_write_protect_np(0/1)`; Windows no-op + `FlushInstructionCache`; Linux no-op.
  - `lysis_host_icache_flush` (line 140): macOS `sys_icache_invalidate`; Windows
    `FlushInstructionCache`; Linux `__builtin___clear_cache`.
  - `lysis_host_read_file` (line 164): POSIX `open`/`read`/`close`; Windows returns -1 (the
    `std.sys.Fs.read` fallback in `main.blood` covers it).
  - `lysis_host_random` (line 192): macOS `arc4random_buf`; Linux `getentropy`; Windows returns 0
    (no host entropy — `elf.blood` then falls back to `Host.getentropy`, which is POSIX, then to
    uid-derived bytes).
  - `lysis_host_has_lse` / `has_aes` / `has_sha2` (lines 221/232/242): Linux `getauxval(AT_HWCAP)`
    bits 8/3/6; macOS returns 1; Windows returns 0 (LL/SC fallback, no AES/SHA2).
  - Unaligned LDAR/STLR fault handler (lines 302–605): compiled only for
    `__APPLE__ || (__linux__ && __aarch64__)`. macOS reads `uc_mcontext->__ss.__x/__sp/__pc`;
    Linux reads `uc_mcontext.regs/sp/pc`; Windows has no handler. The handler decodes the
    faulting LDAR/STLR, allocates a 12-byte LDR/STR + DMB ISH stub within ±128 MiB, and patches
    the PC to `b stub`.
  - `lysis_crash_handler` (line 607) uses `ucontext_t` unconditionally and prints `[lycrah]`
    register dumps; `lysis_host_install_crash_handler` (line 669) installs SIGSEGV/SIGBUS/SIGILL
    on macOS/Linux arm64 and does nothing on Windows.
  - `lysis_host_thread_count` (line 640): macOS `proc_pidinfo(PROC_PIDTASKINFO)`; Linux reads
    `/proc/self/status` `Threads:`; Windows returns 1. The run loops (`src/runtime/exec.blood`
    lines 1285–1305, `src/win32/runner.blood` lines 413/421) use `> 1` to flip TSO mode when host
    threads appear (MoltenVK/DXVK/SDL2); returning 1 on Windows means TSO never flips there.

- **`src/ffi/dyn_glue.c`** (2477 lines) — Linux-guest dynamic-ELF glue written for a macOS host:
  - POSIX includes at lines 12–30 (`dlfcn.h`, `pthread.h`, `sched.h`, `unistd.h`, `sys/mman.h`,
    `sys/resource.h`, `sys/stat.h`, `dirent.h`); `mach/mach.h`, `mach/mach_host.h`, `sys/sysctl.h`
    under `__APPLE__`.
  - `g_guest_libs` (line 56) maps Linux sonames to macOS dylibs: `%s/.homebrew/lib/libSDL2.dylib`,
    `/opt/homebrew/lib/libSDL2_image.dylib`, `/System/Library/Frameworks/OpenGL.framework/OpenGL`,
    `%s/.homebrew/lib/libMoltenVK.dylib`, etc. `lysis_dyn_dlopen` (line 136) and `dlsym_impl`
    (line 768) use `dlopen`/`dlsym(RTLD_DEFAULT, ...)`/`dlopen(0, RTLD_NOW|RTLD_GLOBAL)`.
  - `lysis_dyn_rss_kib` (line 144) uses `mach_task_basic_info`/`task_info` on Apple and returns 0
    otherwise; `lysis_dyn_peak_rss_kib` (line 154) uses `getrusage` (POSIX; `ru_maxrss` is bytes
    on macOS, KiB on Linux — the `#else` branch returns it directly).
  - `host_cpu_count`/`host_page_bytes`/`host_phys_pages`/`host_avphys_pages` (lines 360–385) use
    `sysconf`; `host_avphys_pages` uses `host_statistics64` on Apple and falls back to
    `host_phys_pages` elsewhere; `sysctl_hw_long` (line 387) returns -1 on non-Apple.
  - `lysis_sysconf` (line 400): `#if !defined(__APPLE__) return sysconf(name);` — on Linux this
    returns the host page size for `_SC_PAGESIZE` (30) and unscaled `_SC_PHYS_PAGES`/
    `_SC_AVPHYS_PAGES` (85/86), while the guest x86-64 ABI expects 4096 and guest-page-scaled
    counts; the macOS branch does the scaling. Cache-size entries (185–196) use
    `sysctlbyname` on Apple and return -1 elsewhere.
  - `rlimit_linux_to_mac` (line 585) is identity on non-Apple; `lysis_prctl` (line 655) emulates
    Linux `prctl` in a static buffer; `lysis_getauxval` (line 711) uses `arc4random_buf` for
    `AT_RANDOM`; `lysis_sched_getaffinity` (line 725) builds a mask from `host_cpu_count`;
    `lysis_sysinfo` (line 745) uses `clock_gettime`/`getloadavg`/`host_phys_pages`/
    `host_avphys_pages`.
  - `map_clock_id` (line 1754) maps Linux clock IDs to macOS clock IDs (1→6, 2→12, 3→16, 4→4);
    `lysis_dyn_gl_read_pixels_c` (line 1789) resolves `glReadPixels` from
    `guest_lib_handle("libGL.so.1")`; `fill_linux_stat` (line 1810) reads
    `st->st_atimespec.tv_nsec` / `st_mtimespec` / `st_ctimespec` — macOS-only fields that do not
    exist in Linux `struct stat`.
  - Guest threads: `lysis_dyn_pthread_create_c` (line 1515) uses `mmap` + `pthread_create`;
    `lysis_dyn_pthread_join_c` (line 1550) uses `pthread_join`; `lysis_dyn_pthread_self_c` (line
    1590) uses `pthread_self`; `lysis_dyn_mutex_lock_c` (line 1561) uses `sched_yield`.
  - Vulkan WSI: `lysis_dyn_vk_create_instance_c` / `vk_create_surface_c` / `vk_queue_present_c`
    (lines 1663–1752) call `lysis_gfx_vk_rewrite_instance`, `lysis_gfx_vk_metal_surface_ci`, and
    `lysis_gfx_metal_pump` — MoltenVK/Metal/AppKit.
  - `lysis_dyn_call` (line 2410) uses `dladdr`/`Dl_info` in the `LYSIS_DYN_TRACE` path (glibc
    needs `_GNU_SOURCE`; Windows has no `dladdr`).
  - Compat libc shims (lines 235–350): `getrandom` (calls `arc4random_buf`), `explicit_bzero`,
    `mempcpy`, `strverscmp`, `fread_unlocked`, `__assert_fail`, `error`, `__fpurge`,
    `posix_fadvise`, `dcngettext`, `euidaccess`, `inotify_*` (ENOSYS), `copy_file_range` (ENOSYS),
    `getcon`/`is_selinux_enabled` (stubs), `__libc_current_sigrtmin/max`, `__uflow`, `endmntent`,
    `canonicalize_file_name`, `__getdelim`, `__fread_unlocked_chk`, `__explicit_bzero_chk`,
    `secure_getenv`, `__h_errno_location`, etc. On macOS these fill gaps in libSystem; on Linux
    they collide with glibc's own symbols and interpose them process-wide.

- **`src/ffi/gfx_metal.c`** (1230 lines, wrapped by `src/ffi/gfx_metal.m`) — the macOS graphics
  and windowing backend:
  - Includes `<dlfcn.h>` unconditionally (line 11); no `#ifdef __APPLE__` guards.
  - `gfx_load` (line 182) dlopens `/usr/lib/libobjc.A.dylib`,
    `/System/Library/Frameworks/{Foundation,AppKit,QuartzCore,Metal,IOSurface}.framework/...`;
    `gfx_headless_init` (line 160, constructor) swizzles `NSWindow`/`NSApplication`/
    `NSOpenGLContext` methods for `LYSIS_GFX_HEADLESS`; `wm_headless_flush_buffer` (line 117)
    dlopens `OpenGL.framework`.
  - Implements the Win32 window/input host side declared in `src/ffi/win_mem.blood`:
    `lysis_wm_pump` (line 1080), `lysis_wm_event_push` (line 1116), `lysis_wm_key_state` (line
    1125), `lysis_wm_cursor_x` (line 1157), `lysis_wm_create_window` (line 1201),
    `lysis_wm_set_title` (line 1224), etc. — AppKit `NSApplication`/`NSWindow`/`NSEvent`,
    `CGEventSourceKeyState`, `CGEventCreateKeyboardEvent`, `CAMetalLayer`, `MTLDevice`,
    `IOSurface`, `vkCreateMetalSurfaceEXT`.
  - Compiles on Linux (verified with zig cc) but every `dlopen` of a macOS framework fails at
    runtime; on Windows it fails at `<dlfcn.h>`.

- **`src/ffi/win_mem.c`** (120 lines) — the Win32 subsystem's host glue, written with POSIX:
  - Includes `<unistd.h>`, `<fcntl.h>`, `<sched.h>`, `<sys/mman.h>`, `<pthread.h>`,
    `<sys/stat.h>` (lines 8–16).
  - `lysis_wm_now_ns` uses `clock_gettime(CLOCK_MONOTONIC)` (line 44); `lysis_wm_sleep_ns` uses
    `nanosleep` (line 49); `lysis_wm_yield` uses `sched_yield` (line 55); `lysis_wm_thread_id`
    uses `pthread_self` (line 56); file I/O uses `open`/`read`/`write`/`close`/`lseek`/`mkdir`
    (lines 72–106); `lysis_wm_getenv` uses `getenv` and falls back to `$HOME/.lysis-appdata` for
    `APPDATA` (lines 108–120).
  - `src/ffi/win_mem.blood` declares `HostMem.mmap`/`munmap` as direct `mmap`/`munmap` externs
    (lines 70–73) — no Windows equivalent.

### Blood-level macOS assumptions

- **`src/runtime/jitmem.blood`** (lines 5–9): `MAP_JIT = 0x800`, `MAP_PRIVATE_ANON = 0x1002`,
  `PROT_RWX = 7`, `PROT_RW = 3`, `MAP_FAILED = (u64)-1`. `MAP_JIT` and `MAP_PRIVATE_ANON` are
  macOS values; on Linux `MAP_PRIVATE|MAP_ANONYMOUS` is `0x22`, so `0x1002 | 0x10` (used by
  `elf.blood:266` and `linux.blood:1113`) is `MAP_PRIVATE|MAP_FIXED|MAP_EXECUTABLE` with no
  `MAP_ANONYMOUS` and `fd = -1` — `mmap` fails.
- **`src/loader/elf.blood`**:
  - `HOST_PAGE = 16384` (line 39); `hpage_down`/`hpage_up` (lines 219–226) mask with
    `0xFFFF_FFFF_FFFF_C000` and add `HOST_PAGE`. Linux arm64 hosts can use 4 KiB, 16 KiB, or
    64 KiB pages; on a 64 KiB host, `MAP_FIXED` at 16 KiB alignment fails with EINVAL.
  - `map_segments` (line 252) calls `lysis.ffi.Libc.mmap(span_addr, span_len, PROT_RW,
    MAP_PRIVATE_ANON | 0x10, -1, 0)` (line 266) — macOS flags.
  - `pick_pie_base` (line 281) and `map_exec_bias` (line 317) use candidate bases
    `0x0000_5555_5554_0000`… and `0x0000_0008_0000_0000`…; the comment at line 315 says "macOS
    arm64 cannot MAP_FIXED below 4 GiB (the __PAGEZERO region)".
  - Stack/TLS/dyn-ctx/stubs already use `lysis_host_anon_map` (lines 601, 650, 903, 905);
    `AT_RANDOM` uses `lysis_host_random` with a `Host.getentropy` fallback (line 606).
- **`src/syscall/linux.blood`** (1432 lines) — explicitly "macOS arm64 first":
  - `DhStat` (line 9) is the Darwin 144-byte `struct stat`; `Host.fstat`/`fstatat` (lines 76–77)
    write into it; `write_guest_stat` translates it to the guest x86-64 layout.
  - Translation tables: `open_flags_to_darwin` (line 299), `mmap_flags_to_darwin` (line 335),
    `madvise_to_darwin` (line 345), `clock_to_darwin` (line 352), `fcntl_cmd_to_darwin` (line
    367), `ioctl_to_darwin` (line 374), `rlimit_to_darwin` (line 392), `darwin_to_linux` errno
    mapping (line 186), `host_dirfd` (`AT_FDCWD_DARWIN`, line 454).
  - `Host` externs (lines 67–116) include POSIX file/syscalls (`openat`, `read`, `write`, `pread`,
    `pwrite`, `readv`, `writev`, `close`, `fstat`, `fstatat`, `lseek`, `pipe`, `pipe2`, `dup`,
    `dup2`, `dup3`, `fcntl`, `ioctl`, `access`, `getcwd`, `chdir`, `readlink`, `unlink`,
    `unlinkat`, `mkdir`, `rmdir`, `rename`, `symlink`, `chmod`, `fchmod`, `umask`, `truncate`,
    `ftruncate`, `fsync`, `getpid`, `getppid`, `getuid`, `geteuid`, `getgid`, `getegid`,
    `clock_gettime`, `clock_getres`, `nanosleep`, `getentropy`, `sched_yield`, `getrlimit`,
    `madvise`) plus Darwin-only `__ulock_wait`/`__ulock_wake` (lines 115–116). `pipe2`/`dup3` are
    Linux-specific; `__ulock_*` are Darwin-specific.
  - `do_mmap` (line 836) applies `mmap_flags_to_darwin` and calls `Libc.mmap`; `do_ioctl`/
    `do_fcntl` (lines 924/936) apply Darwin request/cmd translation; `do_memfd` (line 1072) uses
    `/tmp/lysis-memfd-$pid-$seq` and `open_flags_to_darwin(0xC2)`; `do_futex` (line 955) calls
    `Host.ulock_wait`/`ulock_wake`; `do_mremap` (line 1096) calls `Libc.mmap` with
    `MAP_PRIVATE_ANON | 0x10`; `host_page_down`/`host_page_up` (lines 458–465) use 16 KiB
    (`0xFFFF_FFFF_FFFF_C000`, `0x4000`).
  - `do_rt_sigaction` (line 875) and `do_sigaltstack` (line 908) are guest-state bookkeeping only
    (no host signal calls) — host-neutral.
  - `run_guest_thread` (line 1292) used to call `pthread_jit_write_protect_np` and
    `sys_icache_invalidate` directly; this PR routes it through `lysis_host_jit_writable` /
    `lysis_host_jit_executable` / `lysis_host_icache_flush`.
- **`src/translate/syscall.blood`** (119 lines): `emit_inline` (lines 82–118) maps guest Linux
  syscalls 0/1/39 to Darwin 3/4/20 and emits `svc 0x80` with the Darwin errno convention (C flag
  set, positive errno). On a Linux host the guest syscall numbers equal the host Linux numbers
  (read=0, write=1, getpid=39) and the Linux ABI returns `-errno` in x0; on Windows there is no
  `svc` ABI. The generic path (`dispatch_from_cpu`) is host-neutral Blood.
- **`src/win32/runner.blood`** (896 lines): `vk_route_invoke`/`dispatch_vulkan` (lines 66/74)
  need `MetalGfx`; `open_vk_route` (line 38) opens `libMoltenVK.dylib` via
  `lysis.gfx.vulkan.open_moltenvk()`; `run_pe_file` (line 755) and `run_pe` (line 885) need
  `MetalGfx`, `WinMem`, `HostMem`; `lysis_host_thread_count() > 1` (lines 413/421) is the TSO
  trigger; line 492 used `HostMem.mmap(0, sz, 3, 0x1002, -1, 0)` (macOS flags) — this PR changed
  it to `lysis_host_anon_map(0, sz, PROT_RW)`. `try_load_dll` (line 740) loads guest DXVK/VKD3D
  PE DLLs through `std.sys.Fs.read` + the PE loader — host-neutral.
- **`src/gfx/metal.blood`** (51 lines): `MetalGfx` extern service (`lysis_gfx_metal_layer_create`,
  `pump`, `destroy`, `layer_alive`, `window_number`).
- **`src/gfx/vulkan.blood`** (1579 lines): guest `vulkan-1.dll` → native ARM64 MoltenVK
  (`libMoltenVK.dylib`). `Library.open`/`open_c` (lines 1283–1308) use `Libc.dlopen(path, 2)` /
  `dlsym`; `open_moltenvk` (lines 1320–1334) searches `LYSIS_MOLTENVK`,
  `$HOME/.homebrew/lib/libMoltenVK.dylib`, `./tools/gfx/libMoltenVK.dylib`,
  `/usr/local/lib/libMoltenVK.dylib`; `dispatch` (lines 1434–1573) calls
  `lysis.gfx.metal.rewrite_instance`, `metal_surface_ci`, `layer_alive`, `pump`; the
  `EXT_WIN32_SURFACE` handling (lines 1233–1245) drops `VK_KHR_win32_surface` and adds
  `VK_EXT_metal_surface` for MoltenVK.
- **`src/gfx/routing.blood`** (136 lines): `NATIVE` (lines 55–70) lists `.dylib` names
  (`dxvk_d3d8.dylib`, …, `libMoltenVK.dylib`, `d3dcompiler_47.dylib`) for the phase-2 native
  arm64 replacements.
- **`src/ffi/libc.blood`** (146 lines): `Libc` externs `mmap`, `mprotect`, `munmap`, `dlopen`,
  `dlsym`, `write`, `memcpy`, `fflush` (lines 6–13) plus the `lysis_host_*` helpers (lines
  14–39); `Jit.call_indirect` (`@indirect`, lines 45–47). `pthread_jit_write_protect_np` and
  `sys_icache_invalidate` were removed from `Libc` in this PR (the macOS C shim still calls them
  under `#ifdef __APPLE__`).
- **`package.blood`**: `common: Link { c_sources: ["src/ffi/host_platform.c",
  "src/ffi/win_mem.c", "src/ffi/dyn_glue.c", "src/ffi/gfx_metal.c"] }` compiles all four C files
  on every target; `ffi.symbols` lists macOS-only symbols (`pthread_jit_write_protect_np`,
  `sys_icache_invalidate`, `__ulock_wait`, `__ulock_wake`, `getentropy`, `pipe2`, `dup3`, …) and
  the Win32 API names. `ffi.symbols` is an allow-list, not a link requirement, but it must be
  audited per target.
- **`tests/translate_mem_tests.blood`** (lines 520–560): declares its own shareable `MMem` with
  `mmap`, `munmap`, `pthread_jit_write_protect_np`, `sys_icache_invalidate`; `tso_run` maps code
  with `0x1802` (`MAP_JIT|MAP_PRIVATE|MAP_ANONYMOUS`) and stack with `0x1002`
  (`MAP_PRIVATE|MAP_ANONYMOUS`) — macOS constants. The test suite will not link/run on
  Linux/Windows until it uses the host helpers.
- **`tools/build_baseline.sh`** (20 lines): sets `BLOOD_CPU=generic+simd`; the comment says Blood
  passes `-mcpu=apple-m1` by default on macOS. On Linux arm64, Blood's default is Armv8.2 with
  dot product (per the Blood skill: "On Linux arm64, programs you build need Armv8.2 with dot
  product; `BLOOD_CPU=generic` drops that"); whether `generic+simd` is accepted on Linux/Windows
  Blood is not verified.
- **`tools/check_armv8_baseline.sh`** (105 lines): disassembles with `llvm-objdump`, `xcrun`,
  `$HOME/.homebrew/opt/llvm@21/bin/llvm-objdump`, `aarch64-linux-gnu-objdump`, or `objdump`;
  parses `objdump -d` output and scans for v8.1+ mnemonics. It checks static code only (JIT code
  is covered by `translate_mem` tests), assumes `objdump` can disassemble the host binary, and
  has not been verified on Linux arm64 ELF or Windows arm64 PE output.

## Prioritized changes — Linux arm64

### P0 — build, link, and first run

1. **`src/ffi/host_platform.c` Linux feature macro.** `_XOPEN_SOURCE 700` (line 6) suppresses
   `_DEFAULT_SOURCE`, so `mcontext_t` fields are `__regs`/`__sp`/`__pc` and lines 312–318 fail to
   compile. Define `_DEFAULT_SOURCE` (or `_GNU_SOURCE`) on Linux, or move `_XOPEN_SOURCE` under
   `#ifdef __APPLE__`. Verified: `zig cc -target aarch64-linux-gnu -fsyntax-only
   src/ffi/host_platform.c` → 4 errors (`no member named 'regs'/'sp'/'pc' in 'mcontext_t'`);
   with `-D_DEFAULT_SOURCE` → exit 0.
2. **`src/ffi/dyn_glue.c` Linux compile errors.** Verified with `zig cc -target
   aarch64-linux-gnu -D_GNU_SOURCE -fsyntax-only src/ffi/dyn_glue.c` → 5 errors:
   - `arc4random_buf` undeclared at lines 270 (`getrandom` shim) and 717 (`lysis_getauxval`
     `AT_RANDOM`). Use `getrandom(2)`/`getentropy` on Linux (or `#ifdef __APPLE__` around the
     `arc4random_buf` calls). Note glibc only declares `arc4random_buf` from 2.36; older arm64
     distros (e.g. glibc 2.35) do not have it at all.
   - `st_atimespec`/`st_mtimespec`/`st_ctimespec` at lines 1824/1826/1828 (`fill_linux_stat`).
     Use `st_atim.tv_nsec`/`st_mtim.tv_nsec`/`st_ctim.tv_nsec` on Linux (`#ifdef __APPLE__` /
     `#else`).
   - Without `-D_GNU_SOURCE`, `Dl_info`/`dladdr` at lines 2420–2422 are also undeclared; define
     `_GNU_SOURCE` on Linux or guard the trace-only `dladdr` block.
3. **`src/ffi/dyn_glue.c` glibc symbol collisions.** On a Linux host the guest's libc is the host
   glibc, so the compat shims (`getrandom`, `explicit_bzero`, `mempcpy`, `strverscmp`,
   `fread_unlocked`, `__assert_fail`, `error`, `__fpurge`, `posix_fadvise`, `dcngettext`,
   `euidaccess`, `inotify_*`, `copy_file_range`, `getcon`, `is_selinux_enabled`,
   `__libc_current_sigrtmin/max`, `__uflow`, `endmntent`, `canonicalize_file_name`, `__getdelim`,
   `__fread_unlocked_chk`, `__explicit_bzero_chk`, `secure_getenv`, `__h_errno_location`, …)
   interpose glibc's own symbols in the executable. The `inotify_*`/`copy_file_range`/`getcon`/
   `is_selinux_enabled` stubs return ENOSYS/0 and would override real glibc functions for the
   whole process. On Linux, resolve guest libc imports directly to host glibc (bypass the shims)
   or compile the shim block only for `__APPLE__`.
4. **Host-neutral fixed/anonymous mapping helpers.** `MAP_PRIVATE_ANON = 0x1002` is macOS-only.
   Add `lysis_host_map_fixed(addr, len, prot)` (POSIX `mmap(..., MAP_PRIVATE|MAP_ANONYMOUS|
   MAP_FIXED, -1, 0)`; Windows `VirtualAlloc` exact-address semantics) and use
   `lysis_host_anon_map` for non-fixed mappings. Replace the direct `Libc.mmap` calls in
   `src/loader/elf.blood:266` (`map_segments`), `src/syscall/linux.blood:1113` (`do_mremap`),
   `src/syscall/linux_tests.blood:4`, and the literal `0x1002`/`0x1802` in
   `tests/translate_mem_tests.blood`; drop or document `MAP_JIT`/`MAP_PRIVATE_ANON` in
   `src/runtime/jitmem.blood`.
5. **Host page size.** `HOST_PAGE = 16384` (`src/loader/elf.blood:39`, `hpage_down`/`hpage_up`
   lines 219–226) and `host_page_down`/`host_page_up` (`src/syscall/linux.blood:458–465`) assume
   16 KiB. Linux arm64 can use 4 KiB, 16 KiB, or 64 KiB pages; on 64 KiB hosts `MAP_FIXED` at
   16 KiB alignment fails with EINVAL. Add `lysis_host_page_size()` (POSIX
   `sysconf(_SC_PAGESIZE)`, Windows `GetSystemInfo().dwPageSize`) and use it for the loader and
   syscall-bridge page rounding.
6. **Syscall bridge host abstraction.** `src/syscall/linux.blood` is Linux-guest → Darwin-host:
   `DhStat` (line 9), `write_guest_stat`, `darwin_to_linux` (line 186), `open_flags_to_darwin`
   (line 299), `mmap_flags_to_darwin` (line 335), `madvise_to_darwin` (line 345),
   `clock_to_darwin` (line 352), `fcntl_cmd_to_darwin` (line 367), `ioctl_to_darwin` (line 374),
   `rlimit_to_darwin` (line 392), `host_dirfd` (line 454), `Host.fstat`/`fstatat` with `DhStat`
   (lines 76–77). On Linux host:
   - Pass guest Linux flags/clock IDs/errno through unchanged (identity) instead of applying
     Darwin translations; `do_mmap` must not call `mmap_flags_to_darwin`; `do_ioctl`/`do_fcntl`
     must not call the Darwin request/cmd tables; `do_memfd` must not use
     `open_flags_to_darwin(0xC2)`.
   - Translate host aarch64 Linux `struct stat` (128 bytes, different field order) → guest
     x86-64 Linux `struct stat` (144 bytes). `DhStat` cannot be used on Linux.
   - Replace `Host.ulock_wait`/`ulock_wake` (`__ulock_wait`/`__ulock_wake`, Darwin-only) with a
     host futex helper: Linux `futex(2)` (`__NR_futex` = 98 on aarch64) or a pthread condvar;
     Windows `WaitOnAddress`/`WakeByAddressSingle`.
   - `Host.getentropy` exists on glibc 2.25+; `Host.pipe2`/`dup3` exist on Linux; `do_memfd`'s
     `/tmp/lysis-memfd-…` path exists on Linux.
7. **Inline syscall fast path.** `src/translate/syscall.blood` `emit_inline` emits Darwin
   syscall numbers and `svc 0x80` with Darwin errno semantics. Gate it to macOS (host query) or
   implement per-host fast paths; the generic `dispatch_from_cpu` path works on Linux once the
   bridge is fixed. On Windows there is no `svc` ABI — the fast path must be disabled.
8. **Guest library soname table.** `src/ffi/dyn_glue.c` `g_guest_libs` (line 56) maps Linux
   sonames to macOS dylibs. On Linux, map to host sonames (`libSDL2-2.0.so.0`, `libSDL2.so`,
   `libSDL2_image-2.0.so.0`, `libSDL2_ttf-2.0.so.0`, `libGL.so.1`, `libGLX.so.0`,
   `libOpenGL.so.0`, `libEGL.so.1`, `libGLESv2.so.2`, `libvulkan.so.1`); on Windows,
   `SDL2.dll`, `opengl32.dll`, `vulkan-1.dll` (or native backends). `dlsym_impl` (line 768) uses
   `dlsym(RTLD_DEFAULT, ...)`/`dlopen(0, ...)` — POSIX; Windows needs `GetProcAddress`/
   `GetModuleHandle`.
9. **Graphics/windowing backend.** `src/ffi/gfx_metal.c` is macOS-only; `src/gfx/metal.blood`,
   `src/gfx/vulkan.blood`, and `src/win32/runner.blood` call `MetalGfx` (`lysis_gfx_vk_rewrite_
   instance`, `lysis_gfx_vk_metal_surface_ci`, `lysis_gfx_metal_pump`, `layer_alive`), and the
   `WinMem` window/input functions (`lysis_wm_pump`, `lysis_wm_event_*`, `lysis_wm_key_*`,
   `lysis_wm_cursor_*`, `lysis_wm_create_window`, `lysis_wm_set_title`, …) are implemented in
   `gfx_metal.c`. For a first Linux port, add a headless/no-op backend that satisfies the
   `MetalGfx`/`WinMem` needs (returns 0/no events) so console ELF tests run; then add a real
   backend (X11/Wayland or SDL2 window + native Vulkan `VK_KHR_xlib_surface`/`VK_KHR_xcb_surface`/
   `VK_KHR_wayland_surface`). `src/gfx/routing.blood` `NATIVE` (lines 55–70) lists `.dylib`
   names — needs `.so` on Linux. `src/gfx/vulkan.blood` `open_moltenvk` (lines 1320–1334)
   searches macOS paths — Linux should load `libvulkan.so.1` (or a native ICD) instead.
10. **Linux JIT W^X.** `lysis_host_jit_alloc` (line 74) tries RWX `mmap` and falls back to an
    RW-only mapping that is never made executable; `lysis_host_jit_writable`/`executable` are
    no-ops on Linux. On hardened Linux (SELinux `execmem`, PaX, W^X), RWX fails and the RW
    fallback leaves JIT pages non-executable. Implement W^X: allocate RW, `mprotect(PROT_READ|
    PROT_EXEC)` in `lysis_host_jit_executable`, `mprotect(PROT_READ|PROT_WRITE)` in
    `lysis_host_jit_writable` (or a dual `memfd_create` mapping). `lysis_host_icache_flush`
    already uses `__builtin___clear_cache`.
11. **`src/ffi/libc.blood` externs.** `mmap`, `mprotect`, `munmap`, `dlopen`, `dlsym`, `write`,
    `memcpy`, `fflush` exist in glibc on Linux, so the Linux link works once the Blood callers
    stop using macOS flags; `mprotect` is declared but unused in Blood (guest mprotect is
    bookkeeping only, `src/syscall/linux.blood:511`). For Windows these need host wrappers (see
    Windows P0).
12. **`tests/translate_mem_tests.blood`.** Migrate `MMem` (lines 520–560) to the host helpers
    (`lysis_host_jit_alloc`, `lysis_host_anon_map`, `lysis_host_jit_writable`/`executable`/
    `icache_flush`) so `blood test` can link and run on Linux/Windows. `package.blood` keeps the
    two macOS symbol entries only because this test still declares its own `MMem` copies.

### P1 — correctness and performance on Linux

13. **`lysis_sysconf` guest-page scaling.** `src/ffi/dyn_glue.c:400` returns `sysconf(name)`
    directly on non-Apple; on a 16 KiB/64 KiB Linux arm64 host `_SC_PAGESIZE` (30) returns the
    host page size instead of the guest's 4096, and `_SC_PHYS_PAGES`/`_SC_AVPHYS_PAGES` (85/86)
    are not scaled. Reuse the macOS branch's guest-page scaling for Linux. Cache-size entries
    (185–196) return -1 because `sysctl_hw_long` is Apple-only; use
    `sysconf(_SC_LEVEL*_CACHE_SIZE)` on Linux.
14. **`map_clock_id`.** `src/ffi/dyn_glue.c:1754` maps Linux clock IDs to macOS IDs (1→6, 2→12,
    3→16, 4→4). On Linux the IDs are already Linux IDs; make it identity on Linux (or call
    `clock_gettime` directly).
15. **`lysis_dyn_rss_kib` / `lysis_dyn_peak_rss_kib`.** `lysis_dyn_rss_kib` (line 144) returns 0
    on non-Apple; read `/proc/self/statm` on Linux. `lysis_dyn_peak_rss_kib` (line 154) uses
    `getrusage` (works on Linux; `ru_maxrss` is KiB there, matching the `#else` branch).
16. **`lysis_dyn_gl_read_pixels_c`.** `src/ffi/dyn_glue.c:1789` resolves `glReadPixels` from
    `guest_lib_handle("libGL.so.1")`; works on Linux once `g_guest_libs` maps `libGL.so.1` to
    the host `libGL.so.1`.
17. **`lysis_prctl` / `lysis_sched_getaffinity` / `lysis_sysinfo`.** These emulations work on
    Linux as written (`prctl` is emulated in a static buffer; `sched_getaffinity` builds a mask
    from `host_cpu_count`; `sysinfo` uses `clock_gettime`/`getloadavg`/`host_phys_pages`/
    `host_avphys_pages`). `host_avphys_pages` falls back to `host_phys_pages` on non-Apple; read
    `/proc/meminfo` `MemAvailable` for a real value.
18. **`lysis_host_thread_count` on Linux.** Reads `/proc/self/status` `Threads:` (line 647); works
    on normal Linux. If `/proc` is unavailable (some containers), it returns 1 and TSO never
    flips; consider a fallback (e.g. `/proc/self/task` count).
19. **`lysis_host_install_crash_handler` on Linux.** Installs SIGSEGV/SIGBUS/SIGILL with
    `SA_SIGINFO|SA_NODEFER`; `lysis_uc_x` uses `uc_mcontext.regs[i]` (needs `_DEFAULT_SOURCE`);
    `lysis_unalign_handle` handles SIGBUS unaligned LDAR/STLR; `lysis_unalign_map_near` uses
    `mmap` with `MAP_PRIVATE|MAP_ANONYMOUS` (no `MAP_JIT` on Linux). Verify on Linux arm64
    hardware that unaligned LDAR/STLR raises SIGBUS and that the stub arena is within ±128 MiB
    of the JIT code (the arena is appended by `lysis_host_jit_alloc`).
20. **`src/ffi/win_mem.c` on Linux.** Compiles and works (POSIX); `lysis_wm_getenv` falls back to
    `$HOME/.lysis-appdata` for `APPDATA` — on Linux map `APPDATA` to `$XDG_CONFIG_HOME` or
    `~/.config` (or a lysis-specific dir). The window/input functions are in `gfx_metal.c` (see
    P0-9).
21. **`src/win32/runner.blood` TSO trigger.** `lysis_host_thread_count() > 1` (lines 413/421)
    works on Linux once `host_platform.c` compiles; `src/runtime/exec.blood` (lines 1285–1305)
    uses the same query.
22. **`src/ffi/dyn_glue.c` guest threads.** `lysis_dyn_pthread_create_c`/`join`/`self`,
    `sched_yield`, `mmap` are POSIX and work on Linux; `lysis_dyn_mutex_lock_c` uses
    `sched_yield` (fine on Linux). `lysis_dyn_thread_count`/`lysis_dyn_pthread_*` are used by
    the ELF dynamic path; PE guests use the Win32 runner's own thread handling.

### P2 — polish

23. **`tools/build_baseline.sh` / `tools/check_armv8_baseline.sh`.** Verify `BLOOD_CPU=generic+simd`
    is accepted by Linux arm64 Blood (the skill says Linux arm64 defaults to Armv8.2+dotprod and
    `BLOOD_CPU=generic` drops that); `check_armv8_baseline.sh` already has an
    `aarch64-linux-gnu-objdump`/`objdump` fallback and should work on Linux ELF — verify the
    disassembly regex on a real Linux arm64 binary.
24. **`src/ffi/arm64_baseline.h`.** Verify the `target("cpu=generic,no-lse,no-rcpc,no-v8.1a,…,
    no-ssbs")` attribute is accepted by Linux clang (Apple clang 21 accepts it; Linux clang
    versions may differ in feature names).
25. **`src/ffi/gfx_metal.c` on Linux.** It compiles but has no `#ifdef __APPLE__` guards; its
    constructor `gfx_headless_init` and `gfx_load` dlopen macOS frameworks and return early when
    `dlopen` fails, so it degrades to a no-op at runtime. Compile it only on macOS and provide a
    Linux backend instead of carrying dead code.
26. **`src/ffi/dyn_glue.c` SDL2 focus hack.** `lysis_dyn_sdl_getwindowflags_c` (line 900) forces
    `SDL_WINDOW_SHOWN|INPUT_FOCUS|MOUSE_FOCUS` because the macOS host window runs in the
    background; on Linux/Windows native window focus should work — keep or gate it per host.

## Prioritized changes — Windows arm64

### P0 — build, link, and first run

1. **`src/ffi/host_platform.c` Windows compile.** `#include <ucontext.h>` (line 9) does not exist
   on Windows; `lysis_crash_handler` (line 607) uses `ucontext_t` unconditionally. Guard the
   POSIX signal/ucontext includes and handler with `#ifndef _WIN32`; implement the Windows crash
   handler with `AddVectoredExceptionHandler` (SEH) for `EXCEPTION_DATATYPE_MISALIGNMENT`/
   `STATUS_DATATYPE_MISALIGNMENT`, `EXCEPTION_ACCESS_VIOLATION`, and
   `EXCEPTION_ILLEGAL_INSTRUCTION`, reading the Windows arm64 `CONTEXT` (X0–X30, Sp, Pc) instead
   of `ucontext_t`. Verified: `zig cc -target aarch64-windows-gnu -fsyntax-only
   src/ffi/host_platform.c` → `fatal error: 'ucontext.h' file not found`.
2. **`src/ffi/win_mem.c` Windows compile.** POSIX includes (`unistd.h`, `fcntl.h`, `sched.h`,
   `sys/mman.h`, `pthread.h`, `sys/stat.h`) fail on Windows (`sys/mman.h` not found). Rewrite
   with Win32: `QueryPerformanceCounter`/`QueryPerformanceFrequency` (`now_ns`), `Sleep`/
   `SleepConditionVariableSRW` (`sleep_ns`), `SwitchToThread` (`yield`), `GetCurrentThreadId`
   (`thread_id`), `CreateFileA`/`ReadFile`/`WriteFile`/`SetFilePointerEx`/`CloseHandle`/
   `CreateDirectoryA`/`GetEnvironmentVariableA`/`GetTempPathA` (`open`/`read`/`write`/`close`/
   `lseek`/`file_size`/`mkdir`/`getenv`), `APPDATA` from `GetEnvironmentVariableA("APPDATA")`.
   Keep the `WinMem` Blood API unchanged.
3. **`src/ffi/dyn_glue.c` Windows compile.** `#include <dlfcn.h>` (line 17) fails on Windows;
   the whole file is Linux-ELF dynamic glue (sonames, glibc shims, `pthread_*`, `mmap`,
   `dlopen`/`dlsym`, `mach_*`, `sysconf`, `getrusage`, `arc4random_buf`, `st_atimespec`). PE
   guests do not use it. Exclude `dyn_glue.c` on Windows (split `c_sources` per target or
   `#ifndef _WIN32` around the file) and provide the small host surface the Win32 runner needs
   (`Libc.write`/`memcpy`/`fflush`, `lysis_host_thread_count`, `lysis_host_anon_map`,
   `lysis_host_jit_*`) from `host_platform.c`/`win_mem.c` or a `win_host.c`.
4. **`src/ffi/gfx_metal.c` Windows compile.** `#include <dlfcn.h>` (line 11) fails on Windows;
   the file is macOS ObjC/AppKit/Metal. Exclude it on Windows and provide a Windows backend:
   for a first port, a headless stub that satisfies `MetalGfx` and the `WinMem` window/input
   functions (`lysis_wm_pump`, `lysis_wm_event_*`, `lysis_wm_key_*`, `lysis_wm_cursor_*`,
   `lysis_wm_create_window`, `lysis_wm_set_title`, …); then a native Win32/D3D11/D3D12 or
   Vulkan `VK_KHR_win32_surface` backend.
5. **`src/ffi/win_mem.blood` `HostMem`.** `HostMem.mmap`/`munmap` are direct `mmap`/`munmap`
   externs (lines 70–73); Windows has neither. The only call site
   (`src/win32/runner.blood:492`) was changed to `lysis_host_anon_map` in this PR. Remove
   `HostMem` or back it with `lysis_host_anon_map`/`lysis_host_munmap`; add
   `lysis_host_munmap` to `host_platform.c` (`VirtualFree(base, 0, MEM_RELEASE)` on Windows,
   `munmap` on POSIX) and use it from `jitmem.blood` `free_region` and the loaders.
6. **`src/ffi/host_platform.c` Windows branch:**
   - `lysis_host_anon_map` (line 100): `VirtualAlloc(hint, len, MEM_COMMIT|MEM_RESERVE, fl)`
     fails when `hint` is occupied; `src/loader/pe.blood` `map_image` (line 418) relies on the
     POSIX hint contract ("Never MAP_FIXED: the kernel picks another base when the hint is
     taken"). Retry with `VirtualAlloc(NULL, ...)` when the hinted allocation fails, or make
     `map_image` retry with hint 0. Also map `PROT_READ` → `PAGE_READONLY` (currently becomes
     `PAGE_READWRITE`), `PROT_READ|PROT_WRITE` → `PAGE_READWRITE`, `PROT_EXEC` →
     `PAGE_EXECUTE_READ`/`PAGE_EXECUTE_READWRITE`.
   - `lysis_host_jit_alloc` (line 74): `VirtualAlloc(..., PAGE_EXECUTE_READWRITE)` is RWX and
     may be blocked by Arbitrary Code Guard/Defender. Prefer `PAGE_READWRITE` +
     `VirtualProtect(PAGE_EXECUTE_READ)` in `lysis_host_jit_executable` and
     `VirtualProtect(PAGE_READWRITE)` in `lysis_host_jit_writable`; `FlushInstructionCache`
     after the executable transition. Currently `jit_writable` is a no-op and `jit_executable`
     only flushes.
   - `lysis_host_random` (line 192) returns 0; `elf.blood` then falls back to
     `Host.getentropy` (POSIX `getentropy`, absent on Windows) and then uid-derived bytes.
     Implement `BCryptGenRandom(NULL, dst, len, BCRYPT_USE_SYSTEM_PREFERRED_RNG)` (link
     `bcrypt.lib`) or `RtlGenRandom` (`SystemFunction036` in advapi32).
   - `lysis_host_has_lse`/`has_aes`/`has_sha2` (lines 221/232/242) return 0; the JIT uses the
     LL/SC fallback and no AES/SHA2 (correct but slower). Query
     `IsProcessorFeaturePresent(PF_ARM_V81_ATOMICS_INSTRUCTION_AVAILABLE)` for LSE and
     `PF_ARM_V8_CRYPTO_INSTRUCTIONS_AVAILABLE` for AES/SHA (verify the exact `PF_*` names in
     `winnt.h` for arm64).
   - `lysis_host_thread_count` (line 640) returns 1; the run loops (`src/runtime/exec.blood`
     lines 1285–1305, `src/win32/runner.blood` lines 413/421) use `> 1` to flip TSO when host
     threads appear (DXVK/SDL2 worker threads). Returning 1 means TSO never flips — a
     correctness issue for multi-threaded guests. Implement via
     `CreateToolhelp32Snapshot(TH32CS_SNAPTHREAD, 0)` + `Thread32First/Next` counting
     `th32OwnerProcessID == GetCurrentProcessId()`, or `NtQuerySystemInformation`.
   - `lysis_host_install_crash_handler` (line 669) does nothing; implement the SEH handler
     above. Verify on Windows arm64 hardware whether unaligned LDAR/STLR faults; if it does,
     the unaligned-stub handler is required for TSO correctness, not just diagnostics.
   - `lysis_host_read_file` (line 164) returns -1; `main.blood` falls back to
     `std.sys.Fs.read` (works if Blood std supports Windows). Optional fast path via
     `CreateFileW`/`ReadFile`.
   - `lysis_host_jit_writable`/`executable` (lines 117/128) are no-ops + `FlushInstructionCache`;
     `lysis_host_icache_flush` (line 140) uses `FlushInstructionCache` — correct for RWX, see
     W^X above.
7. **`src/ffi/libc.blood` externs on Windows.** `mmap`, `mprotect`, `munmap`, `dlopen`, `dlsym`
   do not exist; `write` is `_write`; `memcpy`/`fflush` exist in ucrt. Replace direct
   `Libc.mmap`/`munmap`/`mprotect`/`dlopen`/`dlsym`/`write` calls in Blood with host-neutral
   `lysis_host_*` wrappers (or a host service with Windows implementations).
8. **`src/runtime/jitmem.blood` constants.** `MAP_JIT = 0x800` and `MAP_PRIVATE_ANON = 0x1002`
   are macOS values; `MAP_FAILED = (u64)-1` is POSIX. `lysis_host_anon_map`/`jit_alloc` return
   `LYSIS_MAP_FAILED` on Windows, so the `MAP_FAILED` checks work, but `MAP_PRIVATE_ANON` must
   be replaced by the host helpers (Linux P0-4) and `free_region` needs `lysis_host_munmap`.
9. **`src/loader/elf.blood` page size and Windows allocation granularity.** `HOST_PAGE = 16384`
   (line 39) and `hpage_down`/`hpage_up` (lines 219–226) assume 16 KiB; Windows arm64 pages are
   4 KiB, and `VirtualAlloc` `MEM_RESERVE` granularity is 64 KiB (`dwAllocationGranularity`).
   `map_segments` (line 266) uses `MAP_FIXED` at 16 KiB alignment; on Windows a fixed mapping
   must be 64 KiB-aligned and the returned base must be checked against the requested address.
   Use `lysis_host_page_size()` for page rounding and `lysis_host_map_fixed` for fixed mappings.
10. **`src/translate/syscall.blood` inline fast path.** `svc 0x80` Darwin ABI — disable on
    Windows. Running Linux ELF guests on a Windows host also needs the whole Linux syscall
    bridge (`openat`/`read`/`write`/`mmap`/`futex`/`clock_gettime`/`getentropy`/`pipe2`/`dup3`/
    `ioctl`/`fcntl`/`stat`/`rlimit`/`prctl`/`sysinfo`/`uname`/`getauxval`/…) ported to Win32;
    that is a large layer. The primary Windows arm64 guest is PE32+ through the Win32 runner,
    which does not use the Linux syscall bridge.
11. **`src/win32/runner.blood` host glue.** `MetalGfx` in the needs clauses (lines 66/74/380/
    755/885); `open_vk_route`/`dispatch_vulkan`/`vk_route_invoke` route `vulkan-1.dll` to
    MoltenVK (`libMoltenVK.dylib`); `WinMem` (POSIX) and `Libc.write` (stderr) need Windows
    implementations; `HostMem` can be removed once line 492 uses `lysis_host_anon_map`.
    `try_load_dll` (line 740) loads guest DXVK/VKD3D PE DLLs via `std.sys.Fs.read` + the PE
    loader — host-neutral and works on Windows too.
12. **`src/gfx/routing.blood` / `src/gfx/vulkan.blood` / `src/gfx/metal.blood`.** `NATIVE`
    (lines 55–70) lists `.dylib` names; `open_moltenvk` (lines 1320–1334) searches macOS paths;
    `Library.open`/`open_c` (lines 1297/1306) use `Libc.dlopen`/`dlsym` (Windows needs
    `LoadLibraryA`/`GetProcAddress`); `MetalGfx` calls in `vulkan.blood` (lines 1434–1573) are
    MoltenVK-specific. On Windows, use native Vulkan (`vulkan-1.dll`) with
    `VK_KHR_win32_surface` (keep the extension instead of rewriting it to
    `VK_EXT_metal_surface`) or native D3D11/D3D12.
13. **`package.blood` `c_sources`.** `common: Link { c_sources: [...] }` compiles all four C
    files on every target; on Windows `dyn_glue.c`, `gfx_metal.c`, and `win_mem.c` fail. Split
    `c_sources` per target if Blood supports it, or guard the files with `#ifndef _WIN32` and
    add Windows implementations. Audit `ffi.symbols` per target (the macOS-only entries are an
    allow-list, not a link requirement, but they should not be required on Windows).
14. **`src/ffi/arm64_baseline.h` on Windows clang.** Verify the `target("cpu=generic,no-lse,
    no-rcpc,no-v8.1a,…,no-ssbs")` attribute is accepted by the Windows arm64 compiler (clang-cl
    may differ in feature names/syntax). If it is rejected, the C shims fail to compile on
    Windows.
15. **Windows arm64 ABI for JIT code.** The emitter/translator target AAPCS64; Windows arm64
    uses AAPCS64 with x18 reserved as the platform register (TEB) and 16-byte stack alignment.
    A grep of `src/emit`, `src/translate`, `src/isa`, `src/runtime` found no `x18`/`r(18)`/
    `armr(18)` usage (only `0x18` immediates), but verify on hardware that the JIT never
    clobbers x18 and that `@indirect` (`Jit.call_indirect`, `src/ffi/libc.blood:45–47`) passes
    the state pointer in X0/X1 as the JIT expects on Windows arm64.
16. **Blood toolchain on Windows arm64.** `blood build --target windows-arm64 --emit ir`
    succeeds on macOS (91 shards), and `blood build --target foo` lists `windows-arm64` as a
    supported target, but the Blood skill's install docs only cover Windows 10/11 x86-64-v3
    (experimental) and no Windows arm64 archive; a native Windows arm64 Blood toolchain (or
    cross clang with a Windows SDK/sysroot) is required. `blood build --target windows-arm64`
    from macOS fails at the C compile step because clang has no Windows sysroot (`signal.h` not
    found) — an environment limitation, not a lysis bug.
17. **`src/ffi/host_platform.c` Windows `lysis_host_anon_map` / `munmap`.** `VirtualAlloc`
    `MEM_RESERVE` granularity is 64 KiB; `regv.len` is 4 KiB-rounded. `free_region` calls
    `Libc.munmap`, which does not exist on Windows — add `lysis_host_munmap` using
    `VirtualFree(base, 0, MEM_RELEASE)`. `lysis_host_anon_map` should return
    `LYSIS_MAP_FAILED` on failure (it does) and normalize `VirtualAlloc`'s 64 KiB-rounded base.
18. **`src/ffi/host_platform.c` Windows `lysis_host_jit_alloc`.** `VirtualAlloc(NULL, total,
    MEM_COMMIT|MEM_RESERVE, PAGE_EXECUTE_READWRITE)` — `total = len + LYSIS_UNALIGN_ARENA_BYTES`;
    `len` is 4 KiB-rounded; `VirtualAlloc` rounds to 64 KiB; the unaligned arena is at `p + len`
    inside the allocation — fine. W^X preferred (see P0-6).

### P1 — correctness and performance on Windows

19. **`lysis_host_thread_count`** — see P0-6; this is the main correctness gap for
    multi-threaded guests (DXVK/SDL2 threads) because TSO never flips when it returns 1.
20. **`lysis_host_has_lse/aes/sha2`** — see P0-6; returning 0 is correct (LL/SC fallback) but
    slower; `IsProcessorFeaturePresent` queries restore the fast paths.
21. **`lysis_host_random`** — see P0-6; returning 0 weakens `AT_RANDOM` to the uid-derived
    fallback.
22. **`lysis_host_install_crash_handler` / unaligned LDAR/STLR** — see P0-6; no crash
    diagnostics and no unaligned-stub handler on Windows. Verify whether Windows arm64 faults
    on unaligned LDAR/STLR; if it does, TSO correctness depends on the SEH handler.
23. **`lysis_host_anon_map` hint fallback** — see P0-6; `pe.blood` `map_image` expects a
    different base when the preferred base is taken.
24. **`lysis_host_read_file`** — returns -1; the `std.sys.Fs.read` fallback in `main.blood` and
    the loaders covers it. Optional `CreateFileW`/`ReadFile` fast path.
25. **`src/ffi/win_mem.c` `lysis_wm_getenv` `APPDATA`** — on Windows `APPDATA` is a real
    environment variable (`GetEnvironmentVariableA("APPDATA")`), so the `$HOME/.lysis-appdata`
    fallback is only for non-Windows hosts.
26. **`src/ffi/dyn_glue.c` on Windows** — excluded per P0-3; if Linux ELF guests are ever run
    on Windows, the whole dyn glue needs Windows equivalents (`LoadLibraryA`/`GetProcAddress`,
    `CreateThread`/`WaitForSingleObject`/`GetCurrentThreadId`/`SwitchToThread`, `VirtualAlloc`,
    `GetProcessMemoryInfo`, `BCryptGenRandom`, `WaitOnAddress`/`WakeByAddressSingle`, a
    `sysconf`/`sysinfo`/`uname`/`getauxval`/`prctl` emulation table, and Windows `struct stat`
    translation).
27. **`src/ffi/gfx_metal.c` on Windows** — excluded per P0-4; the `WinMem` window/input
    functions must be implemented by the Windows backend (native Win32 message loop or SDL2).
28. **`src/win32/runner.blood` Vulkan route** — `open_vk_route`/`dispatch_vulkan`/`vk_route_invoke`
    are MoltenVK-specific; on Windows use native Vulkan (`vulkan-1.dll`) with
    `VK_KHR_win32_surface` or native D3D11/D3D12, or a headless stub for console PE tests.

### P2 — polish

29. **`tools/check_armv8_baseline.sh` on Windows PE.** Verify `llvm-objdump -d` output for a
    Windows arm64 PE matches the script's symbol/instruction regexes; `objdump` may not be
    installed on Windows (use `llvm-objdump` from LLVM). The script checks static code only;
    JIT code is covered by `translate_mem` tests (which need the host-helper migration first).
30. **`tools/build_baseline.sh` on Windows arm64.** Verify `BLOOD_CPU=generic+simd` is honored
    by Blood on Windows arm64 and that the default `-mcpu` does not leak v8.1+ instructions into
    `libblood_rt`/Blood code.
31. **`src/ffi/dyn_glue.c` `lysis_dyn_sdl_getwindowflags_c`** — macOS background-window focus
    hack; on Windows native window focus should work.
32. **`src/ffi/host_platform.c` `lysis_host_has_lse` `LYSIS_FORCE_NO_LSE`** — the env override
    is checked before the platform branch; keep it working on all hosts for the forced-fallback
    test.

## Small safe fixes in this PR

Three host-neutral changes were made alongside this document; macOS behavior is unchanged and
`blood check`, `blood build`, and `blood test` pass (895/0):

- **`src/syscall/linux.blood` `run_guest_thread`** (lines 1333–1340): replaced the direct
  `lysis.ffi.Libc.pthread_jit_write_protect_np(0/1)` and `lysis.ffi.Libc.sys_icache_invalidate`
  calls with `lysis_host_jit_writable(reg.base + off, clen)`,
  `lysis_host_jit_executable(reg.base + off, clen)`, and
  `lysis_host_icache_flush(reg.base + off, clen)`. On macOS these call the same
  `pthread_jit_write_protect_np`/`sys_icache_invalidate` through `host_platform.c`; on Linux
  they become no-ops + `__builtin___clear_cache`; on Windows `FlushInstructionCache`. This
  removes the unconditional macOS-only symbol references from the Blood code.
- **`src/win32/runner.blood`** (line 492): replaced
  `lysis.ffi.HostMem.mmap(0, sz, 3, 0x1002, -1, 0)` with
  `lysis.ffi.Libc.lysis_host_anon_map(0, sz, lysis.runtime.PROT_RW)`. The old call used the
  macOS `MAP_PRIVATE_ANON` constant (`0x1002`); the host helper uses
  `MAP_PRIVATE|MAP_ANONYMOUS` on POSIX and `VirtualAlloc` on Windows.
- **`src/ffi/libc.blood`**: removed the now-unused `pthread_jit_write_protect_np` and
  `sys_icache_invalidate` extern declarations. `package.blood` keeps the two allow-list entries
  because `tests/translate_mem_tests.blood` still declares its own `MMem` copies (see Linux
  P0-12).

Verification on this device:

```
$ blood check
ok: check
$ blood build
ok: built lysis.main -> lysis
$ blood test
ok listed=0 picked=895 executed=895 passed=895 failed=0 skipped=0 refused=0
```

`nm -u ./lysis` on macOS still shows `_pthread_jit_write_protect_np` and `_sys_icache_invalidate`
because `src/ffi/host_platform.c`'s `__APPLE__` branch calls them directly (correct); the
non-Apple branches do not reference them.
