# ELF64 loader — reference for `src/loader/elf.blood` (W1-12)

Status: reference v1 (W0-6, 2026-12-24). Audience: ELF loader + Linux runtime start-up.

Scope: statically linked and dynamically linked x86-64 Linux ELF64 binaries (`ET_EXEC` and
`ET_DYN`/PIE/shared libraries), initial stack/auxv, TLS, entry state, signal frames, vDSO.
Syscall details live in [LINUX-SYSCALLS.md](LINUX-SYSCALLS.md).

Sources: Linux UAPI `include/uapi/linux/elf.h`, `arch/x86/include/uapi/asm/elf.h`,
`arch/x86/kernel/process_64.c`/`fs/binfmt_elf.c`, SysV gABI, glibc `elf/` loader.

---

## 0. Loader contract and invariants

- The loader maps guest memory **at the guest's virtual addresses** (identity mapping, host==guest
  VA). Guest pages are host `rw-`; the translator reads code bytes as data. Never map guest code
  with host `PROT_EXEC` (Apple W^X) and never call into guest memory directly.
- All guest mappings are tracked in a VMA table (`addr`, `len`, guest `prot`, `flags`) so
  `mprotect`, `munmap`, `mremap`, `mmap(MAP_FIXED)` and `brk` can be emulated with sub-host-page
  granularity (guest `AT_PAGESZ` is 4096; Apple Silicon host pages are 16 KiB).
- The loader is a pure data mapper: it does not execute guest code. Initial registers are set by
  the runtime (`runtime/exec.blood`) before entering the translator at the guest entry point.
- A fresh load uses a fresh guest address space (region reservations released on `execve`).

---

## 1. ELF64 header (`Elf64_Ehdr`, 64 bytes)

| off | size | field | notes |
|---:|---:|---|---|
| 0 | 16 | e_ident | `\x7fELF`; EI_CLASS=2 (64-bit); EI_DATA=1 (LSB); EI_VERSION=1; EI_OSABI (0 SysV, 3 GNU/Linux); EI_ABIVERSION; padding |
| 16 | 2 | e_type | ET_NONE 0, ET_REL 1, **ET_EXEC 2**, **ET_DYN 3**, ET_CORE 4 |
| 18 | 2 | e_machine | **EM_X86_64 62**; reject everything else (`EM_AARCH64=183` is the host, not a guest) |
| 20 | 4 | e_version | 1 |
| 24 | 8 | e_entry | entry VA (or RVA for ET_DYN; add load bias) |
| 32 | 8 | e_phoff | program header table file offset |
| 40 | 8 | e_shoff | section headers (ignore at runtime; useful for tooling) |
| 48 | 4 | e_flags | 0 on x86-64 |
| 52 | 2 | e_ehsize | 64 |
| 54 | 2 | e_phentsize | 56 |
| 56 | 2 | e_phnum | entry count; `> 0xffff` means real count is in section 0 sh_info (rare) |
| 58 | 2 | e_shentsize | 64 |
| 60 | 2 | e_shnum | |
| 62 | 2 | e_shstrndx | |

Validation: magic, class=2, data=1, machine=62, phentsize=56, `e_phnum * 56` within file.
ET_REL/ET_CORE → `ENOEXEC`. ET_DYN used as the main executable = PIE (static-pie or dynamic).
ET_DYN without PT_INTERP and with a `DT_NEEDED`/dynamic section = "static PIE" (glibc's
`rcrt1.o` self-relocates before `_start`); ET_DYN without PT_INTERP and without PT_DYNAMIC = plain
position-independent static binary.

### 1.1 Program header (`Elf64_Phdr`, 56 bytes)

| off | size | field | notes |
|---:|---:|---|---|
| 0 | 4 | p_type | see below |
| 4 | 4 | p_flags | PF_X=1, PF_W=2, PF_R=4 |
| 8 | 8 | p_offset | file offset |
| 16 | 8 | p_vaddr | guest VA (RVA for ET_DYN) |
| 24 | 8 | p_paddr | ignore |
| 32 | 8 | p_filesz | bytes present in file |
| 40 | 8 | p_memsz | bytes in memory (≥ filesz; BSS = `memsz - filesz`) |
| 48 | 8 | p_align | 0/1 = no constraint; else power of two; must satisfy `p_vaddr % align == p_offset % align` for PT_LOAD |

`p_type` values:

```
PT_NULL 0, PT_LOAD 1, PT_DYNAMIC 2, PT_INTERP 3, PT_NOTE 4, PT_SHLIB 5, PT_PHDR 6, PT_TLS 7,
PT_GNU_EH_FRAME 0x6474e550, PT_GNU_STACK 0x6474e551, PT_GNU_RELRO 0x6474e552,
PT_GNU_PROPERTY 0x6474e553, PT_GNU_SFRAME 0x6474e554, PT_PAX_FLAGS 0x65041580
```

- PT_DYNAMIC: dynamic linking info (bias + p_vaddr, p_memsz).
- PT_INTERP: NUL-terminated path to the dynamic linker (`/lib64/ld-linux-x86-64.so.2`).
- PT_TLS: static TLS template (`p_vaddr`, `p_filesz`, `p_memsz`, `p_align`).
- PT_GNU_RELRO: read-only-after-reloc range; we keep it guest-writable (harmless).
- PT_GNU_STACK: `p_flags` may show PF_X; irrelevant to host stack; we always allocate guest
  stack RW with a guard page (and never execute it natively).
- PT_GNU_PROPERTY: CET/IBT notes (ignore; translator ignores `endbr64` and CET).
- PT_NOTE: build-id/sections; ignore.

---

## 2. Mapping PT_LOAD segments

Algorithm:

1. Collect all PT_LOAD segments. Compute `min_vaddr = min(align_down(p_vaddr, 4096))`,
   `max_vaddr = max(align_up(p_vaddr + p_memsz, 4096))` (page size 4096 for computations; actual
   host mapping rounds to 16 KiB but we reserve page-aligned *host* pages).
2. Choose the **load bias** `bias`:
   - `ET_EXEC`: `bias = 0`. Every segment must map at exactly `p_vaddr` (`MAP_FIXED`). Verify no
     range collides with lysis's own host process mappings or already-reserved guest regions. If
     it collides, fail cleanly with `ENOMEM`/`EEXEC`.
   - `ET_DYN`: pick a base address `base` for `min_vaddr` (e.g. `0x0000_5555_5554_0000`-like
     randomized/stable region below the host heap; check the VMA table and host `mincore`/`mmap`
     result). Set `bias = base - min_vaddr` so `p_vaddr + bias` is where the first page lands.
     For shared libraries loaded later by our own loader (if any), pick separate bases per DSO.
   - Align base to `max(4096, max p_align)` when `max p_align` is a power of two up to 2 MiB
     (x86-64 toolchains often emit `p_align=0x1000` or `0x200000`); overallocate if the host
     requires 16 KiB alignment.
3. Reserve the whole span `[align_down(min_vaddr) + bias, align_up(max_vaddr) + bias)` with one
   anonymous host mapping, RW, zero-filled, at the exact address (`MAP_FIXED`). This:
   - makes the ELF file offsets irrelevant to page mapping (no file-backed mapping needed),
   - gives zeroed BSS for free,
   - handles segments that share a page.
   Reserve `12` guard bytes? no; migration: when `min_vaddr` is 0 (PIE), the first page is
   usually `p_vaddr=0` and must not be mapped at address 0 — bias keeps it away from 0.
4. For each PT_LOAD, copy `p_filesz` bytes from file offset `p_offset` to `bias + p_vaddr`
   (one `pread` per segment, or read the whole file once into a scratch buffer and `memcpy`).
   Then zero `[p_vaddr + p_filesz, p_vaddr + p_memsz)` explicitly (it is already zero from the
   anonymous reservation; explicit zero protects against overlaps).
5. Record one VMA per PT_LOAD: `{ start = bias+align_down(p_vaddr,4096),
   end = bias+align_up(p_vaddr+p_memsz,4096), prot = p_flags converted (PF_R→1, PF_W→2, PF_X→4) }`.
   Guest code pages are host RW; guest `prot` is bookkeeping for `mprotect` emulation / introspection.
6. Entry point = `bias + e_entry`. Ensure it lies in a PT_LOAD with PF_X.
7. `AT_PHDR`:
   - if a PT_PHDR exists: `AT_PHDR = bias + pt_phdr.p_vaddr`;
   - else if the first PT_LOAD covers file offset `e_phoff`: `AT_PHDR = bias + e_phoff`
     (this is what the Linux kernel does for normal binaries).
8. **Zeroing edge case**: `p_filesz == 0` (pure BSS segment, e.g. `.bss` only) → just reserve/zero.
9. **Large PIE / collision handling**: if the chosen PIE base collides, try up to N candidates;
   `fail .OutOfMemory` if none.

Notes:
- Linux enforces `p_vaddr % p_align == p_offset % p_align` for PT_LOAD with `p_align >= 4096`;
  we only need `min_vaddr` page alignment. Keep the check for malformed binaries (reject with
  `EINVAL`/`ENOEXEC`).
- Segment permissions later matter only for `mprotect`/`/proc` style queries; a guest that tries
  to self-modify code works because everything is host-writable.
- Do not touch `e_shoff`; strip/debug sections are ignored.

### 2.1 ET_EXEC vs ET_DYN summary

| | ET_EXEC | ET_DYN (PIE main) | ET_DYN (shared object) |
|---|---|---|---|
| bias | 0 (fixed addresses) | chosen base (random or fixed) | chosen per-object |
| relocations | usually none (static), or dynamic with ld.so | R_X86_64_RELATIVE etc. | same |
| entry | `e_entry` | `bias + e_entry` | DllMain equivalent: `DT_INIT`/init arrays on load |
| ASLR | N/A | randomize base if we want (same as guest ASLR) | randomize |
| PT_INTERP | optional (dynamic) | usually present (dynamic PIE) | dynamic ld.so is the object itself |
| `AT_BASE` | 0 | ld.so base if interpreter | n/a |

For a PIE main with PT_INTERP: load ld.so first/after at its own bias; set `AT_BASE = ldsof_bias`,
entry point = ld.so's entry. ld.so will find the main executable through `AT_PHDR`/`AT_PHNUM` and
`AT_ENTRY` and perform its own relocations (including `R_X86_64_RELATIVE` in the main executable)
before jumping to `AT_ENTRY`.

---

## 3. PT_INTERP / dynamic linking plan

### 3.1 Recommended path: run the real ld.so as a guest

1. Read PT_INTERP string (e.g. `/lib64/ld-linux-x86-64.so.2`). Resolve through the guest
   path resolver:
   - guest root prefix (`LYSIS_ROOT`, optional),
   - standard dirs: `/lib/x86_64-linux-gnu`, `/usr/lib/x86_64-linux-gnu`, `/lib64`, `/usr/lib64`,
     plus a host directory containing the x86-64 rootfs (`rootfs/` in the lysis distribution),
   - for development, the host's own paths only if they contain x86-64 ELF.
2. Load ld.so with the same PT_LOAD algorithm (ET_DYN, bias chosen freely). Record its base.
3. Build auxv with `AT_BASE = ld.so bias`, `AT_ENTRY = main entry`, `AT_PHDR/AT_PHNUM/AT_PHENT`
   for the **main** executable's program headers (ld.so reads its own ELF from the DSO it was
   loaded from, not from auxv).
4. Set initial registers: RIP = `ld.so entry + bias`, RSP = initial stack (argc/argv/envp/auxv),
   RDX = 0. Run the translator.
5. ld.so opens libraries (`openat`/`read`/`pread64`/`mmap`/`mprotect`/`fstat`), checks
   `r_debug`/`DT_DEBUG`, relocates, sets up TLS (`arch_prctl(ARCH_SET_FS)`), runs init arrays,
   then jumps to `AT_ENTRY`.
6. Required syscalls ld.so uses (all covered by LINUX-SYSCALLS.md): `openat`, `read`, `pread64`,
   `close`, `mmap`, `mprotect`, `munmap`, `brk`, `fstat`/`newfstatat`, `readlinkat`, `access`,
   `getcwd`, `getuid`/`geteuid`/`getgid`/`getegid`, `uname`, `getrandom`, `arch_prctl`,
   `set_tid_address`, `set_robust_list`, `rseq` (ENOSYS ok), `prlimit64`, `futex`,
   `clock_gettime`, `rt_sigaction`/`rt_sigprocmask` (some builds), `getpid`.
7. Library search: ld.so uses `DT_RUNPATH`/`DT_RPATH`, `LD_LIBRARY_PATH` (we should **not**
   forward the host's `LD_LIBRARY_PATH`), `ld.so.cache`. Without a guest `/etc/ld.so.cache`,
   ld.so probes default dirs compiled in (`/lib/x86_64-linux-gnu`, `/usr/lib/x86_64-linux-gnu`,
   `/lib`, `/usr/lib`) through our `openat`. Provide a `rootfs/` with the needed glibc/libm/etc.
   (Debian/Ubuntu `libc6` arm64 files for x86-64: `libc.so.6`, `ld-linux-x86-64.so.2`) or implement
   `/etc/ld.so.cache` generation for our rootfs. Also support `LD_LIBRARY_PATH` from the guest
   env (the guest sets it itself).
8. ld.so uses `SYS_arch_prctl` to set FS to its own TLS during startup; our bridge stores it in
   `Cpu.fs_base`. It also expects `arch_prctl(ARCH_GET_FS)` to work.
9. ld.so does CPUID feature detection. The translator's CPUID emulation must expose a
   consistent x86-64 feature set (at minimum SSE2 baseline; AVX/AVX2/BMI/AES only if the
   translator supports them). Recommended: report `GenuineIntel`, family 6, model `0x9E`
   (generic), max leaf 7, features = SSE,SSE2,SSE3,SSSE3,SSE4.1,SSE4.2,AVX,AVX2,POPCNT,BMI1,BMI2
   once those lowering paths exist, and no CET/XSAVE beyond what the runtime models.
10. `ld.so` writes to the GOT of loaded objects with host stores during its own guest execution;
    all mapped memory is guest-writable, so this works.

### 3.2 Fallback path: a mini-ld.so in Blood (only if real ld.so is untenable)

If running glibc's ld.so under the translator proves too demanding at the start, implement
relocation of simple `ET_DYN` + `DT_NEEDED` graphs ourselves:
- read `DT_STRTAB`, `DT_SYMTAB`, `DT_HASH`/`DT_GNU_HASH`, `DT_RELA`, `DT_RELASZ`, `DT_JMPREL`,
  `DT_PLTRELSZ`, `DT_INIT_ARRAY`, `DT_INIT_ARRAYSZ`, `DT_INIT`, `DT_FLAGS_1`.
- symbol lookup: GNU hash table (faster, and present on modern glibc) + SysV hash fallback;
  bound = GLOBAL (1) or WEAK (2); skip UNDEF (`st_shndx == 0`); strong overrides weak; first
  definition wins order.
- eager relocation of `R_X86_64_RELATIVE` (8), `GLOB_DAT` (6), `JUMP_SLOT` (7), `64` (1),
  `IRELATIVE` (37), `COPY` (5), `TPOFF64` (18)/`DTPMOD64` (16)/`DTPOFF64` (17) for TLS.
- run `DT_INIT` then `DT_INIT_ARRAY` entries; run `DT_FINI_ARRAY`/`DT_FINI` at exit.
- symbol versioning (`DT_VERSYM`, `DT_VERNEED`) is needed for real glibc; that is why the real
  ld.so path is strongly preferred. Use this fallback only for freestanding/minimal libc
  (musl is static-friendly; SDL2/OpenGL games are typically glibc).

### 3.3 `PT_DYNAMIC` (Elf64_Dyn: 16 bytes, `{ i64 d_tag; u64 d_val; }`)

Values:
```
DT_NULL 0, DT_NEEDED 1, DT_PLTRELSZ 2, DT_PLTGOT 3, DT_HASH 4, DT_STRTAB 5, DT_SYMTAB 6,
DT_RELA 7, DT_RELASZ 8, DT_RELAENT 9, DT_STRSZ 10, DT_SYMENT 11, DT_INIT 12, DT_FINI 13,
DT_SONAME 14, DT_RPATH 15, DT_SYMBOLIC 16, DT_REL 17, DT_RELSZ 18, DT_RELENT 19, DT_PLTREL 20,
DT_DEBUG 21, DT_TEXTREL 22, DT_JMPREL 23, DT_BIND_NOW 24, DT_INIT_ARRAY 25, DT_FINI_ARRAY 26,
DT_INIT_ARRAYSZ 27, DT_FINI_ARRAYSZ 28, DT_RUNPATH 29, DT_FLAGS 30, DT_PREINIT_ARRAY 32,
DT_PREINIT_ARRAYSZ 33, DT_SYMTAB_SHNDX 34, DT_RELRSZ 35, DT_RELR 36, DT_RELRENT 37,
DT_GNU_HASH 0x6ffffef5, DT_VERSYM 0x6ffffff0, DT_RELACOUNT 0x6ffffff9, DT_FLAGS_1 0x6ffffffb,
DT_VERDEF 0x6ffffffc, DT_VERDEFNUM 0x6ffffffd, DT_VERNEED 0x6ffffffe, DT_VERNEEDNUM 0x6fffffff
```
`DT_*` values are RVAs relative to the load bias for pointers (STRTAB, SYMTAB, RELA, JMPREL,
INIT, INIT_ARRAY, GNU_HASH, ...), not absolute. `DT_FLAGS` bits: `DF_ORIGIN 0x1`, `DF_SYMBOLIC 0x2`,
`DF_TEXTREL 0x4`, `DF_BIND_NOW 0x8`, `DF_STATIC_TLS 0x10`. `DT_FLAGS_1` bits: `DF_1_NOW 0x1`,
`DF_1_GLOBAL 0x2`, `DF_1_GROUP 0x4`, `DF_1_PIE 0x08000000`.

### 3.4 Symbols and relocations (for the mini-ld.so and for inspection)

`Elf64_Sym` (24 bytes): `st_name u32 @0` (string table offset), `st_info u8 @4`
(bind = `st_info>>4`: LOCAL 0, GLOBAL 1, WEAK 2, GNU_UNIQUE 10; type = `st_info & 0xf`:
NOTYPE 0, OBJECT 1, FUNC 2, SECTION 3, FILE 4, COMMON 5, TLS 6, GNU_IFUNC 10), `st_other u8 @5`
(visibility: low 2 bits: DEFAULT 0, INTERNAL 1, HIDDEN 2, PROTECTED 3), `st_shndx u16 @6`
(0 = UND, 0xfff1 = ABS, 0xfff2 = COMMON), `st_value u64 @8`, `st_size u64 @16`.

`Elf64_Rela` (24 bytes): `r_offset u64 @0`, `r_info u64 @8` (symbol = `r_info >> 32`,
type = `r_info & 0xffffffff`), `r_addend i64 @16`.
`Elf64_Rel` (16 bytes): `r_offset u64 @0`, `r_info u64 @8` (addend stored in place).

x86-64 relocation types:
```
R_X86_64_NONE 0, 64 1, PC32 2, GOT32 3, PLT32 4, COPY 5, GLOB_DAT 6, JUMP_SLOT 7, RELATIVE 8,
GOTPCREL 9, 32 10, 32S 11, 16 12, PC16 13, 8 14, PC8 15, DTPMOD64 16, DTPOFF64 17, TPOFF64 18,
TLSGD 19, TLSLD 20, DTPOFF32 21, GOTTPOFF 22, TPOFF32 23, PC64 24, GOTOFF64 25, GOTPC32 26,
GOT64 27, GOTPCREL64 28, GOTPC64 29, GOTPLT64 30, PLTOFF64 31, SIZE32 32, SIZE64 33,
GOTPC32_TLSDESC 34, TLSDESC_CALL 35, TLSDESC 36, IRELATIVE 37, RELATIVE64 38,
GOTPCRELX 41, REX_GOTPCRELX 42
```
Formulas (`B` = load bias, `S` = symbol address, `A` = addend, `P` = `B + r_offset`):
- `R_X86_64_RELATIVE`: `*(u64*)P = B + A`
- `R_X86_64_GLOB_DAT`, `R_X86_64_JUMP_SLOT`: `*(u64*)P = S`
- `R_X86_64_64`: `*(u64*)P = S + A`
- `R_X86_64_PC32`/`PLT32`: `*(i32*)P = S + A - P`
- `R_X86_64_COPY`: `memcpy(P, S, sym.st_size)` (only for copy relocations in the main exe)
- `R_X86_64_IRELATIVE`: `*(u64*)P = call(resolver=B+A)()` — resolver is guest code; must run
  through the translator before jumping to the program entry.
- `R_X86_64_TPOFF64`: `*(u64*)P = S + A - T` where `T` is such that TLS offsets are negative
  from the thread pointer (initial-exec).
- `R_X86_64_DTPMOD64`: `*(u64*)P = module_id` (1 for the main executable, increasing ids for DSOs).
- `R_X86_64_DTPOFF64`: `*(u64*)P = S + A` (offset inside module TLS block).
- `R_X86_64_TLSDESC`: 16-byte descriptor (`resolver fn`, `arg`); general-dynamic; handled by
  glibc's ld.so normally.
- `R_X86_64_GOTPCRELX`/`REX_GOTPCRELX`: linker-relaxable forms normally already relaxed by lld;
  if seen, treat as `GOTPCREL`.

**RELR (`DT_RELR`)**: packed relative relocations used by lld/glibc's `-z pack-relative-relocs`.
Format: array of `u64` words: an even-indexed word is a base address (RVA), the following word is
a bitmap where bit `i` means "add bias to the u64 at base + 8*i" (addend is stored in place),
followed by further bitmap words until a zero word terminates the block, and a zero address word
terminates the table. `DT_RELRENT` is 8. Apply as `*(u64*)addr += B`. Needed for modern
Debian/Ubuntu glibc's `libc.so.6` if that path is used; ld.so handles it itself in the
recommended path.

---

## 4. Initial stack layout and auxv

Linux x86-64 process entry: RSP points at `argc`. The initial stack from high to low:

```
top of guest stack (16-byte aligned)
  16 random bytes                       (AT_RANDOM target)
  execfn string (NUL)                   (AT_EXECFN target)
  "x86_64" string (NUL)                 (AT_PLATFORM target)
  env strings "K=V\0" ...
  argv strings "arg\0" ...
  [0..7 bytes padding for 16-byte alignment of the pointer block]
  AT_NULL (0), 0
  ... auxv pairs (key,value) ...
  NULL                                  (envp terminator)
  envp[0..] pointers
  NULL                                  (argv terminator)
  argv[0..] pointers
  argc (u64)                            ← RSP
```

- Requirement: RSP % 16 == 0 at entry (Linux x86-64 guarantees 16-byte alignment).
- `argv[0]` = invoked path; `argv[1..]` = remaining arguments; `envp` = environment (copy from
  host but filter `LYSIS_*` and host-only vars; always pass `LD_LIBRARY_PATH` only if the guest
  itself set it; optionally set nothing).
- Add a non-guarded page at the top of the guest stack with the strings; the stack grows down.
  Reserve e.g. 8 MiB (guest stack), map RW with a 1-page `PROT_NONE` guard at the bottom (host
  guard can be a host `mprotect(PROT_NONE)` page; that's fine — host stack is separate).
- Linux also places `argv`/`envp`/auxv right below the strings; keep everything in the same
  top region so the guest can read strings via pointers near the stack.

### 4.1 Auxv keys

```
AT_NULL 0            (terminator)
AT_IGNORE 1
AT_EXECFD 2
AT_PHDR 3            program headers of the main executable (bias + phdr VA)
AT_PHENT 4           56
AT_PHNUM 5           e_phnum
AT_PAGESZ 6          4096 (report 4096 even on 16 KiB host pages!)
AT_BASE 7            ld.so load bias (0 if no interpreter)
AT_FLAGS 8           0
AT_ENTRY 9           main executable entry (bias + e_entry)
AT_NOTELF 10         0
AT_UID 11 / AT_EUID 12 / AT_GID 13 / AT_EGID 14   host values
AT_PLATFORM 15       pointer to "x86_64"
AT_HWCAP 16          x86 CPUID feature bits (see below); glibc x86-64 mostly uses CPUID
AT_CLKTCK 17         100
AT_SECURE 23         0
AT_BASE_PLATFORM 24  "x86_64"
AT_RANDOM 25         pointer to 16 random bytes
AT_HWCAP2 26         0
AT_RSEQ_FEATURE_SIZE 27  0 (static-only in glibc; omit)
AT_RSEQ_ALIGN 28     0
AT_EXECFN 31         pointer to the executable path string
AT_SYSINFO 32        (x86-64: not used)
AT_SYSINFO_EHDR 33   vDSO base (omit for no-vDSO, see §7)
AT_MINSIGSTKSZ 51    2048 (optional)
```

`AT_HWCAP` value on x86-64 is the CPUID(1).EDX bitmask mostly: FPU 0x1, VME 0x2, DE 0x4, PSE 0x8,
TSC 0x10, MSR 0x20, PAE 0x40, MCE 0x80, CX8 0x100, APIC 0x200, SEP 0x800, MTRR 0x1000, PGE 0x2000,
MCA 0x4000, CMOV 0x8000, PAT 0x10000, PSE36 0x20000, PSN 0x40000, CLFSH 0x80000, DS 0x200000,
ACPI 0x400000, MMX 0x800000, FXSR 0x1000000, SSE 0x2000000, SSE2 0x4000000, SS 0x8000000,
HTT 0x10000000, TM 0x20000000, PBE 0x80000000. A sane minimal mask for a generic x86-64-v2
runtime: `0x078bfbff` (all of the above 32-bit CPUID features) plus what our translator supports.
x86-64 glibc runs `CPUID` itself and selects `ifunc` implementations from it, so the CPUID
emulation in the translator is the authority; keep both consistent.

### 4.2 Initial register state at entry

| reg | value |
|---|---|
| RIP | entry (loader `e_entry + bias`, or ld.so entry when PT_INTERP) |
| RSP | pointer to `argc` on the initial stack (16-byte aligned) |
| RDX | 0 (function pointer to `atexit` hook; kernel sets 0 on modern Linux and glibc's `_start` ignores it) |
| RBX, RBP, RSI, RDI, R8–R15 | 0 for determinism (Linux leaves most unspecified) |
| RFLAGS | 0x202 (IF set; DF clear, CF clear) |
| FS/GS base | 0 (glibc sets FS via arch_prctl during startup) |
| XMM/YMM | zero |

The translator starts with a fresh `Cpu` in the given register state; guest stack memory is
already mapped.

---

## 5. TLS (thread-local storage)

### 5.1 What the loader must expose

- `PT_TLS` template: `p_vaddr` (template start in the loaded image), `p_filesz` (initialized
  bytes), `p_memsz` (total block including `.tbss`), `p_align`.
- The module id / TLS offset assignment is done by the dynamic linker (ld.so) or by glibc's
  static TLS setup. In the recommended "run real ld.so" design **the loader does not need to
  build TLS for dynamic binaries**: ld.so computes the DTV, allocates the static TLS block for
  the main thread, initializes it from the PT_TLS template, writes the TCB's self pointer at
  `%fs:0`, sets `%fs:0x10`/`%fs:0x18` (stack canary / pointer guard) from `AT_RANDOM`, and calls
  `arch_prctl(ARCH_SET_FS, tp)`. Our bridge simply stores the FS base in `Cpu`.
- For a **statically linked glibc** binary, glibc's `_start`/`__libc_setup_tls` does exactly the
  same via `arch_prctl(ARCH_SET_FS)` and `brk`/`mmap`; again handled by the bridge.
- For our own mini-ld.so fallback (or if we ever implement a primitive libc), we must do it:
  1. Allocate `tls_block_size = align(PT_TLS.p_memsz, PT_TLS.p_align)` bytes (plus TCB).
  2. Variant II layout (x86-64): TP points to the TCB at the **end** of the static TLS block;
     static TLS lives at `tp - tls_block_size .. tp`. Place the template so that its start is at
     `tp - align(p_memsz, p_align)`; copy `p_filesz`, zero the rest.
  3. TCB at TP: `tp[0]` = TP (self pointer); `tp[0x10]` guarded by glibc? glibc expects
     `tp+0x08` = DTV pointer, `tp+0x10` = self (for some versions — actually glibc x86-64 TCB:
     `tcbhead_t { void *tcb (0x00); void *dtv (0x08); void *self (0x10); int multiple_threads (0x18); int gscope_flag (0x1c); uintptr_t sysinfo (0x20); uintptr_t stack_guard (0x28); uintptr_t pointer_guard (0x30); ... }`).
     For pure static binaries without libc, only `%fs:0` may be needed.
  4. Relocations for static TLS: `R_X86_64_TPOFF64` → `tp_offset = (sym_vaddr within TLS) - align(p_memsz, p_align)`;
     `R_X86_64_GOTTPOFF` → GOT entry holds `tp_offset`; `R_X86_64_TLSGD`/`TLSLD`/`TLSDESC` need
     `__tls_get_addr` (provide if needed; static glibc provides its own).
- Guest FS base is per-thread (`Cpu.fs_base`). Never put the guest FS base in host `TPIDR_EL0`
  while host code runs. See LINUX-SYSCALLS.md §7.1.
- x86-64 TLS uses FS; Windows PE uses GS. Both bases live in `Cpu` and are used by the
  translator's segment-override handling.

### 5.2 Threads

Each new guest thread (`clone`/`clone3` with `CLONE_SETTLS`): `fs_base = tls` argument (glibc
passes its newly allocated TCB), own stack, own `Cpu`. glibc copies the TLS template itself for
the new thread. Our futex/set_tid_address/clone implementation owns TID bookkeeping.

---

## 6. Signal frame (`rt_sigframe`, x86-64)

The kernel builds the frame; our runtime does too when delivering a guest signal. The handler
return address is the user's restorer (`__restore_rt`, passed in `sa_restorer` because x86-64
requires SA_RESTORER; it executes `mov rax, 15; syscall` = `rt_sigreturn`).

Frame shape at the guest stack (RSP grows down, frame 16-byte aligned):

```
high addresses
┌───────────────────────────────┐
│ struct siginfo info (128 B)   │
│ struct ucontext uc            │
│   uc_flags        u64  +0     │
│   uc_link         u64  +8     │
│   uc_stack        stack_t (24) +16
│   uc_mcontext     sigcontext (256) +40
│   uc_sigmask      u64  +296   │   (kernel layout: mask after mcontext)
│   (padding to 8; __unused)    │
├───────────────────────────────┤
│ u64 pretcode (restorer addr)  │   ← RSP points here when handler starts
└───────────────────────────────┘  (and [RSP] = return address for the handler)
low addresses
```

- `struct sigcontext` offsets are in LINUX-SYSCALLS.md §5.4 (`r8..r15, rdi, rsi, rbp, rbx, rdx,
  rax, rcx, rsp @120?, rip @128, eflags @136, cs @144, ... fpstate @192`). Note the table there:
  verify with a compiled guest against real Linux; the critical fields for `rt_sigreturn` are
  all 17 GPRs, `rip`, `eflags`, and `uc_sigmask`.
- `siginfo_t` (x86-64 Linux, 128 bytes): `si_signo i32 @0`, `si_errno i32 @4`, `si_code i32 @8`,
  then union: for `SI_USER`/`tgkill`: `si_pid i32 @16`, `si_uid u32 @20`,
  `si_value` etc.; for faults: `si_addr u64 @16` (`SEGV_MAPERR=1`, `SEGV_ACCERR=2`). Darwin host
  `siginfo` differs (si_signo, si_errno, si_code, si_pid, si_uid, si_status, si_addr, ...) —
  translate fields explicitly.
- Handler entry state: RIP = handler, RDI = signo, RSI = &info (inside frame), RDX = &uc,
  RSP = frame base (so handler returns via `pretcode`), RAX = 0, RFLAGS = 0x202.
- Mask: old mask saved in `uc_sigmask`; new mask = old | (1 << (signo-1)) unless SA_NODEFER.
- `SA_ONSTACK`: frame goes on the guest `sigaltstack` region.
- `rt_sigreturn` reads the frame back from the current RSP (the kernel derives the frame pointer
  from the user RSP at the syscall site: `frame = rsp - 8` because RSP points at `pretcode` and the
  restorer executes a syscall from within that address; keep this layout exact and verify with a
  guest test in Docker).
- Also emulate x86-64 `raise()` (glibc uses `tgkill`) and `kill(getpid(), sig)`.

The translator must be able to resume a guest at a handler entry with **any** register state
(including an arbitrary RIP), because the handler is ordinary guest code selected by the kernel.
Design the executor entry (`run_guest_at(cpu, rip)`) to handle that, not just the initial entry.

---

## 7. vDSO handling

Pointers: `AT_SYSINFO_EHDR (33)` gives the vDSO ELF base; glibc parses it looking for
`__vdso_clock_gettime`, `__vdso_gettimeofday`, `__vdso_time`, `__vdso_getcpu`,
`__vdso_clock_getres` (and `__vdso_getrandom` on some builds). If `AT_SYSINFO_EHDR` is absent,
glibc uses the real syscalls (`clock_gettime` etc.) — all implemented by the bridge.

- **v0**: omit `AT_SYSINFO_EHDR`. This is fully supported by glibc ≥ 2.34 and avoids mapping an
  ELF inside the ELF loader.
- **If a guest crashes expecting a vDSO** (old binaries or custom code reading auxv): build a
  minimal synthetic vDSO:
  - an ELF64 ET_DYN image of one page, mapped RWX? (host RW only), at a fixed guest address;
  - `.dynsym`/`.dynstr`/`.gnu.hash`/`PT_DYNAMIC` enough for glibc's `_dl_vdso_vsym`
    (it looks up symbols in the vDSO's own DT_SYMTAB via the normal symbol lookup);
  - each function is a tiny guest stub: `mov eax, <syscall_nr>; syscall; ret` (clock_gettime 228,
    gettimeofday 96, time 201, getcpu 309, clock_getres 229, getrandom 318), so it executes
    through the normal translator path and hits our bridge;
  - `AT_SYSINFO_EHDR = vdso_base`.
- The vDSO is not a loadable module for `dl_iterate_phdr` (it is reported separately by glibc
  from auxv).

---

## 8. Dynamic loader behaviours to keep in mind (gotchas)

1. **`AT_PAGESZ` = 4096** even though Apple Silicon pages are 16 KiB. Guest `mmap`/`mprotect`
   must accept 4 KiB-aligned addresses and lengths and round internally; keep VMAs at 4 KiB
   granularity.
2. **glibc startup syscalls that can fail** (make sure the failure is clean):
   `rseq` → `-ENOSYS` is fine (glibc 2.35+); `clone3` → `-ENOSYS` falls back to `clone`;
   `membarrier` → `-ENOSYS`; `prctl(PR_SET_VMA)` → ignore; `mlock2` → `-ENOSYS`; `statx` →
   implement or `-ENOSYS` (glibc falls back to `fstatat`); `getrandom` must work (or glibc dies
   before `main`).
3. **CPU features**: guest glibc runs `CPUID` for `ifunc` dispatch (memcpy SSE2/AVX2 variants).
   The translator must implement CPUID consistently with the ISA it actually supports, and
   the emulated feature bits must not promise instructions that lower incorrectly. Start with
   SSE2-only CPUID and add AVX2 when the lowering is ready; `GLIBC_TUNABLES=glibc.cpu.hwcaps=-AVX2,...`
   can force baseline variants in tests.
4. **Initial stack strings**: `AT_PLATFORM` must be exactly `"x86_64"`; `AT_EXECFN` is used by
   glibc for `/proc/self/exe` fallback; `AT_RANDOM` 16 bytes must be random (stack canary).
5. **ELF file on disk / `/proc/self/exe`**: some programs open `/proc/self/exe` (e.g. to find
   resources or to re-exec). Either implement a synthetic `/proc` path resolver that returns
   the main ELF file fd, or ensure the original path is accessible via our path resolver.
   `readlink("/proc/self/exe")` should return the original absolute path.
6. **`brk` vs `mmap` heap**: glibc's malloc uses `brk` (emulated arena) and `mmap` for large
   allocations. Both must work before `main`.
7. **Relocation ordering for dynamic binaries** is ld.so's job; don't pre-relocate when
   PT_INTERP is present (double relocation breaks PIE). Only the mini-ld.so path applies
   relocations itself (and must skip `DT_DEBUG`).
8. **Static PIE** (`ET_DYN` with no PT_INTERP, has `PT_DYNAMIC` with `DT_RELA` and `DT_RELR`):
   its `_start` is `rcrt1.o` which self-relocates before anything else, using `AT_PHDR` and
   `AT_PHNUM`. So we only need to map it at a bias and set `AT_PHDR` correctly; it relocates
   itself. Test with `clang --target=x86_64-linux-gnu -static-pie`.
9. **`PT_GNU_RELRO`**: leave writable; if we ever mprotect guest pages, host 16 KiB pages
   would round the RELRO region and could take away write access from adjacent data.
10. **Stack size**: default guest stack 8 MiB (mirror `ulimit -s`); `getrlimit(RLIMIT_STACK)` should
    report 8 MiB so pthread/glibc sizes agree. `pthread_create` stacks: glibc asks for 8 MiB
    mappings via mmap.

---

## 9. Loader test plan

1. Static freestanding x86-64 ELF (clang `--target=x86_64-linux-gnu -nostdlib -static`) that
   writes "hello" via syscall and exits 42. Verify exit code and output on the macOS host.
2. Static glibc hello world (`clang --target=x86_64-linux-gnu -static` with a Debian x86-64
   sysroot, or Docker `gcc -static`) to exercise TLS/`arch_prctl`, `brk`, `set_tid_address`,
   `getrandom`, `uname`, `utsname`, `write`, `exit_group`.
3. Static PIE (`-static-pie`) to exercise ET_DYN self-relocation.
4. Dynamic PIE with PT_INTERP under Docker to capture expected output, then under lysis
   (requires ld.so + libc rootfs) to exercise `openat`/`mmap`/`mprotect`/relocations.
5. `printf`/`malloc`/`pthread_create`/`sin` dynamic program (Gate G2.1).
6. Signal test: `signal(SIGUSR1, handler); raise(SIGUSR1);` check the handler runs and returns.

---

## 10. Blood data-model sketch

```
pub struct ElfHeader { e_type: u16, e_machine: u16, e_entry: u64, e_phoff: u64, e_phentsize: u16, e_phnum: u16, ... }
pub struct Phdr { p_type: u32, p_flags: u32, p_offset: u64, p_vaddr: u64, p_filesz: u64, p_memsz: u64, p_align: u64 }
pub struct Segment { ph: Phdr, guest_start: u64, guest_end: u64, bias: u64 }
pub struct ElfImage {
  bias: u64,
  entry: u64,
  phdr_va: u64,
  phnum: u16,
  interp: Option<str>,
  tls: Option<TlsTemplate>,
  dynamic: Option<DynamicInfo>,
  segments: Vec<Segment>,
}
pub struct LoadedImage { base: u64, entry: u64, phdr: u64, phnum: u16, path: str, image: ElfImage }
```

`fn load_elf(path: str, args: [str], env: [str], opts: LoadOptions) -> LoadedImage fails { LoadError }`
returns a `LoadedImage` plus the built initial stack pointer (`build_initial_stack(...) -> u64`
returns the new RSP). The runtime then constructs `Cpu` from §4.2 and calls
`exec.run(cpu, entry)`.

---

## 11. Position-independent builds and the low-vaddr ET_EXEC limitation

macOS arm64 keeps a `__PAGEZERO` guard region covering the first 4 GiB of the address space:
`mach_vm_map` returns `KERN_NO_SPACE` and `mmap(MAP_FIXED)` fails `ENOMEM` for any guest
address below `0x1_0000_0000`. A default `clang --target=x86_64-linux-gnu -static` link is an
`ET_EXEC` image based at `0x200000`, so the loader cannot map it where it was linked. It
relocates the image to a high base (`map_exec_bias`, candidates `0x8_0000_0000`,
`0x1000_0000_0000`, `0x5555_5554_0000`, `0x7F00_0000_0000`) and reports the `bias`, and
`relocate_exec_pointers` rebases aligned qwords in writable segments that point back into
the image. That only fixes **data** pointers: absolute addresses embedded in **code**
(e.g. `movl $0x202580, %ecx` from non-PIC codegen) still target the low address and cannot
hold a >4 GiB biased address in a 32-bit immediate. The x86-64 translator does not rewrite
those 64-bit/32-bit absolute immediates (`mov r64, imm64`, `C7 /0` disp/immediates); doing so
is a translate-seam change, so the loader's answer is to require PIC/PIE builds.

### Building the corpus and benchmarks as static PIE

`tools/cross/cross_build.sh` and `tools/bench/build.sh` now link every x86-64 ELF with
`-fPIE -Wl,-pie -static` (clang `--target=x86_64-linux-gnu -nostdlib -ffreestanding -fuse-ld=lld`),
which produces an `ET_DYN` static PIE with all code addressing RIP-relative. Rebuild with
`tools/oracle/run_diff.sh --kernels --build` (or `tools/bench/run.sh --rebuild`). The qemu
oracle confirms the rebuilt corpus still matches `tests/differential/expected/*.{out,rc}`.

### ET_DYN mapping and self-relocation (`pick_pie_base` / `map_pie`)

`load_elf_bytes` maps `ET_DYN` at the first free candidate base (`0x5555_5554_0000`, ...) via
`map_pie`, adding `bias` to `e_entry`, `AT_PHDR`, `AT_ENTRY`, `AT_BASE`, TLS, and the mapped
bounds. Static PIE linked with `-nostdlib` carries `PT_DYNAMIC` with `DT_RELA`
`R_X86_64_RELATIVE` records (and potentially `DT_RELR`), e.g. a `const` function-pointer
table. Two layers handle them:

1. **Loader (`apply_relocations`)** parses `PT_DYNAMIC`, reads `DT_RELA`/`DT_RELASZ`/`DT_RELAENT`
   and `DT_RELR`/`DT_RELRSZ`, and applies `R_X86_64_RELATIVE`/`R_X86_64_64` as
   `*(bias + r_offset) = bias + r_addend` plus the DT_RELR bitmap expansion. This makes
   relocated static PIE work on hosts (and under the translator) without any guest crt.
2. **Guest startup (`tools/cross/rt.h`, `rt_pie_relocate`)** parses the ELF program headers
   from `__ehdr_start` (read with a RIP-relative `lea`; the GOT entry for `_DYNAMIC` is
   itself one of the relocations) and applies the same RELA entries before `rt_main`. Because
   the assignment is idempotent, running it after the loader's pass is harmless on lysis and
   it makes the same ELF correct on real Linux (qemu oracle).

If an ELF still needs dynamic relocations that are not `RELATIVE`/`64` (e.g. symbol-based
ones) the loader leaves them untouched; those require a dynamic symbol resolver.

### Step limit

`lysis run` accepts `--max-steps N`; with no flag (or `0`) the dispatch cap is 50 billion
blocks instead of 200 million, so long-running guests such as `bench/fib` (`fib(40)`, ~2.6B
block dispatches) can finish. `--trace` still works and shares the same cap.
