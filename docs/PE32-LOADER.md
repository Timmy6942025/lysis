# PE32+ (x86-64 Windows) loader — reference for `src/loader/pe.blood` (W1-13)

Status: reference v1 (W0-6, 2026-12-24). Audience: PE loader, TEB/PEB, SEH/exception support,
DLL loading. API surface and D3D routing live in [WIN32-SURFACE.md](WIN32-SURFACE.md).
Syscall/file/memory details live in [LINUX-SYSCALLS.md](LINUX-SYSCALLS.md) (same memory bridge).

Sources: Microsoft PE spec (`learn.microsoft.com/windows/win32/debug/pe-format`), WinNT.h
(`IMAGE_*` constants), `winternl.h` TEB/PEB declarations, ReactOS/Wine headers and
geoffchappell.com TEB/PEB offset tables (x64), x64 exception handling docs.

> **Correction to a common misconception (also in the brief):** on x64, `GS:[0x30]` is
> `TEB.Self` (the TEB's own address). The PEB pointer is at **`GS:[0x60]`** (`TEB.ProcessEnvironmentBlock`).
> (On 32-bit Windows the FS-relative offsets are `FS:[0x18]` = Self and `FS:[0x30]` = PEB; those
> are the numbers people remember.) So: GS base → TEB; TEB+0x30 → TEB; TEB+0x60 → PEB.

---

## 0. Loader contract

- A PE image is mapped at the identity guest VA (host==guest) like the ELF loader; all pages host
  RW; guest protection flags are bookkeeping only.
- Image base: prefer `OptionalHeader.ImageBase` if the whole `SizeOfImage` range is free; otherwise
  relocate (see §4). `ET_DYN`-like ASLR is optional (Windows 10+ randomizes when dynamically
  based); for game compatibility loading at preferred base is fine and simplest. For DLLs, the
  preferred base may collide with other DLLs or the EXE; relocate.
- All RVA arithmetic is `image_base + rva`. `HANDLE` for a module is its base address (what
  `GetModuleHandle`/`GetProcAddress`/`LoadLibrary` use).
- The loader never executes guest code. DLL entry points, TLS callbacks and IFUNC-like resolvers
  (none on Windows) are invoked by the runtime through the translator once it is up.
- Keep one `LoadedModule` record per image: base, size, path, entry RVA, export dir, tls dir,
  reloc dir, exception dir, PEB loader entry pointers, refcount.

---

## 1. Headers

### 1.1 DOS header (`IMAGE_DOS_HEADER`, 64 bytes)

| off | size | field | value |
|---:|---:|---|---|
| 0 | 2 | e_magic | `0x5A4D` ("MZ") |
| 2..58 | | DOS stub fields | ignore |
| 60 | 4 | e_lfanew | file offset of the NT headers (`"PE\0\0"`) |

Validation: `e_magic == "MZ"`, `e_lfanew` within file, `*(u32*)(base+e_lfanew) == 0x00004550`
(`"PE\0\0"`). A pure PE image without DOS stub (starts at `PE\0\0`) can be accepted as a
fallback.

### 1.2 COFF file header (20 bytes at `e_lfanew + 4`)

| off | size | field | notes |
|---:|---:|---|---|
| 0 | 2 | Machine | **0x8664** (AMD64). 0x014C (i386) → reject for now; 0xAA64 (ARM64) → native PE path (future) |
| 2 | 2 | NumberOfSections | |
| 4 | 4 | TimeDateStamp | |
| 8 | 4 | PointerToSymbolTable | 0 in images |
| 12 | 4 | NumberOfSymbols | 0 |
| 16 | 2 | SizeOfOptionalHeader | **240** (0xF0) for PE32+ (224 for PE32) |
| 18 | 2 | Characteristics | IMAGE_FILE_RELOCS_STRIPPED 0x0001, EXECUTABLE_IMAGE 0x0002, LARGE_ADDRESS_AWARE 0x0020, 32BIT_MACHINE 0x0100, DEBUG_STRIPPED 0x0400, DLL 0x2000 |

### 1.3 Optional header PE32+ (240 bytes at `e_lfanew + 24`)

| off | size | field | notes |
|---:|---:|---|---|
| 0 | 2 | Magic | **0x020B** (PE32+); 0x010B = PE32 (reject) |
| 2 | 1 | MajorLinkerVersion | |
| 3 | 1 | MinorLinkerVersion | |
| 4 | 4 | SizeOfCode | |
| 8 | 4 | SizeOfInitializedData | |
| 12 | 4 | SizeOfUninitializedData | |
| 16 | 4 | AddressOfEntryPoint | RVA; 0 for a resource-only DLL |
| 20 | 4 | BaseOfCode | |
| 24 | 8 | ImageBase | preferred VA (typically 0x140000000 for EXEs, 0x180000000 for DLLs with /DYNAMICBASE) |
| 32 | 4 | SectionAlignment | usually 0x1000 |
| 36 | 4 | FileAlignment | usually 0x200 |
| 40 | 2 | MajorOperatingSystemVersion | |
| 42 | 2 | MinorOperatingSystemVersion | |
| 44 | 2 | MajorImageVersion | |
| 46 | 2 | MinorImageVersion | |
| 48 | 2 | MajorSubsystemVersion | |
| 50 | 2 | MinorSubsystemVersion | |
| 52 | 4 | Win32VersionValue | 0 |
| 56 | 4 | SizeOfImage | total mapped size (multiple of SectionAlignment); reserve this |
| 60 | 4 | SizeOfHeaders | bytes of headers at offset 0 (map at ImageBase directly) |
| 64 | 4 | CheckSum | ignore |
| 68 | 2 | Subsystem | 2 = GUI, 3 = CUI, 1 = native; informational |
| 70 | 2 | DllCharacteristics | HIGH_ENTROPY_VA 0x0020, DYNAMIC_BASE 0x0040, FORCE_INTEGRITY 0x0080, NX_COMPAT 0x0100, NO_ISOLATION 0x0200, NO_SEH 0x0400, NO_BIND 0x0800, APPCONTAINER 0x1000, WDM_DRIVER 0x2000, GUARD_CF 0x4000, TERMINAL_SERVER_AWARE 0x8000 |
| 72 | 8 | SizeOfStackReserve | default 1 MiB (0x100000) |
| 80 | 8 | SizeOfStackCommit | default 4 KiB/8 KiB |
| 88 | 8 | SizeOfHeapReserve | default 1 MiB; informational (we use host heap) |
| 96 | 8 | SizeOfHeapCommit | |
| 104 | 4 | LoaderFlags | |
| 108 | 4 | NumberOfRvaAndSizes | 16 typically; clamp to 16 |
| 112 | 8×16 | DataDirectory[16] | `{ u32 VirtualAddress; u32 Size; }` each |

DataDirectory indices:
```
0  Export         1  Import        2  Resource       3  Exception (.pdata)
4  Security       5  BaseReloc     6  Debug          7  Architecture
8  GlobalPtr      9  TLS           10 LoadConfig     11 BoundImport
12 IAT            13 DelayImport   14 CLR            15 Reserved
```

Validation: machine 0x8664, magic 0x020B, `SectionAlignment >= FileAlignment`, `SizeOfImage`
covers all headers/sections, section table fits in file.

### 1.4 Section headers (`IMAGE_SECTION_HEADER`, 40 bytes, starting at `e_lfanew + 24 + SizeOfOptionalHeader`)

| off | size | field | notes |
|---:|---:|---|---|
| 0 | 8 | Name | 8-byte, may not be NUL terminated (e.g. `.text`, `.rdata`, `.data`, `.pdata`, `.reloc`, `.rsrc`, `.tls`, `.bss`, `.idata`, `.edata`, `.xdata`, `/4` COFF strings) |
| 8 | 4 | VirtualSize | actual bytes used in memory; can be < SizeOfRawData |
| 12 | 4 | VirtualAddress | RVA; rounded up to SectionAlignment in the image |
| 16 | 4 | SizeOfRawData | bytes in file (multiple of FileAlignment); may be 0 for .bss |
| 20 | 4 | PointerToRawData | file offset; 0 if no data |
| 24 | 4 | PointerToRelocations | 0 for images; only for objs |
| 28 | 4 | PointerToLinenumbers | 0 |
| 32 | 2 | NumberOfRelocations | 0 |
| 34 | 2 | NumberOfLinenumbers | 0 |
| 36 | 4 | Characteristics | flags below |

```
IMAGE_SCN_CNT_CODE               0x00000020
IMAGE_SCN_CNT_INITIALIZED_DATA   0x00000040
IMAGE_SCN_CNT_UNINITIALIZED_DATA 0x00000080
IMAGE_SCN_LNK_INFO               0x00000200
IMAGE_SCN_LNK_REMOVE             0x00000800
IMAGE_SCN_LNK_COMDAT             0x00001000
IMAGE_SCN_MEM_DISCARDABLE        0x02000000   (.reloc, .pdata often)
IMAGE_SCN_MEM_NOT_CACHED         0x04000000
IMAGE_SCN_MEM_NOT_PAGED          0x08000000
IMAGE_SCN_MEM_SHARED             0x10000000
IMAGE_SCN_MEM_EXECUTE            0x20000000
IMAGE_SCN_MEM_READ               0x40000000
IMAGE_SCN_MEM_WRITE              0x80000000
```
Typical game sections: `.text` (RX), `.rdata` (R), `.data` (RW), `.pdata` (R, exception data),
`.reloc` (R, discardable), `.rsrc` (R), `.tls` (RW), `.xdata` (R), `.bss` (RW, uninit).

---

## 2. Mapping the image

1. Allocate the image range `[base, base + align_up(SizeOfImage, 4096))` as one anonymous RW
   host mapping at `base` (preferred `ImageBase`; if unavailable, choose a new base and compute
   `delta = new_base - ImageBase` for relocations). On macOS use `mmap(addr, size, RW,
   MAP_PRIVATE|MAP_ANON|MAP_FIXED, -1, 0)` if the range is free, else pick another base.
2. Copy the headers: `SizeOfHeaders` bytes from file offset 0 to `base + 0` (do not map the file).
3. For each section:
   - destination = `base + VirtualAddress`;
   - copy `min(SizeOfRawData, VirtualSize_or_SizeOfRawData)` bytes from `PointerToRawData` when
     `PointerToRawData != 0` and `SizeOfRawData != 0`;
   - zero the remainder `[dst + copied, dst + max(VirtualSize, SizeOfRawData))` (already zero from
     the anonymous reservation; explicit zero is cheap insurance);
   - if `VirtualSize == 0`, treat mapped size as `SizeOfRawData` (old linkers);
   - record guest protection from Characteristics (RX/RW/R) for introspection only.
4. **Do not** map `.reloc` specially; it is data used by the relocation pass.
5. Reject if any section's `VirtualAddress + max(VirtualSize, SizeOfRawData)` exceeds
   `SizeOfImage` or overlaps the header improperly (overlap is tolerated: just write in order).
6. If `delta != 0`: apply base relocations (§4). If `delta != 0` and relocations are missing
   (IMAGE_FILE_RELOCS_STRIPPED or BaseReloc directory empty) → fail loading (`STATUS_CONFLICTING_ADDRESSES`).
7. Initialize TLS data (§6), then process imports (§3), delay imports (later), then run TLS
   callbacks and the entry point (EXE) or `DllMain` (DLL).
8. If `delta == 0` you can skip relocations entirely even when the directory exists.

> **Headers with RELOCS_STRIPPED**: modern MSVC produces fully relocatable images with
> `/DYNAMICBASE`; a few packers strip relocs. Preferred-base load avoids relocating those.

---

## 3. Imports (IAT resolution)

`DataDirectory[1]` (Import) points to an array of `IMAGE_IMPORT_DESCRIPTOR` (20 bytes), terminated
by an all-zero entry:

| off | size | field | notes |
|---:|---:|---|---|
| 0 | 4 | OriginalFirstThunk | RVA of Import Lookup Table (ILT) — may be 0 (use FirstThunk) |
| 4 | 4 | TimeDateStamp | 0 if not bound |
| 8 | 4 | ForwarderChain | -1 / 0 |
| 12 | 4 | Name | RVA of DLL name string (ASCII, NUL) |
| 16 | 4 | FirstThunk | RVA of IAT (Import Address Table) |

For each descriptor:
- `dll = cstr(base + Name)` (e.g. `KERNEL32.dll`, `USER32.dll`, `VCRUNTIME140.dll`, `d3d11.dll`).
  DLL names are case-insensitive; match without `.dll` too; normalize api-set names.
- thunks = OriginalFirstThunk ? base+OFT : base+FirstThunk.
- Each thunk is a `u64` (PE32+):
  - `thunk & 0x8000_0000_0000_0000` set (IMAGE_ORDINAL_FLAG64): import by **ordinal** =
    `thunk & 0xFFFF`.
  - else: **by name** — `rva = thunk & 0x7FFF_FFFF_FFFF_FFFF`; `IMAGE_IMPORT_BY_NAME` at
    `base + rva`: `Hint u16 @0`, `Name char[] @2`.
- Resolve through the Win32 registry (`WIN32-SURFACE.md`): module exports first, then our
  host-implemented API table (Blood thunks). Write the resolved function address into
  `IAT[i]` (`base + FirstThunk + 8*i`) **and** into the ILT slot if separate? No: only the IAT
  (FirstThunk array) — leave OriginalFirstThunk untouched (it stays an RVA array so tools can
  re-read it). When OFT == FirstThunk, overwriting in place would destroy lookup data; we
  already resolved all of them, so it is fine, but do the lookup pass before overwriting or
  copy to a scratch buffer.
- If a symbol is not found: Windows raises `STATUS_ENTRYPOINT_NOT_FOUND` at load time (for
  statically imported functions). Options: fail hard for missing core modules, or write a stub
  that calls our "unimplemented import" reporter the first time it executes (better for games:
  lets them start and tells us which API to implement next). Keep a list of unresolved
  `dll!name` strings in the module record and log once.
- **Bound imports / delay imports**: ignore TimeDateStamp (never trust bound IATs — always
  overwrite with real addresses). Delay import (`DataDirectory[13]`): implement later or treat
  as missing until needed (Unreal/Unity games rarely use delay load except for optional
  D3D9/D3D11 loading! Those `LoadLibrary` calls are ordinary dynamic loads, see §7).
- **Ordinal imports** are common for `WS2_32.dll` (winsock) and some D3D DLLs; keep a per-module
  ordinal→name map for our API DLLs.
- **Forwarded exports**: when resolving an import whose provider is a pure-forwarder module
  (e.g. `kernel32.dll → api-ms-win-core-...` → `ntdll.dll`), follow the forwarder string
  (`"NTDLL.RtlAllocateHeap"` = `DLL.Function` or `DLL.#Ordinal`) recursively with a depth limit.
  Our registry can short-circuit common forwards directly to implementations.

---

## 4. Base relocations (`DataDirectory[5]`, `.reloc`)

Array of blocks:
```
struct IMAGE_BASE_RELOCATION {
  u32 VirtualAddress;   // RVA of page
  u32 SizeOfBlock;      // total bytes including this 8-byte header
  u16 TypeOffset[];     // (type << 12) | offset; count = (SizeOfBlock - 8) / 2
}
```
Terminated by a block with `VirtualAddress == 0` / `SizeOfBlock == 0` (or reaching the directory
size). Types:
```
IMAGE_REL_BASED_ABSOLUTE 0   // padding, skip
IMAGE_REL_BASED_HIGH     1   // add high 16 of delta to u16 at addr (rare on x64)
IMAGE_REL_BASED_LOW      2
IMAGE_REL_BASED_HIGHLOW  3   // add 32-bit delta to u32 at addr (32-bit only)
IMAGE_REL_BASED_DIR64    10  // add 64-bit delta to u64 at (base + VirtualAddress + offset) — the only one x64 uses
```
Apply: `*(u64*)addr += delta` where `delta = actual_base - ImageBase` (two's complement). Verify
`addr` is inside the image and 8-byte aligned? (alignment not required for DIR64 but typically 8).

Note: relocations whose target is in `.reloc` itself are skipped by the linker; no special case.
TLS directory pointer fields (`StartAddressOfRawData`, `EndAddressOfRawData`, `AddressOfIndex`,
`AddressOfCallBacks`) and the exception handler RVAs are **RVAs** (not absolute), except the TLS
directory fields which MS defines as VAs — they normally have DIR64 relocs that get fixed here;
if `delta != 0` and a DIR64 entry covers them you are done.

---

## 5. Exports (EAT) — `DataDirectory[0]`

`IMAGE_EXPORT_DIRECTORY` (40 bytes):
| off | size | field |
|---:|---:|---|
| 0 | 4 | Characteristics |
| 4 | 4 | TimeDateStamp |
| 8 | 2 | MajorVersion |
| 10 | 2 | MinorVersion |
| 12 | 4 | Name RVA |
| 16 | 4 | Base (ordinal base, usually 1) |
| 20 | 4 | NumberOfFunctions (EAT entries) |
| 24 | 4 | NumberOfNames (name pointer table entries) |
| 28 | 4 | AddressOfFunctions (RVA → u32[RVA] array) |
| 32 | 4 | AddressOfNames (RVA → u32[RVA] array, ASCII names, **sorted**) |
| 36 | 4 | AddressOfNameOrdinals (RVA → u16[NumberOfNames], index into EAT — NOT the ordinal) |

Lookup by name: binary search `AddressOfNames` (strcmp ASCII), get `ordinal_index =
NameOrdinals[mid]`, then `rva = Functions[ordinal_index]`; validate `ordinal_index <
NumberOfFunctions`.
Lookup by ordinal: `index = ordinal - Base`; if index < NumberOfFunctions, `rva = Functions[index]`.
**Forwarders**: if `rva` lies inside `[ExportDirRVA, ExportDirRVA + ExportDirSize)` it is a string
`"DLL.Symbol"` or `"DLL.#123"` → resolve in that DLL. Otherwise the export address is
`base + rva` (an RVA of code/data in this image).
Implement `GetProcAddress` on top of this, plus our API registry for virtual modules.

---

## 6. TLS (`DataDirectory[9]`, `.tls`) and TLS callbacks

`IMAGE_TLS_DIRECTORY64` (40 bytes); the four pointer fields are **VAs** (preferred base + RVA in
file; relocated by DIR64 entries):
```
u64 StartAddressOfRawData;   // VA of template
u64 EndAddressOfRawData;     // VA one past template
u64 AddressOfIndex;          // VA of a u32 that loader must write with this module's TLS index
u64 AddressOfCallBacks;      // VA of a NULL-terminated array of PIMAGE_TLS_CALLBACK (u64 VAs)
u32 SizeOfZeroFill;          // extra zero-initialized bytes after the template (.tbss)
u32 Characteristics;         // alignment bits (low 4 bits = alignment hint)
```
Loader duties:
1. Assign each TLS-using module a **TLS index** (`tls_index`, start at 0, matching the loader
   order); write it to `*(u32*)AddressOfIndex`.
2. Per thread, allocate a `ThreadLocalStoragePointer` array: `u64 tls_array[tls_index_count]`.
   TEB+0x58 = pointer to that array. For each module with TLS: allocate
   `tls_block = template_size + SizeOfZeroFill` (aligned), copy template bytes, zero the tail,
   store pointer in `tls_array[index]`.
   Guest TLS access pattern (MSVC): `mov rax, gs:[0x58]; mov rax, [rax + index*8]; mov eax,
   [rax + offset]`. So TEB+0x58 must be valid and the block pointers alive.
   When the module count grows after threads started, either pre-size the array generously (e.g.
   64 slots, allocated per thread) or update each thread's array (games load many DLLs, but
   TLS-using DLLs are usually only the EXE and CRT ones).
3. `AddressOfCallbacks` points to an array of function pointers terminated by 0. Call each with
   `(hinstDLL = module base, fdwReason = DLL_PROCESS_ATTACH (1), lpvReserved = 0)` **before** the
   entry point (Windows runs them during process/thread init); for thread creation call with
   `DLL_THREAD_ATTACH (2)`, on thread exit `DLL_THREAD_DETACH (3)`, on process exit
   `DLL_PROCESS_DETACH (0)`. For a main EXE they also run with `hinstDLL = base`.
4. Static TLS in the EXE is often accessed directly without index for the main module (with
   `/MT` and static CRT) — that pattern uses `__declspec(thread)` only in DLLs; EXE TLS still
   uses the index table on Windows.
5. Erlang/Go/DirectX don't need fancy TLS; MSVC's `__declspec(thread)` and the C++ runtime use
   the pattern above. Wine implements exactly this model.

---

## 7. Exception directory and SEH (`.pdata` / `.xdata`)

**Runtime function table** (`DataDirectory[3]`, `.pdata`): array of 12-byte entries sorted by
`BeginAddress`:
```
struct IMAGE_RUNTIME_FUNCTION_ENTRY {   // RUNTIME_FUNCTION
  u32 BeginAddress;      // RVA
  u32 EndAddress;        // RVA (exclusive)
  u32 UnwindInfoAddress; // RVA of UNWIND_INFO (low bit set = indirect? on x64 low bit must be 0)
}
```
Lookup for a guest RIP: binary search `BeginAddress <= rva < EndAddress`. If not found: leaf
function (no unwind info; caller RIP is at `[rsp]`).

**UNWIND_INFO** (at `base + UnwindInfoAddress`):
```
u8 VersionAndFlags;   // version = byte & 7 (1 or 2), flags = byte >> 3
u8 SizeOfProlog;      // bytes of prolog
u8 CountOfCodes;      // number of UNWIND_CODE slots (u16 each)
u8 FrameRegisterAndOffset; // low 4 = frame register (0 = none, 1..15 = RSP? encoded with 0=None),
                           // high 4 = frame offset / 16
UNWIND_CODE Codes[CountOfCodes];  // u16 each; if CountOfCodes odd, an extra u16 pad
// if flags & (UNW_FLAG_EHANDLER | UNW_FLAG_UHANDLER):
u32 ExceptionHandler; // RVA of language-specific handler
// exception handler data (e.g., C_SCOPE_TABLE) follows
```
Flags: `UNW_FLAG_NHANDLER 0x0`, `UNW_FLAG_EHANDLER 0x1`, `UNW_FLAG_UHANDLER 0x2`,
`UNW_FLAG_CHAININFO 0x4`.
Each `UNWIND_CODE` (u16): `CodeOffset` = low byte (offset of the instruction within the prolog),
second byte: `UnwindOp` = low 4 bits, `OpInfo` = high 4 bits. OpInfo slots follow immediately
after the code slot in the array:
```
UWOP_PUSH_NONVOL     0  // push nonvolatile reg (OpInfo = reg number); 1 slot
UWOP_ALLOC_LARGE     1  // OpInfo=0: next u16 = size/8; OpInfo=1: next 2 u16 = size (3 slots total)
UWOP_ALLOC_SMALL     2  // size = OpInfo*8 + 8; 1 slot
UWOP_SET_FPREG       3  // frame pointer = RSP + FrameOffset*16
UWOP_SAVE_NONVOL     4  // OpInfo=reg; next u16 = offset/8 in current frame; 2 slots
UWOP_SAVE_NONVOL_FAR 5  // OpInfo=reg; next 2 u16 = 32-bit offset; 3 slots
UWOP_EPILOG          6  // (v2) epilog info
UWOP_SPARE_CODE      7
UWOP_SAVE_XMM128     8  // OpInfo=xmm reg; next u16 = offset/16; 2 slots
UWOP_SAVE_XMM128_FAR 9  // next 2 u16 = offset; 3 slots
UWOP_PUSH_MACHFRAME  10 // hardware interrupt frame
```
Register numbers in unwind codes follow the x64 encoding: RAX=0, RCX=1, RDX=2, RBX=3, RSP=4,
RBP=5, RSI=6, RDI=7, R8=8..R15=15.

**Language-specific handlers**:
- `__C_specific_handler` (C `__try`/`__except`/`__finally`, also used by C++ SEH-only code).
  Handler data = `C_SCOPE_TABLE`: `u32 Count;` then `Count` × `ScopeRecord { u32 BeginAddress,
  u32 EndAddress, u32 HandlerAddress, u32 JumpTarget; }` (RVAs). `HandlerAddress == 1` means
  `__finally`; otherwise an `__except` filter function returning an exception disposition
  (`EXCEPTION_EXECUTE_HANDLER=1`, `CONTINUE_SEARCH=0`, `CONTINUE_EXECUTION=-1`). If matched and
  filter returns execute, unwind to `JumpTarget` (the `__except` block) with `RSP`/`RBP`
  established as in the function's own prolog frame.
- `__CxxFrameHandler3` (x64 MSVC C++ exceptions, from `VCRUNTIME140.dll` / `ucrtbase`): handler
  data = a `FuncInfo` structure (magic `0x19930520` plus version variants `0x19930521`,
  `0x19930522`), unwind tables, `HandlerType` arrays (catch clauses are type descriptors and
  RTTI), `IPtoStateMap`, `TryBlockMap`, `UnwindMap`. This is substantial; the plan is to
  implement `__CxxFrameHandler3` + `__CxxThrowException` + `_CxxFrameHandler3` in our
  `vcruntime140`/`ucrtbase` shim faithfully against the MSVC x64 ABI (Wine's `msvcrt/except.c`
  is the reference).
- `__C_specific_handler` and `_CxxFrameHandler` are exported by `ucrtbase.dll`/`vcruntime140.dll`
  as well; games import them through the CRT.

**SEH control flow we must implement** (`src/win32/seh.blood`):
- `RtlLookupFunctionEntry(control_pc, image_base*, history*)` → walk loaded module exception dirs.
- `RtlVirtualUnwind(handler_type, image_base, pc, function_entry, context, handler_data**, 
  establisher_frame*)` → replay prolog codes and epilog to restore nonvolatile registers from
  the guest stack, update `RIP` to the return address, produce `EstablisherFrame`.
- `RtlUnwindEx(TargetFrame, TargetIp, ExceptionRecord, ReturnValue, ContextRecord, HistoryTable)`
  → perform two-pass unwinding: first pass calls handlers with ExceptionFlags=UNWINDING, second
  pass updates context and returns/jumps to TargetIp/Handler. Needed for `__finally` and
  `__except` semantics.
- `RtlRaiseException` / `RtlCaptureContext` / `RtlRestoreContext`.
- The C-level exception dispatcher (in `ntdll!KiUserExceptionDispatcher`): guest raise calls
  `RtlRaiseException`; our implementation builds `EXCEPTION_RECORD` and `CONTEXT` on the guest
  stack, then runs the table-driven dispatch loop in Blood (calling guest handlers via the
  translator until one returns `EXCEPTION_EXECUTE_HANDLER` or none handles it → `UnhandledExceptionFilter`,
  then `NtTerminateProcess`).
- **Hardware faults** (guest AV, div-by-zero, int3, illegal insn): translator traps into a
  runtime helper that constructs the guest `CONTEXT` (RIP at faulting instruction, RSP, all GPRs,
  EFLAGS, XMM) and feeds the same dispatcher with `EXCEPTION_ACCESS_VIOLATION (0xC0000005)`,
  `EXCEPTION_INT_DIVIDE_BY_ZERO (0xC0000094)`, `EXCEPTION_BREAKPOINT (0x80000003)`,
  `EXCEPTION_ILLEGAL_INSTRUCTION (0xC000001D)`, `EXCEPTION_STACK_OVERFLOW (0xC00000FD)`,
  `EXCEPTION_PRIV_INSTRUCTION (0xC0000096)`.
- `CONTEXT` x64 layout (1232 bytes; useful fields): `P1Home..P6Home` @0..48, ContextFlags @48 (0x10000B), MxCsr @52, SegCs @56, SegDs @58, SegEs @60, SegFs @62, SegGs @64, SegSs @66, EFlags @68, Dr0..Dr7 @72..112, Rax @120, Rcx @128, Rdx @136, Rbx @144, Rsp @152, Rbp @160, Rsi @168, Rdi @176, R8 @184 ... R15 @240, Rip @248, then `M128A Header[2] @256`, `Legacy VectorRegister[26] @288`, `VectorControl @1008`, ... total 0x4D0 = 1232 bytes. Verify offsets against WinNT.h before coding (they are standard).
- `EXCEPTION_RECORD` x64: `ExceptionCode u32 @0`, `ExceptionFlags u32 @4`, `ExceptionRecord* @8`, `ExceptionAddress @16`, `NumberParameters u32 @24`, pad @28, `ExceptionInformation[15] u64 @32`, size 0x98.
- Vectored exception handlers (`AddVectoredExceptionHandler`): maintain list; call before SEH.
- `SetUnhandledExceptionFilter`: called when no handler; game crash reporters rely on it (and
  usually show a dialog; default should terminate with the exception code).

**Practical priority**: implement `__C_specific_handler` first (cheap, covers C SEH and some
debugging), then `__CxxFrameHandler3` (C++ exceptions in engines/D3D helper code), then vectored
handlers. Many games never throw C++ exceptions in hot paths, but their CRT startup links the
handler symbols and may throw on file-not-found paths.

---

## 8. TEB / PEB

x64 TEB (GS base). Allocate one per guest thread (`mmap` RW, zeroed), set guest GS base for the
thread (`Cpu.gs_base`). Windows initializes the fields below; we fill the key ones and leave the
rest zero.

### 8.1 TEB (x64) key offsets

| off | size | field | our value |
|---:|---:|---|---|
| 0x00 | 8 | NT_TIB.ExceptionList | `0xFFFFFFFFFFFFFFFF` (no SEH chain; x64 uses tables, not FS:0 chains) |
| 0x08 | 8 | NT_TIB.StackBase | top of guest thread stack (exclusive) |
| 0x10 | 8 | NT_TIB.StackLimit | bottom of guest stack (mapped start) |
| 0x18 | 8 | NT_TIB.SubSystemTib | 0 |
| 0x20 | 8 | NT_TIB.FiberData/Version | 0 |
| 0x28 | 8 | NT_TIB.ArbitraryUserPointer | 0 |
| 0x30 | 8 | NT_TIB.Self | address of this TEB (GS base) |
| 0x38 | 8 | EnvironmentPointer | 0 |
| 0x40 | 8 | ClientId.UniqueProcess | guest process id |
| 0x48 | 8 | ClientId.UniqueThread | guest thread id |
| 0x50 | 8 | ActiveRpcHandle | 0 |
| 0x58 | 8 | ThreadLocalStoragePointer | pointer to this thread's `tls_array` (see §6) |
| 0x60 | 8 | ProcessEnvironmentBlock | address of the PEB |
| 0x68 | 4 | LastErrorValue | 0 (GetLastError/SetLastError → RtlGetLastWin32Error/RtlSetLastWin32Error) |
| 0x6C | 4 | CountOfOwnedCriticalSections | 0 |
| 0x70 | 8 | CsrClientThread | 0 |
| 0x78 | 8 | Win32ThreadInfo | 0 |
| 0x80 | 104 | User32Reserved[26] | 0 |
| 0xE8 | 40 | UserReserved[5] | 0 |
| 0x110 | 8 | WOW32Reserved | 0 |
| 0x118 | 4 | CurrentLocale | 0x0409 (en-US) |
| 0x11C | 4 | FpSoftwareStatusRegister | 0 |
| 0x1478 | 8 | DeallocationStack | stack allocation base (for stack overflow detection) |
| 0x1480 | 512 | TlsSlots[64] | per-thread TLS slot values (see `TlsAlloc`/`TlsSetValue`) |
| 0x1680 | 16 | TlsLinks (LIST_ENTRY) | thread list pointers (optional) |
| 0x1780 | 8 | TlsExpansionSlots | pointer to dynamically allocated expansion slots (NULL until >64 TlsAlloc) |

Also used by compilers/runtime: `0x58` TLS pointer (MSVC), `0x60` PEB (all code),
`0x68` LastError (GetLastError), `0x1480` TlsSlots (kernel32 TlsGetValue fast path),
`0x08/0x10` stack base/limit (stack probes/CRT). Guard stack overflow with a host guard page
below the guest stack; `_chkstk` (MSVC) probes pages by touching them, so stack must be mapped
downward.

### 8.2 PEB (x64) key offsets

| off | size | field | our value |
|---:|---:|---|---|
| 0x00 | 1 | InheritedAddressSpace | 0 |
| 0x01 | 1 | ReadImageFileExecOptions | 0 |
| 0x02 | 1 | BeingDebugged | **0** (games check; never set to 1 unless a debugger) |
| 0x03 | 1 | BitField | 0 |
| 0x08 | 8 | Mutant | 0 |
| 0x10 | 8 | ImageBaseAddress | main EXE base |
| 0x18 | 8 | Ldr (PEB_LDR_DATA*) | address of loader data |
| 0x20 | 8 | ProcessParameters (RTL_USER_PROCESS_PARAMETERS*) | address of params |
| 0x28 | 8 | SubSystemData | 0 |
| 0x30 | 8 | ProcessHeap | our guest heap handle (a fake heap object or `GetProcessHeap` handle) |
| 0x38 | 8 | FastPebLock | PRTL_CRITICAL_SECTION (allocate + init) |
| 0x40 | 8 | AtlThunkSListPtr | 0 |
| 0x48 | 8 | IFEOKey | 0 |
| 0x50 | 4 | CrossProcessFlags | 0 |
| 0x58 | 8 | KernelCallbackTable | 0 (user32 callback table if needed) |
| 0x68 | 8 | ApiSetMap | optional api-set schema pointer (we resolve api-sets in the registry) |
| 0x70 | 4 | TlsExpansionCounter | 0 |
| 0x78 | 8 | TlsBitmap | 0 |
| 0x80 | 8 | TlsBitmapBits[2] | 0 |
| 0xB8 | 4 | NumberOfProcessors | host CPU count (12 on the M4 Pro) |
| 0xBC | 4 | NtGlobalFlag | **0** (heap debug flags 0x70 trigger debug heap checks and crash games; keep 0) |
| 0xC0 | 8 | CriticalSectionTimeout | negative value, e.g. `0xFFFFFFFFE0000000` |
| 0xC8 | 8 | HeapSegmentReserve | 0x100000 |
| 0xD0 | 8 | HeapSegmentCommit | 0x2000 |
| 0xD8 | 8 | HeapDeCommitTotalFreeThreshold | 0x10000 |
| 0xE0 | 8 | HeapDeCommitFreeBlockThreshold | 0x1000 |
| 0xE8 | 4 | NumberOfHeaps | 1 |
| 0xEC | 4 | MaximumNumberOfHeaps | 16 |
| 0xF0 | 8 | ProcessHeaps | pointer to array of heap handles |
| 0x110 | 8 | LoaderLock | PRTL_CRITICAL_SECTION (init) |
| 0x118 | 4 | OSMajorVersion | 10 |
| 0x11C | 4 | OSMinorVersion | 0 |
| 0x120 | 2 | OSBuildNumber | e.g. 19045 (Windows 10 22H2) |
| 0x122 | 2 | OSCSDVersion | 0 |
| 0x124 | 4 | OSPlatformId | 2 (VER_PLATFORM_WIN32_NT) |
| 0x128 | 4 | ImageSubsystem | 2 (GUI) or 3 (CUI) from OptionalHeader |
| 0x12C | 4 | ImageSubsystemMajorVersion | 6 |
| 0x130 | 4 | ImageSubsystemMinorVersion | 0 |
| 0x138 | 8 | ActiveProcessAffinityMask | host CPU mask |
| 0x140 | 136 | GdiHandleBuffer[34] | 0 |
| 0x1D0 | 8 | TlsExpansionBitmap | 0 |
| 0x1D8 | 128 | TlsExpansionBitmapBits[32] | 0 |
| 0x258 | 4 | SessionId | 1 |
| 0x260 | 8 | AppCompatFlags | 0 |
| 0x268 | 8 | AppCompatFlagsUser | 0 |
| 0x270 | 8 | pShimData | 0 |
| 0x278 | 8 | AppCompatInfo | 0 |
| 0x280 | 16 | CSDVersion (UNICODE_STRING) | empty |
| 0x2B0 | 8 | MinimumStackCommit | 0 |
| 0x2F0..0x318 | | Wer*/pContextData/pImageHeaderHash | 0 |
| 0x320 | 4 | TracingFlags | 0 |
| 0x330 | 8 | CsrServerProcessId | 0 |

Apps may read `PEB.OSMajorVersion`/`OSBuildNumber` to detect Windows version; report
10.0.19045 (or newer 22631) consistently with `RtlGetVersion`/`GetVersionEx` (the manifest-less
`GetVersion` lies with 6.2, as Windows does).

### 8.3 `PEB_LDR_DATA` (x64)

| off | field |
|---:|---|
| 0x00 | Length (0x58) |
| 0x04 | Initialized (1) |
| 0x08 | SsHandle (0) |
| 0x10 | InLoadOrderModuleList (LIST_ENTRY head) |
| 0x20 | InMemoryOrderModuleList |
| 0x30 | InInitializationOrderModuleList |
| 0x40 | EntryInProgress |
| 0x48 | ShutdownInProgress |
| 0x50 | ShutdownThreadId |

Each loaded module has an `LDR_DATA_TABLE_ENTRY` (x64) linked in all three lists (use distinct
link offsets):

| off | field |
|---:|---|
| 0x00 | InLoadOrderLinks (LIST_ENTRY: Flink, Blink) |
| 0x10 | InMemoryOrderLinks |
| 0x20 | InInitializationOrderLinks |
| 0x30 | DllBase |
| 0x38 | EntryPoint |
| 0x40 | SizeOfImage |
| 0x48 | FullDllName (UNICODE_STRING: Length u16, MaximumLength u16, pad u32, Buffer u64) |
| 0x58 | BaseDllName (UNICODE_STRING, e.g. `kernel32.dll`) |
| 0x68 | FlagGroup (u32) / ObsoleteLoadCount (u16 @0x6C) / TlsIndex (u16 @0x6E) |
| 0x70 | HashLinks |
| 0x80 | TimeDateStamp |
| 0x88 | EntryPointActivationContext |
| 0x90 | Lock |
| 0x98 | DdagNode |
| 0xA0 | NodeModuleLink |
| 0xB0 | LoadContext |
| 0xB8 | ParentDllBase |
| 0xC0 | SwitchBackContext |
| 0xC8 | BaseAddressIndexNode |
| 0xD8 | MappingInfoIndexNode |
| 0xE8 | OriginalBase |
| 0xF0 | LoadTime (LARGE_INTEGER) |
| 0x100 | BaseDllNameHash / ... |

The doc's table gives the important fields (DllBase 0x30, EntryPoint 0x38, SizeOfImage 0x40,
FullDllName 0x48, BaseDllName 0x58). Module enumeration APIs (`EnumProcessModules`,
`K32EnumProcessModules`, `Toolhelp32`) can just walk this list. The `InMemoryOrderModuleList`
links are at entry+0x10, so enumerate with `CONTAINING_RECORD(node, LDR_DATA_TABLE_ENTRY,
InMemoryOrderLinks)` and read `DllBase` etc. at the offsets above.
Note: modern Windows has more fields (RB tree nodes, `LdrpModuleBaseAddressIndex`); games
walking the list only use the five fields above.

### 8.4 `RTL_USER_PROCESS_PARAMETERS` (x64)

| off | field | our value |
|---:|---|---|
| 0x00 | MaximumLength (u32) | struct size |
| 0x04 | Length (u32) | struct size |
| 0x08 | Flags (u32) | 0x4001 (`RTL_USER_PROCESS_PARAMETERS_NORMALIZED` etc.) |
| 0x0C | DebugFlags (u32) | 0 |
| 0x10 | ConsoleHandle | 0 or a handle |
| 0x18 | ConsoleFlags | 0 |
| 0x20 | StandardInput | handle (e.g. 0xFFFFFFFFFFFFFFF6 = -10) or our console handle |
| 0x28 | StandardOutput | |
| 0x30 | StandardError | |
| 0x38 | CurrentDirectory.DosPath (UNICODE_STRING) | working dir |
| 0x48 | CurrentDirectory.Handle | 0 |
| 0x50 | DllPath (UNICODE_STRING) | exe dir |
| 0x60 | ImagePathName (UNICODE_STRING) | full path to EXE (NUL-terminated wide) |
| 0x70 | CommandLine (UNICODE_STRING) | quoted argv joined by spaces |
| 0x80 | Environment (PVOID) | pointer to `KEY=VALUE\0\0` wide block (sorted case-insensitive) |
| 0x88 | StartingX / 0x8C StartingY | 0 |
| 0x90 | CountX / 0x94 CountY | 0 |
| 0x98 | CountCharsX / 0x9C CountCharsY | 0 |
| 0xA0 | FillAttribute | 0 |
| 0xA4 | WindowFlags | 0 |
| 0xA8 | ShowWindowCmdShow | 1 |
| 0xB0.. | ... | |

`GetCommandLineW` returns `ProcessParameters.CommandLine.Buffer`; `GetEnvironmentStringsW`
returns the environment block; `GetStartupInfoW` fills from these + 0x58.. fields (set `cb=104`).
`UNICODE_STRING`: `{ u16 Length /*bytes, no NUL*/; u16 MaximumLength /*bytes incl NUL*/; u32 pad; u64 Buffer; }` = 16 bytes.

---

## 9. Initial thread stack and entry point

- Guest stack: allocate `max(SizeOfStackReserve, 1 MiB)` (default 1 MiB; some games set 8 MiB)
  plus a guard page at the bottom. TEB.StackBase = top of stack (exclusive), TEB.StackLimit =
  bottom + guard. `RSP` at the entry point: 16-byte aligned minus 8 (as if a return address had
  been pushed — Windows x64 ABI requires `RSP % 16 == 8` at function entry). Set
  `[RSP] = 0` as the return address for the entry point (if `mainCRTStartup` returns, our runtime
  terminates the process with `ExitProcess`).
- EXE: RIP = `base + AddressOfEntryPoint`, which is `mainCRTStartup` (or `WinMainCRTStartup`,
  or `wWinMainCRTStartup`). No arguments. The CRT uses PEB/ProcessParameters for argc/argv. The
  `StartupInfo` is not passed in registers. RDX/RCX irrelevant; set zero.
- DLL: the entry point is `DllMain(hinstDLL, fdwReason, lpvReserved)` with the MS x64 calling
  convention (`RCX=hinstDLL`, `RDX=reason=1 (DLL_PROCESS_ATTACH)`, `R8=0`). Call after resolving
  imports and TS callbacks. If `AddressOfEntryPoint == 0` (resource-only DLL), skip.
- MS x64 ABI reminder for thunking: args in RCX, RDX, R8, R9, then stack; 32-byte shadow space
  at `[rsp+8..rsp+40]` before `call` (the callee owns `[rsp+8..]`); `RSP % 16 == 8` at entry.
  Guest code inside the image follows this convention itself; only our host-implemented Win32
  functions need thunks that preserve it (the thunk generator W1-15 handles SysV AMD64 and MS
  x64 → AAPCS64).
- Answering the brief's "entry point (mainCRTStartup)": it is simply the `AddressOfEntryPoint`
  RVA; typical symbols are `mainCRTStartup`/`WinMainCRTStartup` (EXE) and `DllMain` (DLL).
  Everything else (CRT init, argc/argv parsing, static constructors) is inside the guest's
  ucrt/msvcrt and runs through the translator.

---

## 10. DLL loading (`LoadLibrary` / `GetProcAddress`)

Registry of modules: `Vec<LoadedModule>` keyed by normalized lowercase basename and by full path.
Virtual (host-implemented) modules (`kernel32.dll`, `ntdll.dll`, `user32.dll`, `gdi32.dll`,
`ucrtbase.dll`, `vcruntime140.dll`, `msvcp140.dll`, `ws2_32.dll`, `d3d11.dll`, `dxgi.dll`, ...)
have export tables generated from our API list.

### 10.1 `LoadLibraryExW(path, hFile, flags)` flow

1. Normalize: strip path, lowercase; if no extension add `.dll`. If already loaded (by basename
   in the same namespace) → increment refcount and return base (LOAD_LIBRARY_AS_DATAFILE etc.
   return base without running DllMain).
2. Search order (Windows-like, per-session with assembly redundancy):
   - if path is a full/relative path with directories: try as-is (relative to the EXE dir);
   - already-loaded module with same basename (`LOAD_LIBRARY_SEARCH_DLL_LOAD_DIR`,
     `LOAD_WITH_ALTERED_SEARCH_PATH`);
   - application directory (EXE dir);
   - our builtin/virtual module table;
   - lysis Windows root `C:\Windows\System32`-equivalent directory(s) in the rootfs, and the
     game's own directory (for DXVK `d3d9.dll`/`dxgi.dll` placed next to the exe — **very
     important**: DXVK's DLLs must win over builtin stubs unless the builtin is chosen);
   - `PATH` entries from the guest environment.
3. Open the file via the guest file layer. If missing → return NULL, `LastError = ERROR_MOD_NOT_FOUND (126)`.
4. If the name matches a builtin/virtual module: create a module record from the generated
   export table (caller-provided ABI thunks) and return its handle. No PE mapping.
5. Otherwise map the PE with §2 (imports resolved first or lazily? Windows resolves imports
   before DllMain; recursively load dependencies: full imports map). Circular imports: two
   passes — map bases for a dependency graph then resolve imports (Wine does this). For v0,
   load depth-first with a "being loaded" marker and resolve unresolved forward references after
   the graph is mapped.
6. Initialize TLS (§6), run TLS callbacks with `DLL_PROCESS_ATTACH`, then call entry point with
   `DLL_PROCESS_ATTACH`. If the entry returns 0 (FALSE) for attach → fail load (unload).
7. Insert into PEB LDR lists (so the module is visible to `EnumProcessModules`, PEB walkers,
   and `GetModuleHandle`), append to guard-CF list if needed.
8. Return `DllBase`.

`FreeLibrary`: decrement; at zero, call `DllMain(DLL_PROCESS_DETACH)`, run TLS callbacks
`DLL_PROCESS_DETACH`, remove from LDR lists, `munmap`.
`GetProcAddress(hModule, name_or_ordinal)`: if hModule is builtin, lookup in its export table;
else EAT lookup (§5) incl. forwarders. NULL + `LastError=ERROR_PROC_NOT_FOUND (127)` on miss.
`GetModuleHandleW(NULL)` → main EXE base; by name → lookup loaded modules only (no load).
`GetModuleFileNameW(h, buf, n)` → FullDllName.Buffer for loaded modules; main EXE path from
ProcessParameters.
`LoadStringW`/resources (`DataDirectory[2]`, `.rsrc`): implement a PE resource parser for
RT_ICON/RT_GROUP_ICON/RT_VERSION/RT_RCDATA/RT_DIALOG/RT_MANIFEST/RT_STRING; games need RT_VERSION
and manifest queries (`FindResource`/`LoadResource`/`LockResource`/`SizeofResource`), and
`LoadStringW` for error strings. Wine's `loader/resource.c` is a close reference.
`LdrLoadDll`/`LdrGetProcedureAddress` (ntdll) are the native versions; game code sometimes calls
them directly (especially packed/protected executables). Implement on the same path.

### 10.2 API sets and forwarders

Modern imports use `api-ms-win-core-file-l1-2-0.dll`, `ext-ms-win-...`. Resolve by treating any
`api-ms-win-*`/`ext-ms-win-*` module as a forwarder namespace: strip the api-set name, look up the
function in a built-in api-set→module map (e.g. `api-ms-win-core-file-l1-2-0` → kernel32-like
functions) or directly in our global Win32 function registry by symbol name (most api-set
functions are unique names like `CreateFileW`, `RtlAllocateHeap`). If not found, fail with
`STATUS_ENTRYPOINT_NOT_FOUND`. `ucrtbase.dll` exports `api-ms-win-crt-*` functions too.

---

## 11. Common ntdll / kernel32 / ucrt functions a game needs

Prioritized by what runs before a game window appears and by what D3D/DXVK import.
Full tabled list with forwarding notes is in [WIN32-SURFACE.md](WIN32-SURFACE.md). The loader/runtime
minimum to get an MSVC x64 console EXE to `main`:

- **ntdll**: `NtAllocateVirtualMemory`, `NtFreeVirtualMemory`, `NtProtectVirtualMemory`,
  `NtQueryVirtualMemory`, `NtQueryInformationProcess`, `NtQuerySystemInformation`,
  `NtQueryPerformanceCounter`, `NtDelayExecution`, `NtTerminateProcess`, `NtClose`,
  `NtReadFile`, `NtWriteFile`, `NtCreateFile`, `NtOpenFile`, `NtQueryInformationFile`,
  `NtCreateSection`, `NtMapViewOfSection`, `NtUnmapViewOfSection`, `NtOpenSection`,
  `NtCreateEvent`, `NtSetEvent`, `NtWaitForSingleObject`, `NtWaitForMultipleObjects`,
  `NtCreateMutant`, `NtCreateSemaphore`, `NtCreateThreadEx`, `NtTerminateThread`,
  `NtYieldExecution`, `NtRaiseException`, `NtContinue`, `NtGetContextThread`,
  `NtSetContextThread`, `NtQueryInformationThread`, `NtSetInformationThread`,
  `NtFlushInstructionCache`, `RtlAllocateHeap`, `RtlFreeHeap`, `RtlReAllocateHeap`,
  `RtlSizeHeap`, `RtlCreateHeap`, `RtlDestroyHeap`, `RtlInitUnicodeString`,
  `RtlAnsiStringToUnicodeString`, `RtlUnicodeStringToAnsiString`, `RtlFreeUnicodeString`,
  `RtlCompareUnicodeString`, `RtlEqualUnicodeString`, `RtlMoveMemory`, `RtlCopyMemory`,
  `RtlZeroMemory`, `RtlFillMemory`, `RtlCompareMemory`, `RtlCaptureContext`,
  `RtlRestoreContext`, `RtlLookupFunctionEntry`, `RtlVirtualUnwind`, `RtlUnwindEx`,
  `RtlRaiseException`, `RtlAddVectoredExceptionHandler`, `RtlRemoveVectoredExceptionHandler`,
  `RtlGetVersion`, `RtlNtStatusToDosError`, `RtlGetLastWin32Error`, `RtlSetLastWin32Error`,
  `RtlAcquireSRWLockExclusive`, `RtlReleaseSRWLockExclusive`, `RtlAcquireSRWLockShared`,
  `RtlReleaseSRWLockShared`, `RtlInitializeSRWLock`, `RtlInitializeCriticalSection`,
  `RtlInitializeCriticalSectionAndSpinCount`, `RtlEnterCriticalSection`,
  `RtlLeaveCriticalSection`, `RtlDeleteCriticalSection`, `RtlTryEnterCriticalSection`,
  `RtlPcToFileHeader`, `RtlImageNtHeader`, `RtlImageDirectoryEntryToData`,
  `RtlImageRvaToVa`, `RtlGetCurrentPeb`, `RtlExitUserProcess`, `RtlExitUserThread`,
  `RtlInitializeConditionVariable`, `RtlSleepConditionVariableCS/SRW`, `RtlWakeConditionVariable`,
  `RtlWakeAllConditionVariable`, `RtlQueryPerformanceCounter`, `RtlQueryPerformanceFrequency`,
  `RtlTimeToSecondsSince1970`, `RtlSecondsSince1970ToTime`, `RtlTimeFieldsToTime`,
  `RtlRandomEx`, `RtlComputeCrc32`, `RtlGetCurrentProcessorNumber`, `RtlSetThreadErrorMode`,
  `RtlGetProcessHeaps`, `RtlCreateUserThread`, `RtlUserThreadStart`.
- **kernel32**: `GetProcAddress`, `LoadLibraryA/W/ExA/ExW`, `FreeLibrary`, `GetModuleHandleA/W/ExA/ExW`,
  `GetModuleFileNameA/W`, `GetCommandLineA/W`, `GetEnvironmentStringsW`, `FreeEnvironmentStringsW`,
  `GetEnvironmentVariableA/W`, `SetEnvironmentVariableA/W`, `GetStartupInfoA/W`, `GetStdHandle`,
  `GetFileType`, `SetHandleInformation`, `GetConsoleMode`, `SetConsoleMode`, `WriteConsoleW`,
  `WriteConsoleA`, `ReadConsoleW`, `GetConsoleScreenBufferInfo`, `GetConsoleOutputCP`,
  `GetCPInfo`, `GetACP`, `GetOEMCP`, `MultiByteToWideChar`, `WideCharToMultiByte`,
  `GetStringTypeW`, `LCMapStringW`, `LCMapStringEx`, `CompareStringW`, `CompareStringA`,
  `GetLocaleInfoW`, `GetLocaleInfoEx`, `GetUserDefaultLCID`, `GetSystemDefaultLCID`,
  `VirtualAlloc`, `VirtualAllocEx`, `VirtualFree`, `VirtualFreeEx`, `VirtualProtect`,
  `VirtualProtectEx`, `VirtualQuery`, `VirtualQueryEx`, `VirtualLock`, `VirtualUnlock`,
  `FlushInstructionCache`, `GetProcessHeap`, `HeapCreate`, `HeapDestroy`, `HeapAlloc`,
  `HeapFree`, `HeapReAlloc`, `HeapSize`, `HeapSetInformation`, `HeapQueryInformation`,
  `LocalAlloc`, `LocalFree`, `GlobalAlloc`, `GlobalFree`, `GlobalLock`, `GlobalUnlock`,
  `GetLastError`, `SetLastError`, `TlsAlloc`, `TlsFree`, `TlsGetValue`, `TlsSetValue`,
  `FlsAlloc`, `FlsFree`, `FlsGetValue`, `FlsSetValue`, `InitializeCriticalSection`,
  `InitializeCriticalSectionAndSpinCount`, `InitializeCriticalSectionEx`, `DeleteCriticalSection`,
  `EnterCriticalSection`, `LeaveCriticalSection`, `TryEnterCriticalSection`,
  `InitializeSRWLock`, `AcquireSRWLockExclusive`, `ReleaseSRWLockExclusive`,
  `AcquireSRWLockShared`, `ReleaseSRWLockShared`, `TryAcquireSRWLockExclusive`,
  `InitOnceExecuteOnce`, `InitOnceBeginInitialize`, `InitOnceComplete`,
  `InitializeConditionVariable`, `SleepConditionVariableCS`, `SleepConditionVariableSRW`,
  `WakeConditionVariable`, `WakeAllConditionVariable`, `CreateEventA/W`, `CreateEventExA/W`,
  `OpenEventA/W`, `SetEvent`, `ResetEvent`, `CreateMutexA/W`, `CreateMutexExA/W`, `OpenMutexW`,
  `ReleaseMutex`, `CreateSemaphoreA/W`, `CreateSemaphoreExW`, `ReleaseSemaphore`,
  `WaitForSingleObject`, `WaitForSingleObjectEx`, `WaitForMultipleObjects`,
  `WaitForMultipleObjectsEx`, `MsgWaitForMultipleObjects`, `MsgWaitForMultipleObjectsEx`,
  `Sleep`, `SleepEx`, `SwitchToThread`, `CreateThread`, `CreateRemoteThread`, `ExitThread`,
  `TerminateThread`, `GetExitCodeThread`, `ResumeThread`, `SuspendThread`, `GetCurrentThread`,
  `GetCurrentThreadId`, `GetCurrentProcess`, `GetCurrentProcessId`, `GetThreadPriority`,
  `SetThreadPriority`, `SetThreadAffinityMask`, `GetProcessAffinityMask`,
  `QueryPerformanceCounter`, `QueryPerformanceFrequency`, `GetTickCount`, `GetTickCount64`,
  `GetSystemTimeAsFileTime`, `GetSystemTimePreciseAsFileTime`, `GetSystemTime`,
  `GetLocalTime`, `SystemTimeToFileTime`, `FileTimeToSystemTime`, `GetTimeZoneInformation`,
  `QueryUnbiasedInterruptTime`, `GetNativeSystemInfo`, `GetSystemInfo`,
  `IsProcessorFeaturePresent`, `GetVersion`, `GetVersionExA/W`, `VerifyVersionInfoW`,
  `VerSetConditionMask`, `CreateFileA/W`, `CreateFile2`, `OpenFile`, `ReadFile`, `ReadFileEx`,
  `WriteFile`, `WriteFileEx`, `CloseHandle`, `DuplicateHandle`, `SetFilePointer`,
  `SetFilePointerEx`, `GetFileSize`, `GetFileSizeEx`, `GetFileInformationByHandle`,
  `GetFileInformationByHandleEx`, `SetFileInformationByHandle`, `GetFileAttributesA/W`,
  `GetFileAttributesExA/W`, `SetFileAttributesA/W`, `GetFileType`, `FlushFileBuffers`,
  `LockFileEx`, `UnlockFileEx`, `CreateFileMappingA/W`, `CreateFileMappingFromApp`,
  `OpenFileMappingA/W`, `MapViewOfFile`, `MapViewOfFileEx`, `UnmapViewOfFile`,
  `FlushViewOfFile`, `FindFirstFileA/W`, `FindFirstFileExA/W`, `FindNextFileA/W`,
  `FindClose`, `CreateDirectoryA/W`, `RemoveDirectoryA/W`, `DeleteFileA/W`, `MoveFileA/W`,
  `MoveFileExA/W`, `CopyFileA/W`, `FindFirstChangeNotificationW`, `FindNextChangeNotification`,
  `FindCloseChangeNotification`, `GetFullPathNameA/W`, `GetLongPathNameW`, `GetShortPathNameW`,
  `GetCurrentDirectoryA/W`, `SetCurrentDirectoryA/W`, `GetTempPathA/W`, `GetTempFileNameW`,
  `GetDiskFreeSpaceExA/W`, `GetVolumeInformationA/W`, `GetDriveTypeW`,
  `DeviceIoControl`, `CreatePipe`, `PeekNamedPipe`, `SetNamedPipeHandleState`,
  `CreateProcessA/W`, `CreateProcessAsUserW`, `TerminateProcess`, `GetExitCodeProcess`,
  `OpenProcess`, `IsDebuggerPresent`, `CheckRemoteDebuggerPresent`, `DebugBreak`,
  `OutputDebugStringA/W`, `SetUnhandledExceptionFilter`, `UnhandledExceptionFilter`,
  `RaiseException`, `AddVectoredExceptionHandler`, `RemoveVectoredExceptionHandler`,
  `RtlCaptureStackBackTrace`, `RtlPcToFileHeader`, `RtlVirtualUnwind`, `RtlLookupFunctionEntry`,
  `GetThreadContext`, `SetThreadContext`, `GetThreadTimes`, `GetProcessTimes`,
  `GetProcessMemoryInfo`, `GetProcessWorkingSetSize`, `SetProcessWorkingSetSize`,
  `GetSystemTimes`, `GetLogicalProcessorInformation`, `GetLogicalProcessorInformationEx`,
  `SetErrorMode`, `SetThreadErrorMode`, `GetErrorMode`, `GetThreadLocale`, `SetThreadLocale`,
  `GetUserDefaultUILanguage`, `GetSystemDefaultUILanguage`, `GetUserDefaultLocaleName`,
  `GetSystemDefaultLocaleName`, `LocaleNameToLCID`, `LCIDToLocaleName`, `IsValidLocale`,
  `GetModuleHandleExA/W`, `DisableThreadLibraryCalls`, `FindResourceA/W/ExA/ExW`,
  `FindResourceExW`, `LoadResource`, `LockResource`, `SizeofResource`, `FreeResource`,
  `EnumResourceNamesW`, `EnumResourceTypesW`, `LoadStringA/W`, `LoadStringByReference`,
  `InterlockedIncrement`, `InterlockedDecrement`, `InterlockedExchange`,
  `InterlockedCompareExchange`, `InterlockedExchangeAdd`, `InterlockedCompareExchange64`,
  `InterlockedAnd`, `InterlockedOr`, `InterlockedXor`, `CreateToolhelp32Snapshot`,
  `Process32FirstW`, `Process32NextW`, `Module32FirstW`, `Module32NextW`,
  `Thread32First`, `Thread32Next`, `GetProcessId`, `GetThreadId`, `GetProcessIdOfThread`,
  `OpenThread`, `CreateTimerQueueTimer`, `DeleteTimerQueueTimer`, `CreateWaitableTimerW`,
  `SetWaitableTimer`, `CancelWaitableTimer`, `QueueUserAPC`, `GetQueuedCompletionStatus`,
  `CreateIoCompletionPort`, `PostQueuedCompletionStatus`, `SetThreadStackGuarantee`,
  `GetCurrentProcessorNumber`, `SetProcessAffinityMask`, `GetActiveProcessorCount`,
  `GetMaximumProcessorCount`, `GetLogicalDrives`, `GetComputerNameA/W`, `GetComputerNameExW`,
  `GetWindowsDirectoryA/W`, `GetSystemDirectoryA/W`, `GetSystemWindowsDirectoryW`,
  `ExpandEnvironmentStringsA/W`, `GetSystemFirmwareTable`, `EnumSystemFirmwareTables`,
  `GetPhysicallyInstalledSystemMemory`, `GlobalMemoryStatusEx`, `SetLastError`.
- **user32 (minimal, mostly window/input)**: `GetDesktopWindow`, `GetForegroundWindow`,
  `GetActiveWindow`, `SetForegroundWindow`, `GetWindowThreadProcessId`, `IsWindow`,
  `IsWindowVisible`, `GetWindowRect`, `GetClientRect`, `ClientToScreen`, `ScreenToClient`,
  `GetAsyncKeyState`, `GetKeyState`, `GetKeyboardState`, `GetCursorPos`, `SetCursorPos`,
  `GetSystemMetrics`, `MessageBoxA/W`, `MessageBoxExW`, `MessageBeep`, `RegisterClassExA/W`,
  `UnregisterClassA/W`, `CreateWindowExA/W`, `DestroyWindow`, `ShowWindow`, `UpdateWindow`,
  `DefWindowProcA/W`, `CallWindowProcA/W`, `PeekMessageA/W`, `GetMessageA/W`, `TranslateMessage`,
  `DispatchMessageA/W`, `PostMessageA/W`, `SendMessageA/W`, `PostQuitMessage`, `SetTimer`,
  `KillTimer`, `LoadIconA/W`, `LoadCursorA/W`, `SetCursor`, `ShowCursor`, `GetDC`, `ReleaseDC`,
  `GetWindowDC`, `LoadImageW`, `SetWindowLongPtrA/W`, `GetWindowLongPtrA/W`,
  `SetWindowTextA/W`, `GetWindowTextA/W`, `GetWindowTextLengthW`, `AdjustWindowRect`,
  `AdjustWindowRectEx`, `ClipCursor`, `SetCapture`, `ReleaseCapture`, `GetFocus`, `SetFocus`,
  `IsIconic`, `PostThreadMessageW`, `EnumDisplaySettingsW`, `EnumDisplaySettingsExW`,
  `EnumDisplayMonitors`, `GetMonitorInfoW`, `MonitorFromWindow`, `MonitorFromPoint`,
  `MonitorFromRect`, `ChangeDisplaySettingsExW`, `wsprintfA/W`, `wvsprintfA`,
  `CharUpperA/W`, `CharLowerA/W`, `CharUpperBuffW`, `CharLowerBuffW`, `OemToCharA`,
  `CharToOemA`, `GetLastInputInfo`, `GetRawInputData`, `RegisterRawInputDevices`,
  `GetRawInputDeviceList`, `RegisterWindowMessageA/W`, `GetClipboardData`, `OpenClipboard`,
  `CloseClipboard`, `EmptyClipboard`, `SetClipboardData`, `IsClipboardFormatAvailable`,
  `GetMenu`, `SetMenu`, `LoadMenuW`, `SetWindowPos`, `MoveWindow`, `BringWindowToTop`,
  `GetParent`, `GetShellWindow`, `FindWindowA/W`, `FindWindowExW`, `EnumWindows`,
  `GetClassNameA/W`, `GetWindow`, `GetTopWindow`, `GetCursor`, `GetMessagePos`,
  `GetCursorInfo`, `SetWindowDisplayAffinity`, `DwmSetWindowAttribute` (dwmapi),
  `GetSystemPowerStatus`, `SystemParametersInfoW`, `GetDoubleClickTime`,
  `GetKeyboardLayout`, `GetKeyboardLayoutList`, `MapVirtualKeyW`, `ToUnicode`,
  `ToUnicodeEx`, `GetKeyNameTextW`, `SetProcessDPIAware`, `GetDpiForWindow`,
  `GetDpiForSystem`, `SetProcessDpiAwarenessContext`, `GetAwarenessFromDpiAwarenessContext`.
- **gdi32 / opengl32 / dwmapi / uxtheme**: `GetDeviceCaps`, `CreateCompatibleDC`,
  `CreateDIBSection`, `CreateBitmap`, `CreateCompatibleBitmap`, `SelectObject`, `DeleteObject`,
  `DeleteDC`, `GetStockObject`, `SetBkMode`, `SetTextColor`, `SetBkColor`, `BitBlt`, `StretchBlt`,
  `PatBlt`, `SetDIBits`, `GetDIBits`, `GetDIBits`, `CreateFontIndirectW`, `CreateFontW`,
  `TextOutW`, `ExtTextOutW`, `GetTextExtentPoint32W`, `ChoosePixelFormat`,
  `DescribePixelFormat`, `SetPixelFormat`, `SwapBuffers`, `wglCreateContext`, `wglDeleteContext`,
  `wglMakeCurrent`, `wglGetProcAddress`, `wglGetCurrentContext`, `wglGetCurrentDC`,
  `wglChoosePixelFormatARB`, `wglCreateContextAttribsARB`, `wglShareLists`,
  `wglSwapIntervalEXT`, `wglGetExtensionsStringARB`, `DwmIsCompositionEnabled`,
  `DwmExtendFrameIntoClientArea`, `DwmSetWindowAttribute`, `DwmGetWindowAttribute`.
- **ucrt (C runtime)**: `mainCRTStartup`/`__scrt_common_main_seh` (in the EXE, not ucrt),
  `_configure_narrow_argv`, `_configure_wide_argv`, `__p___argc`, `__p___argv`, `__p___wargv`,
  `_get_initial_narrow_environment`, `_get_initial_wide_environment`,
  `_initialize_narrow_environment`, `_initialize_wide_environment`, `_initterm`, `_initterm_e`,
  `_register_onexit_function`, `_execute_onexit_table`, `_initialize_onexit_table`, `_cexit`,
  `_c_exit`, `_exit`, `exit`, `quick_exit`, `abort`, `terminate`, `_set_app_type`,
  `_set_fmode`, `_get_fmode`, `_set_new_mode`, `_get_new_mode`, `_set_invalid_parameter_handler`,
  `_set_abort_behavior`, `_controlfp_s`, `_control87`, `_clearfp`, `_statusfp`, `_set_errno`,
  `_get_errno`, `__doserrno`, `_errno`, `_set_se_translator` (ignored/SEH bridge), `_setjmp`,
  `longjmp`, `_setjmpex`, `__C_specific_handler`, `__CxxFrameHandler3`, `__CxxFrameHandler4`,
  `_CxxThrowException`, `__std_exception_copy`, `__std_exception_destroy`, `__std_terminate`,
  `__RTDynamicCast`, `__RTtypeid`, `__RTCastToVoid`, `_seh_filter_exe`, `_seh_filter_dll`,
  `__telemetry_main_invoke_trigger`, `__telemetry_main_return_trigger`,
  `__security_init_cookie`, `__security_check_cookie`, `__GSHandlerCheck`, `__GSHandlerCheck_SEH`,
  `__guard_check_icall_fptr`, `__guard_dispatch_icall_fptr`, `malloc`, `calloc`, `realloc`,
  `free`, `_msize`, `_aligned_malloc`, `_aligned_free`, `_aligned_realloc`, `_recalloc`,
  `memcpy`, `memmove`, `memset`, `memcmp`, `memchr`, `strlen`, `strnlen`, `strcpy`, `strncpy`,
  `strcat`, `strncat`, `strcmp`, `strncmp`, `_stricmp`, `_strnicmp`, `strchr`, `strrchr`,
  `strstr`, `_strdup`, `wcslen`, `wcscpy`, `wcsncpy`, `wcscmp`, `_wcsicmp`, `wcsstr`, `wcschr`,
  `__acrt_iob_func`, `__stdio_common_vfprintf`, `__stdio_common_vsprintf`,
  `__stdio_common_vsnprintf_s`, `__stdio_common_vsscanf`, `__stdio_common_vfscanf`,
  `__stdio_common_vfwprintf`, `fopen`, `fclose`, `fread`, `fwrite`, `fseek`, `ftell`, `fgets`,
  `fputs`, `fprintf`, `printf`, `snprintf`, `sprintf`, `sscanf`, `fflush`, `setvbuf`, `feof`,
  `ferror`, `clearerr`, `fgetc`, `fputc`, `ungetc`, `puts`, `putchar`, `_wfopen`, `_fdopen`,
  `_fileno`, `_setmode`, `_get_osfhandle`, `_open_osfhandle`, `_read`, `_write`, `_open`,
  `_close`, `_lseeki64`, `_stat64i32`, `_stat64`, `_fstat64`, `_wstat64`, `_access`,
  `_isatty`, `_getcwd`, `_chdir`, `_mkdir`, `_rmdir`, `_unlink`, `_dupenv_s`, `getenv`,
  `_putenv_s`, `time`, `_time64`, `clock`, `_localtime64`, `_gmtime64`, `strftime`,
  `rand`, `srand`, `rand_s`, `qsort`, `bsearch`, `atoi`, `atol`, `atoll`, `strtol`,
  `strtoul`, `strtoll`, `strtoull`, `strtod`, `strtof`, `_strtoi64`, `_strtoui64`,
  `abs`, `labs`, `llabs`, `_itof`, `_ftoi`, `sin`, `cos`, `tan`, `asin`, `acos`, `atan`,
  `atan2`, `sinh`, `cosh`, `tanh`, `exp`, `exp2`, `log`, `log10`, `log2`, `pow`, `sqrt`,
  `cbrt`, `hypot`, `fmod`, `remainder`, `floor`, `ceil`, `trunc`, `round`, `nearbyint`,
  `fabs`, `fmin`, `fmax`, `frexp`, `ldexp`, `modf`, `_isnan`, `_finite`, `_copysign`,
  `_controlfp_s`, `_eof`, `_fseeki64`, `_ftelli64`, `_wfopen_s`, `fopen_s`, `strcpy_s`,
  `strncpy_s`, `memcpy_s`, `memmove_s`, `sprintf_s`, `_snprintf_s`, `_vsnprintf_s`,
  `_beginthreadex`, `_endthreadex`, `_getpid`, `signal`, `raise`, `setlocale`, `localeconv`,
  `_configthreadlocale`, `__p__commode`, `__p__environ`, `__p__wenviron`, `_wfopen_s`.
  (The ucrt exports are large; the "C runtime" subset above is what game/CRT startup and
  D3D/DXVK helper code typically import. `ucrtbase.dll`'s export names are stable and
  documented in the UCRT headers.)

---

## 12. Testing plan

1. Hand-built tiny PE32+ EXE (asm with `clang --target=x86_64-pc-windows-msvc` + `lld-link`,
   `-nostdlib`, entry that writes to a file/uses `ExitProcess`) mapped and executed through the
   translator. Verify header parsing offsets by dumping parsed fields and comparing with
   `llvm-readobj --file-headers --sections --coff-imports --coff-exports`.
2. `printf("hello\n")` MSVC console EXE built with `x86_64-w64-mingw32-gcc` or clang+MSVC CRT;
   exercises imports, IAT, ucrt startup, TLS, SEH tables present.
3. MinGW-w64 DLL loaded via a test EXE's `LoadLibraryW` + `GetProcAddress`.
4. Exception test: C `__try`/`__except` SEH with `RaiseException` and an access violation;
   C++ `try`/`catch` with `__CxxFrameHandler3` (MSVC).
5. PEB walker test: read `gs:[0x60]`, walk `InMemoryOrderModuleList`, print module names — cross-check
   offsets against a real Windows binary (or Wine on the oracle).
6. TLS test: EXE with `__declspec(thread) int x = 5;` and a DLL with TLS callback; verify both
   run at the right times.
7. Relocation test: force a conflicting base (e.g. map something at the preferred ImageBase
   first) and verify DIR64 relocation works (`SizeOfImage` relocated EXE still runs).
8. DXVK smoke test: load `d3d11.dll` + `dxgi.dll` from DXVK as guest DLLs, import resolution
   over kernel32/ntdll/ucrt/vulkan-1, create device (needs D3D11 surface from WIN32-SURFACE.md).
