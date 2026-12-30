# Win32 / NT / CRT exported symbols (W1-14)

Status: implemented in `src/win32/*.blood`; consumed by W1-15 thunks and W1-13's import resolver.

## Calling convention of the exports

Every exported API takes the caller-owned `WinState` pointer as its first argument (a
`@repr(C)` struct; initialise it with `lysis_win_init`). The remaining arguments are the
Windows API arguments in order. Pointer arguments are guest virtual addresses; the export
layer accesses guest memory through the C shim (`src/ffi/win_mem.c`), so the Blood code never
uses `std.Unsafe`.

- `lysis_win_init(mut st: WinState) -> u32` allocates the 16 MiB guest heap arena and the
  2 MiB scratch buffer (`mmap`) and resets tables. Call once per process.
- `lysis_win_set_main(mut st, base, size, name_ptr) -> u32` registers the main EXE module.
- `lysis_win_set_args(mut st, argc, argv, env) -> u32` sets the CRT argc/argv/env cells.
- The state struct layout is not a Windows ABI type; it is private to the runtime. Only the
  exports in this file are the public ABI.

## Symbol collisions with the Blood runtime

Some Windows/CRT names (`GetLastError`, `SetLastError`, `GetProcAddress`, `FreeLibrary`,
`LoadLibraryExA`, `GetModuleFileNameA`, `GetModuleFileNameW`, `GetStdHandle`, `WriteFile`, `TerminateProcess`,
`SetUnhandledExceptionFilter`, `RtlLookupFunctionEntry`, `malloc`, `free`, `calloc`,
`realloc`, `memcpy`, `memmove`, `memset`, `memcmp`, `strlen`, `strcmp`, `printf`, `_exit`)
are already defined by the Blood runtime at link time, so `@export` of those exact names is
rejected by the compiler (`export symbol collides with a global the unit route's own writers
own`). They are exported under the `lysis_win_` prefix; the resolver maps
`<dll>!<Name>` -> `lysis_win_<Name>` for those entries.

## Direct exports (170)

```
AcquireSRWLockExclusive
AcquireSRWLockShared
CloseHandle
CreateEventA
CreateEventW
CreateFileA
CreateFileW
CreateMutexA
CreateMutexW
CreateThread
DeleteCriticalSection
EnterCriticalSection
ExitProcess
ExitThread
FlsAlloc
FlsFree
FlsGetValue
FlsSetValue
GetACP
GetCPInfo
GetCommandLineA
GetCommandLineW
GetCurrentProcessId
GetCurrentThreadId
GetEnvironmentStringsA
GetEnvironmentStringsW
GetFileSize
GetModuleHandleA
GetModuleHandleW
GetProcessHeap
GetStartupInfoA
GetStartupInfoW
GetSystemTimeAsFileTime
GetTickCount
GetTickCount64
GetVersion
GetVersionExA
GetVersionExW
GlobalAlloc
GlobalFree
HeapAlloc
HeapFree
HeapReAlloc
HeapSize
InitializeConditionVariable
InitializeCriticalSection
InitializeSRWLock
InterlockedCompareExchange
InterlockedCompareExchange64
InterlockedDecrement
InterlockedDecrement64
InterlockedExchange
InterlockedExchangeAdd
InterlockedIncrement
InterlockedIncrement64
IsDebuggerPresent
LeaveCriticalSection
LoadLibraryA
LoadLibraryExW
LoadLibraryW
LocalAlloc
LocalFree
MultiByteToWideChar
NtAllocateVirtualMemory
NtClose
NtCreateFile
NtDelayExecution
NtFreeVirtualMemory
NtProtectVirtualMemory
NtQueryInformationProcess
NtQueryPerformanceCounter
NtQuerySystemInformation
NtReadFile
NtTerminateProcess
NtWriteFile
QueryPerformanceCounter
QueryPerformanceFrequency
ReadFile
ReleaseMutex
ReleaseSRWLockExclusive
ReleaseSRWLockShared
ResetEvent
RtlAcquireSRWLockExclusive
RtlAcquireSRWLockShared
RtlAddFunctionTable
RtlAllocateHeap
RtlCaptureContext
RtlDeleteCriticalSection
RtlDeleteFunctionTable
RtlEnterCriticalSection
RtlFreeHeap
RtlGetLastWin32Error
RtlGetVersion
RtlInitializeConditionVariable
RtlInitializeCriticalSection
RtlInitializeCriticalSectionAndSpinCount
RtlLeaveCriticalSection
RtlNtStatusToDosError
RtlReAllocateHeap
RtlReleaseSRWLockExclusive
RtlReleaseSRWLockShared
RtlSetLastWin32Error
RtlSizeHeap
RtlSleepConditionVariableCS
RtlTryAcquireSRWLockExclusive
RtlTryEnterCriticalSection
RtlUnwindEx
RtlVirtualUnwind
RtlWakeAllConditionVariable
RtlWakeConditionVariable
SetEvent
SetFilePointer
Sleep
SleepConditionVariableCS
TlsAlloc
TlsFree
TlsGetValue
TlsSetValue
TryEnterCriticalSection
UnhandledExceptionFilter
VirtualAlloc
VirtualFree
VirtualProtect
VirtualQuery
WaitForMultipleObjects
WaitForSingleObject
WakeAllConditionVariable
WakeConditionVariable
WideCharToMultiByte
_C_specific_handler
_CxxThrowException
__C_specific_handler
__CxxFrameHandler3
__CxxFrameHandler4
__current_exception
__current_exception_context
__p___argc
__p___argv
__p__commode
__p__fmode
__security_check_cookie
__security_init_cookie
__setusermatherr
__std_exception_copy
__std_exception_destroy
_c_exit
_cexit
_configthreadlocale
_configure_narrow_argv
_controlfp_s
_crt_atexit
_execute_onexit_table
_get_fmode
_get_initial_narrow_environment
_get_narrow_winmain_command_line
_initialize_narrow_environment
_initialize_onexit_table
_initterm
_initterm_collect
_initterm_e
_register_onexit_function
_seh_filter_exe
_set_app_type
_set_fmode
_set_new_mode
abort
exit
lstrlenA
strcpy
terminate
```

## Prefixed exports for colliding names (27)

| Windows name | Exported symbol |
|---|---|
| FreeLibrary | `lysis_win_FreeLibrary` |
| GetLastError | `lysis_win_GetLastError` |
| GetModuleFileNameA | `lysis_win_GetModuleFileNameA` |
| GetModuleFileNameW | `lysis_win_GetModuleFileNameW` |
| GetProcAddress | `lysis_win_GetProcAddress` |
| GetStdHandle | `lysis_win_GetStdHandle` |
| LoadLibraryExA | `lysis_win_LoadLibraryExA` |
| RtlLookupFunctionEntry | `lysis_win_RtlLookupFunctionEntry` |
| SetLastError | `lysis_win_SetLastError` |
| SetUnhandledExceptionFilter | `lysis_win_SetUnhandledExceptionFilter` |
| TerminateProcess | `lysis_win_TerminateProcess` |
| WriteFile | `lysis_win_WriteFile` |
| _exit | `lysis_win__exit` |
| calloc | `lysis_win_calloc` |
| free | `lysis_win_free` |
| init | `lysis_win_init` |
| malloc | `lysis_win_malloc` |
| memcmp | `lysis_win_memcmp` |
| memcpy | `lysis_win_memcpy` |
| memmove | `lysis_win_memmove` |
| memset | `lysis_win_memset` |
| printf | `lysis_win_printf` |
| realloc | `lysis_win_realloc` |
| set_args | `lysis_win_set_args` |
| set_main | `lysis_win_set_main` |
| strcmp | `lysis_win_strcmp` |
| strlen | `lysis_win_strlen` |

## Notes on specific subsystems

- **Heap**: `RtlAllocateHeap` / `HeapAlloc` bump-allocate 16-byte-aligned blocks from the
  guest arena with a 16-byte header (requested size at -16, live marker at -8, matching the
  Windows header convention).
- **Sync**: `RTL_CRITICAL_SECTION` uses the x64 layout (LockCount 0x08, RecursionCount 0x0C,
  OwningThread 0x10, SpinCount 0x20); SRW locks are a single atomic u64 word; condition
  variables are a 4-byte sequence word in guest memory. Atomics run through the C shim with
  seq_cst ordering so guest Interlocked ops interoperate.
- **SEH**: `.pdata` RUNTIME_FUNCTION binary search, UNWIND_INFO interpretation for
  `UWOP_PUSH_NONVOL`, `UWOP_ALLOC_LARGE/SMALL`, `UWOP_SET_FPREG`, `UWOP_SAVE_NONVOL(_FAR)`,
  `UWOP_SAVE_XMM128(_FAR)`, `UWOP_PUSH_MACHFRAME`; `RtlVirtualUnwind`, `RtlUnwindEx` chain
  walking over dynamic tables (`RtlAddFunctionTable`), `__C_specific_handler` scope-table
  evaluation (including `__finally` sentinel handler RVA 1), simplified `__CxxFrameHandler3/4`
  FuncInfo IP-to-state / try-block lookup. Filter functions are guest code: the thunk layer
  invokes the filter when the handler returns disposition 1. `_initterm`/`_initterm_e` return
  without calling guest code for the same reason (`_initterm_collect` exports the collected
  pointer list).
- **printf**: `printf` (exported as `lysis_win_printf`) takes `(st, fmt, args_ptr, nargs)`
  because the MS x64 varargs registers are unpacked by the thunk layer; supported conversions
  are `%s %d %i %u %x %X %c %p %%`.
- **Threads**: `CreateThread` records the guest TID and returns a signaled thread handle; the
  translator (W1-11/W1-15) schedules the entry point. `WaitForSingleObject` /
  `WaitForMultipleObjects` wait on the handle table.
- **Files**: `CreateFileA/W`, `ReadFile`, `WriteFile`, `CloseHandle`, `GetFileSize`,
  `SetFilePointer`, and `NtCreateFile`/`NtReadFile`/`NtWriteFile`/`NtClose` map to host fds
  through the C shim. `Nt*` paths use `OBJECT_ATTRIBUTES.ObjectName` (UNICODE_STRING) and
  strip `\??\` / `\\?\` / `C:` prefixes.
