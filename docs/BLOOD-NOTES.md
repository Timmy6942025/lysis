# Blood 0.0.21 — Lysis capability probe (verified on Apple M4 Pro, macOS 27.2.1 arm64)

Everything below was compiled and run with `blood 0.0.21 (#6a1e4800, store vintage #84dcf744)`.
The working probe project is in this handoff folder (`package.blood`, `main.blood`, `src/*.blood`).
Run it with:

```sh
export PATH="$HOME/.blood/bin:$PATH"
cd <handoff>/probe        # copy out of the read-only artifacts tree first if you want a store
blood test
blood check
blood build
```

Observed finish-gate output for the whole probe:

```text
$ blood test
ok listed=0 picked=11 executed=10 passed=11 failed=0 skipped=0 refused=0 cached=1
$ blood check
ok: check
$ blood build
ok: built probe.main -> probe
```

---

## 0. Project manifest and `ffi` symbols

`package.blood` at the package root enables the C symbols and declares the method-level `@indirect`
pseudo-symbol (a trailing `*` does **not** match `@indirect`):

```blood
Package {
    name: "probe"
    version: "0.1.0"
    entry: "probe.main"
    ffi: Ffi { symbols: ["@indirect", "mmap", "mprotect", "munmap",
                         "pthread_jit_write_protect_np", "sys_icache_invalidate",
                         "dlopen", "dlsym"] }
    test_deps: [Dep { name: "verify", source: .Blood }]
}
```

`verify` is a release-shipped package (`blood pkg add verify --test`); it is test-only and pulls
no C code.

---

## 1. Local FFI: `extern service`, `std.Unsafe`, `std.ffi.{Ptr, MutPtr}`

All of these compile as declared in `src/ffi.blood`:

```blood
namespace probe

shareable extern service Libc {
    fn mmap(addr: u64, len: u64, prot: i32, flags: i32, fd: i32, off: i64) -> u64 = "mmap";
    fn mprotect(addr: u64, len: u64, prot: i32) -> i32 = "mprotect";
    fn munmap(addr: u64, len: u64) -> i32 = "munmap";
    fn pthread_jit_write_protect_np(enabled: i32) = "pthread_jit_write_protect_np";
    fn sys_icache_invalidate(start: u64, len: u64) = "sys_icache_invalidate";
    fn dlopen(path: u64, mode: i32) -> u64 = "dlopen";
    fn dlsym(handle: u64, sym: u64) -> u64 = "dlsym";
}
```

Facts verified:

- **`shareable` matters.** Without it a `fork { ... }` worker that calls the service is refused:
  `worker_violation: the worker reaches extern service probe.Libc, which is not declared shareable`.
  Mark it `shareable extern service` (only do this for thread-safe C functions).
- **`std.Unsafe` is a capability, not a flag.** `Ptr::from_raw`, `read`, `write`, `MutPtr::from_raw`,
  `write_at` etc. need `needs { std.Unsafe }` on the helper and `provide { std.Unsafe } { ... }` at
  the test root. Calling `MutPtr.from_raw` without it is rejected:
  `service_wiring: this call needs std.Unsafe ...`.
- **Raw memory access is typed and simple:**

```blood
let w = std.ffi.MutPtr.from_raw<u32>(page)
w.write_at(0, 0x5280_0540)                  // write u32 at page + 0
let p = std.ffi.MutPtr.from_raw<u32>(data)
p.write_at(0, 0xCAFE_BABE)
```

- **Extern errno mapping works.** Declaring an extern op with `fails { std.os.Errno }` turns a
  negative C return into a failure carrying `std.os.Errno { code }` (`code` is the positive errno):

```blood
extern service ErrnoTest {
    fn mprotect(addr: u64, len: u64, prot: i32) -> i32 fails { std.os.Errno } = "mprotect";
}
let code = try { ErrnoTest.mprotect(0x1000, 4096, 1)?; 0 } catch { std.os.Errno { code } => code }
```

  Verified with a passing test (`code != 0`). Note `std.os.Errno` is a **struct** (`{ code: i32 }`),
  not a one-variant enum, so write `std.os.Errno { code }` in patterns and `fails { std.os.Errno }`.
- C string constants: `c"strlen"` gives a static `std.ffi.CStr`; `.as_ptr()` yields the `u64` address
  to pass to `dlsym`. `dlopen(0, 2)` returned a non-zero handle and `dlsym(handle, c"strlen".as_ptr())`
  returned a non-zero pointer (test `dlopen dlsym and mprotect` passes).

---

## 2. JIT execution via `@indirect` (MAP_JIT + W^X + icache)

Declare the indirect call ops in a `shareable extern service` (same pattern as `pkg/jni`):

```blood
pub shareable extern service JitCall {
    @indirect priv fn call0(fp: u64) -> u64;
    @indirect priv fn call1(fp: u64, a: u64) -> u64;
    @indirect priv fn call2(fp: u64, a: u64, b: u64) -> u64;
}
```

`@indirect` symbols must be listed in `ffi.symbols` as `"@indirect"`. Callers declare
`needs { Libc, std.Unsafe, JitCall }` and tests wire `provide { std.Unsafe } { provide { Libc, JitCall } { ... } }`.

Verified constants on macOS arm64:

```blood
pub const PROT_RWX: i32 = 7       // PROT_READ|PROT_WRITE|PROT_EXEC
pub const MAP_JIT_FLAGS: i32 = 0x1802 // MAP_PRIVATE(2)|MAP_ANON(0x1000)|MAP_JIT(0x800)
```

Minimal emitters that passed (`src/ffi.blood`, test `jit mov 42 and add args`):

```blood
priv fn emit_page(words: [u32]) -> u64 needs { Libc, std.Unsafe, JitCall } fails { JitError } {
    let page = Libc.mmap(0, 4096, PROT_RWX, MAP_JIT_FLAGS, -1, 0)
    if page == std.u64.MAX { fail .MmapFailed }
    Libc.pthread_jit_write_protect_np(0)
    let w = std.ffi.MutPtr.from_raw<u32>(page)
    let i: u64 = 0
    for word in words {
        w.write_at(i, word)
        i += 1
    }
    Libc.sys_icache_invalidate(page, words.len() * 4)
    Libc.pthread_jit_write_protect_np(1)
    page
}
```

Measured results (all asserted in passing tests):

| Emitted ARM64 words | Call | Result |
|---|---|---|
| `0x5280_0540`, `0xD65F_03C0` (`mov w0,#42; ret`) | `JitCall.call0(page)` | **42** |
| `0x8B01_0000`, `0xD65F_03C0` (`add x0,x0,x1; ret`) | `JitCall.call2(page, 40, 2)` | **42** |
| `0xD282_4680`, `0xD65F_03C0` (`movz x0,#0x1234; ret`) | `JitCall.call0(page)` | **0x1234** (u64 return) |
| `0xB940_0000`, `0xD65F_03C0` (`ldr w0,[x0]; ret`) | `JitCall.call1(page, data_ptr)` on a page holding `0xCAFE_BABE` | **0xCAFE_BABE** (pointer argument) |

`munmap` is called after each call; the test page is 4096 bytes.

Gotchas:

- `mmap` failure is `-1` == `std.u64.MAX`; check for it explicitly (we surface a local
  `@derive(Copy, Show) enum JitError { MmapFailed }`).
- `let mut` is rejected (`old_syntax`); locals are mutable by default.
- `@indirect` ops can be `priv` inside the service; public callers need wrapper functions.
- Calling JIT code from a worker thread works once the services are `shareable`:
  see §5.

---

## 3. SIMD scanning and `std.SoA`

### 3.1 `std.simd.u8x32` — prefix/opcode scanning

`u8x32` supports `load_slice([u8], at)`, `splat`, lane-wise `==` (returns `simd<bool, 32>`),
`in_range(v, lo, hi)` (returns `simd<bool, 32>`), and `std.simd.boolx32.bitmask(m) -> u32`.
Find the first matching lane with `std.u64.trailing_zeros(bits.to_u64())`:

```blood
pub fn find_byte(bytes: [u8], needle: u8) -> u64 {
    let i: u64 = 0
    let n = bytes.len()
    while i + 32 <= n {
        let v = std.simd.u8x32.load_slice(bytes, i)
        let m = v == std.simd.u8x32.splat(needle)
        let bits = std.simd.boolx32.bitmask(m)
        if bits != 0 {
            return i + std.u64.trailing_zeros(bits.to_u64())
        }
        i += 32
    }
    while i < n { if bytes[i] == needle { return i } i += 1 }
    n
}

pub fn any_rex_prefix(bytes: [u8]) -> bool {
    let i: u64 = 0
    let n = bytes.len()
    while i + 32 <= n {
        let v = std.simd.u8x32.load_slice(bytes, i)
        let m = std.simd.u8x32.in_range(v, 0x40, 0x4F)
        if std.simd.boolx32.bitmask(m) != 0 { return true }
        i += 32
    }
    while i < n { let b = bytes[i]; if b >= 0x40 && b <= 0x4F { return true } i += 1 }
    false
}
```

Both are tested (`simd byte scanning and u32 probe` passes; found byte 67 in a 100-byte buffer,
REX range scan true/false cases correct).

### 3.2 `std.simd.u32x8` — SoA column probing

```blood
pub fn find_u32(xs: [u32], target: u32) -> u64 {
    let i: u64 = 0
    let n = xs.len()
    while i + 8 <= n {
        let v = std.simd.u32x8.load_slice(xs, i)
        let m = v == std.simd.u32x8.splat(target)
        let bits = std.simd.boolx8.bitmask(m)
        if bits != 0 { return i + std.u64.trailing_zeros(bits.to_u64()) }
        i += 8
    }
    while i < n { if xs[i] == target { return i } i += 1 }
    n
}
```

Verified: finds 1234 at index 27 of a 40-element `Vec<u32>` (`view_of()` passed as `[u32]`).

**Gotcha — `u64x4` does not exist in `std.simd`.** The 0.0.21 `std.simd` namespace defines
`u8x16/u8x32/u8x64`, `u16x16`, `u32x4/u32x8`, `i8/i16/i32`, `f16/f32/f64`, `boolx*` — there is
**no** `std.simd.u64x2`/`u64x4` helper namespace (checked via `blood map --sig 'std.simd*'`).
`simd<u64, 4>` parses as a type, but there is no `splat`/`from_array`/`load_slice` for it and
arrays do not coerce:

```text
[check] rejected type_mismatch: expected `simd<u64, 4>`, found `simd<u8, 32>`
[check] rejected type_mismatch: expected `simd<u64, 4>`, found `[u64; 4]`
```

Workaround: probe `u32` fields (`hotness: u32`, or split 64-bit columns into low/high `u32` SoA
columns and scan with `u32x8`), and use `u8x32` for byte scanning.

**Gotcha — `u8x32.reduce_add` wraps at 256.** It returns a `u8`; per 32-byte chunk it adds modulo
256. Summing chunks as `u64` does not recover the true total (test initially expected 10209, got
291 = the sum of per-chunk wrapped results). Use a wider lane type or accumulate widened lanes.

### 3.3 `@derive(std.SoA)`

```blood
@derive(Copy, std.SoA)
pub struct BlockMeta {
    guest_rip: u64
    host_pc: u64
    hotness: u32
}

let t = BlockMeta.SoA.new()
t.push(BlockMeta { guest_rip: 0x1000, host_pc: 0x2000, hotness: 1 })
let n = t.len()
let rip = t.guest_rip[0]          // columns are fields of the SoA struct
let h = t.hotness[0]               // Vec<u32> column
let popped = t.pop()               // Option<BlockMeta>
```

Verified (test `soa columns and pop` passes). The generated type is `BlockMeta.SoA` with
`new/with_capacity/push/pop/len/is_empty/reserve/clear/truncate/swap_remove/set/view_of/
view_of_mut/get_view/iter` and `Default`. **Columns are `priv Vec<F>` sealed to the type's home
namespace**, so access them as fields only inside that namespace (or add your own accessor/view
functions in the same namespace). Use `t.column.view_of()` to get a `[F]` slice for SIMD probing.

---

## 4. `verify.spec` model checking and `std.Tape` fuzzing

Add `verify` as a test dependency (`blood pkg add verify --test`).

### 4.1 Model

```blood
@derive(Copy, Eq)
pub enum CounterAct { Inc, Reset }

pub struct CounterModel {}

impl verify.Named<CounterAct> for CounterModel {
    fn action_name(m: CounterModel, a: CounterAct) -> str {
        match a { .Inc => "inc", .Reset => "reset" }
    }
}

impl verify.Model<u64, CounterAct> for CounterModel {
    fn init(m: CounterModel, mut out: Vec<u64>) { out.push(0) }
    fn actions(m: CounterModel, s: u64, mut out: Vec<CounterAct>) {
        if s < 8 { out.push(.Inc) }
        out.push(.Reset)
    }
    fn step(m: CounterModel, s: u64, a: CounterAct) -> Option<u64> {
        match a {
            .Inc => if s < 8 { .Some(s + 1) } else { .None }
            .Reset => .Some(0)
        }
    }
}
```

Drive it (must bind the returned `Space`, not discard it):

```blood
test "verify.spec proves counter model" {
    let m = CounterModel {}
    let sp = verify.spec<CounterModel, u64, CounterAct>(m)
    let opts = verify.ExploreOptions { name: "counter", deadlock: false }
    let space = sp.explore(opts)
    assert space.states_len() > 0
}
```

`Model<S, A>` methods: `init(m, mut out: Vec<S>)`, `actions(m, s, mut out: Vec<A>)`,
`step(m, s, a) -> Option<S>`, `check(m, s, mut broken: Vec<FailureId>)` (defaults to none).
The model also needs `verify.Named<A>` (`action_name`) for exploring/campaigns. `sp.explore`
asserts `Proved`; use `sp.try_explore` for a `Proof` you inspect (e.g. `.verdict`,
`assert_proved()`), and `spec.fold()` before explore for symmetry folding. Other drivers:
`sp.liveness`, `sp.conform`, `sp.refine`, `sp.linearizable`, `sp.campaign`.

### 4.2 `verify.property` and direct `std.Tape`

```blood
test "verify.property zigzag round-trip" {
    verify.property(seed: 494, trials: 200) { mut t =>
        let bits = t.draw<u64>()
        ((bits << 1) >> 1) == (bits & 0x7FFF_FFFF_FFFF_FFFF)
    }
}

test "std.Tape direct property" (seed: u64, mut t: std.Tape) {
    let n = t.uint_span(0, 100)
    let m = t.uint_span(0, 100)
    assert n <= 100 && m <= 100
}
```

Verified: `verify.property` passes 200 trials; a `(seed: u64, mut t: std.Tape)` test is
automatically run on the VM engine with 8 seeds (`pass cases=8`). `std.Tape` methods include
`draw<T>()`, `bool()`, `pick(n)`, `uint_span(lo, hi)`, `int_span`, `bytes(max)`, `ascii(max)`,
`vec(max, elem)`, `assume`, `show`. Use `verify.compare` / `verify.check_compare` for fast-vs-oracle
differential fuzzing with shrinking.

---

## 5. Concurrency: tasks, atomics, channels, JIT on a worker thread

Tasks need `needs { std.tasks.Tasks }` and a `provide { std.tasks.PoolTasks }` root in tests/main.

```blood
pub fn jit_on_worker() -> u64 needs { Libc, std.Unsafe, JitCall, std.tasks.Tasks } {
    scope {
        let t = fork { jit_mov42() ?? 0 }
        std.tasks.Task.join_ok(move t)
    }
}

test "fork calls jit code on a worker thread" {
    provide { std.Unsafe } {
        provide { Libc, JitCall, std.tasks.PoolTasks } {
            assert jit_on_worker() == 42
        }
    }
}
```

Verified: the JIT function executes on an OS worker thread and returns 42.
Both `Libc` and `JitCall` are `shareable` so the worker can reach them.

Atomics and channels across `fork` (test `atomic and channel across fork` passes):

```blood
let counter = Atomic.new(0u64)
scope {
    let a = fork { counter.fetch_add(1, .Relaxed) }
    let b = fork { counter.fetch_add(1, .Relaxed) }
    let _ = std.tasks.Task.join_ok(move a)
    let _ = std.tasks.Task.join_ok(move b)
}
assert counter.load(.SeqCst) == 2

let ch = std.sync.Channel.new<u64>(4)
let s = ch.sink()
scope {
    let p = fork { std.sync.Sink.send(s, 7).is_ok() }
    let got = try { std.sync.Channel.recv(ch)? } catch { std.sync.ChannelClosed => 0 }
    assert got == 7
    assert std.tasks.Task.join_ok(move p)
}
std.sync.Sink.release(move s)
std.sync.Channel.release(move ch)
```

Gotchas:
- `Channel` / `Sink` / `Receiver` are `linear`: the compiler rejects scope exit without
  `Sink.release(move s)` and `Channel.release(move ch)` (`linear_not_consumed`).
- `Channel.recv(ch)` fails `std.sync.ChannelClosed`; inside `try { ... }` write `recv(ch)?`.
- `Task.join_ok` is `std.tasks.Task.join_ok` (not prelude). `fork { ... }` closures are
  second-class; don't store them.
- `Sink.send` returns `Result<(), SendError<T>>`; `.is_ok()` gives a discardable `bool`.
- Ordered memory: use `.Relaxed` for counters and `.SeqCst`/fences where you need TSO/SC edges.

---

## 6. Refinement types, `@overflow(wrap)`, `@budget`, `view`, `@repr(C)`, `@derive(Copy)`

All in `src/types.blood`, test `refinement, wrap, budget, view, repr` passes.

```blood
pub type ArmReg = u8 where self <= 31

pub fn arm_reg(n: u8) -> Option<ArmReg> { ArmReg.check(n) }
pub fn arm_reg_clamped(n: u8) -> ArmReg {
    if n <= 31 { ArmReg(n) } else { ArmReg(0) }
}

@overflow(wrap)
pub fn add_wrap(a: u8, b: u8) -> u8 { a + b }

@budget(max_heap_allocs: 0)
pub fn no_alloc(a: u64, b: u64) -> u64 { a + b }

pub fn pick(xs: [u8], i: u64) -> view u8 { xs[i] }

@repr(C)
@derive(Copy, Eq)
pub struct CpuState {
    gprs: [u64; 4]
    rip: u64
    flags: u32
}
```

Verified facts:

- `ArmReg.check(n)` returns `Option<ArmReg>`; `ArmReg(31)` ok, `arm_reg(32)` is `.None`.
- Constructing `ArmReg(200)` **traps** (`blood run`: `blood trap: assertion_failed`, exit 101).
  Use `.check` when you want fallibility.
- `@overflow(wrap)` on `u8`: `add_wrap(255, 1) == 0` (uses wrapping `+`; default is checked
  overflow trap).
- `@budget(max_heap_allocs: 0)`: a clean arithmetic function passes; a function that allocates
  (`Vec.new()` + `push`) traps `heap_budget_exceeded` at runtime (exit 101). Put budgets on a
  private wrapper/leaf as the guide recommends.
- `view` slices: return type `-> view u8`, return `xs[i]`; caller keeps the lender (`data`) alive.
- `@repr(C)` + `@derive(Copy)` works on a struct containing `[u64; 4]`; `std.mem.size_of<CpuState>()`
  is 48 bytes (32 + 8 + 4 rounded to 8-byte alignment).
- `@derive(Copy)` structs copy at call boundaries (`copy_state(st)` returns a value).

---

## 7. Things that do NOT work as expected (traps, refusals, missing APIs)

| Attempt | Exact error / behavior | Workaround |
|---|---|---|
| `let mut x = ...` | `old_syntax: let mut was removed; write let instead` | Locals are mutable until borrowed; params use `mut`/`move` at call site |
| `Task.join_ok` bare | `unbound_name: Task is not bound; did you mean std.tasks.Task?` | Qualify `std.tasks.Task.join_ok` |
| `Sink`/`Channel` bare | `unbound_name` | Qualify `std.sync.Sink`, `std.sync.Channel` |
| `fail .Errno` on `fails { std.os.Errno }` | `unsupported_type: .Errno is not a variant ... std.os.Errno` | `std.os.Errno` is a struct `{ code: i32 }`; declare the extern with `fails { std.os.Errno }` (auto-fail) or define your own error enum |
| `catch { JitError { .. } => }` | `unsupported_pattern: enum cannot be matched with a struct pattern` | Match the variant: `JitError.MmapFailed =>` |
| `extern service` used in `fork` | `worker_violation: ... not declared shareable` | `shareable extern service` (only for thread-safe C) |
| `std.ffi.MutPtr.from_raw` without `std.Unsafe` | `service_wiring: this call needs std.Unsafe` | `needs { std.Unsafe }` + `provide { std.Unsafe } { ... }` at root |
| Separate `provide { std.Unsafe, Libc, JitCall, ... }` | wiring refused; `JitCall` not visible | Nest: `provide { std.Unsafe } { provide { Libc, JitCall, ... } { ... } }` |
| `std.simd.u64x4` | no such namespace (no `u64x*` in `std.simd` at 0.0.21); `simd<u64,4>` has no helpers and no array coercion | Probe `u32` columns with `u32x8`, or split 64-bit values into low/high `u32` SoA columns |
| `std.simd.u8x32.reduce_add` | Returns `u8`; wraps modulo 256 per 32-byte chunk (no error) | Widen first or accumulate via wider lanes / arrays |
| `mprotect` to add `PROT_EXEC` on a plain `mmap` page | Returns `-1` (`EACCES`, errno 13) on macOS 27 arm64 (verified with C and Blood) | Use `MAP_JIT` + `pthread_jit_write_protect_np(0/1)` for W^X; do not rely on mprotect |
| `mprotect` changing prot on a `MAP_JIT` page | Also returns `-1` `EACCES` (even when toggling write protect) | Keep the page mapped RWX+`MAP_JIT`; gate writes with `pthread_jit_write_protect_np` |
| `sp.explore(opts)` as a bare statement | `type_mismatch` at the test root (the returned `Space` is not discardable) | Bind it: `let space = sp.explore(opts)` |
| `verify.property` / Tape test | Works; `(seed: u64, mut t: std.Tape)` automatically runs on VM engine (8 seeds) | No change needed; use `--engine native` only for non-Tape code |
| `std.Unsafe` raw pointer to local | No `&local`/address-of syntax found; take the address of a `MAP_JIT`/`mmap` buffer or other FFI-returned pointer and `MutPtr.from_raw` it | Allocate a scratch page with `mmap`, or pass a slice `@ptr` to an extern |
| `Channel`/`Sink` not released | `linear_not_consumed: linear value ch must be consumed before scope exit` | `Sink.release(move s)` / `Channel.release(move ch)` |
| `Channel.recv` inside `try` | `unhandled_failure: ... add ?` | `try { Channel.recv(ch)? } catch { ChannelClosed => ... }` |
| SoA `get_view(i).field` | `unknown_field: no field on this type` — `Ref` does not expose field names directly | Index the columns (`t.guest_rip[i]`), or iterate `for row ...`/`pop` returning the row struct; columns are sealed to the type's home namespace |

**Other notes for the spine / Wave 1**

- `dbg(x)` works in tests and prints to stderr; `blood run` traps print `blood trap: <code>` and
  exit 101.
- All the code above is in the handoff project; `blood check`, `blood lint` (warnings only:
  `unwired_export` in this probe), `blood test`, `blood build` all succeed.
- No inline asm is needed: emitting ARM64 words into a `MAP_JIT` page and calling through
  `@indirect` is verified end to end, including pointer arguments, u64 returns, and worker-thread
  execution.

---

## Blood 0.0.23 notes (2026-12-25)

- Workspace cache moved to `<cache>/v1/ws/<key>/f36/`; `.blood/` stores are ignored. `OLDEST_CHECKOUT_PIN` is now 0.0.23, and git dependency receipts moved to the new cache layout.
- New lowering check rejects `@export` names that collide with Blood runtime globals. `CloseHandle`, `CreateFileW`, and `GetEnvironmentVariableW` now collide in lysis; they are exported under `lysis_win_` via the existing prefix convention, and `tools/win/gen_registry.py` maps the Windows names back.
- New `blood rewrite --pass` surface passes: `namespace-semicolon`, `bare-match-variant`, `callable-type`, and `attribute-syntax` report 0 changes on `src/`; `explicit-visibility` applies cleanly (429 edits across 31 files) and is landed separately.
- The 0.0.23 codegen fixes (triangular pair loop #4872, ARM64 SIMD checked-int overflow #5140) did not change lysis test or differential results; `blood test` 888/888, diff 43/43, rootfs 9/9, litmus 4/4, bench min 97.09%.

---

## Blood 0.0.26 notes (2026-12-30)

- Silent pattern change (#7118): `{ CONST }` in struct/variant patterns (`match`, `is`, `let`, `catch`, `quote`) now always binds a local; `{ CONST: CONST }` matches a const or unit variant. Audit of lysis found no shorthand collisions: 1074 `const` names vs 553 struct fields and 994 enum variants, zero intersections; `blood rewrite --to 0.0.26 --from 0.0.25` reported 0 files changed and 7 informational `std.Tape` notes on fuzz tests (they return cleanly; no `reject()`/`assume(false)`).
- New `undeclared_dep` check rejects `test_deps` references from non-test sources. The verify.spec models under `verify/` (`eflags_model.blood`, `prefix_model.blood`, `tso_model.blood`) are non-test files, so `verify` moved from `test_deps` to `deps` in `package.blood` (`package.lock` drops `test_only`).
- New reserved-symbol check rejects `@export("GetModuleFileNameW")`; it is re-exported as `lysis_win_GetModuleFileNameW` (same prefix convention as 0.0.23) and `src/win32/registry.blood` was regenerated with `tools/win/gen_registry.py` (the Windows import name stays `GetModuleFileNameW`).
- `blood pkg update` refreshed the verify dep to v0.0.26 (commit 5e39bf1); `skills/blood/` synced to the 0.0.26 snapshot (adds `references/packages.md`). Dropped/renamed APIs (`bytes.Writer`, `WyHash`, `tag"..."`, `Vec.cap`, `MmapAdvice`, `gzip.Bits`) are unused in lysis.
- Gates on 0.0.26 (branch `feat/blood-0.0.26`, load ~2-8): `blood test` 907/0, `blood check` ok, `blood lint` existing warnings/advice only, diff 43/43, rootfs 9/9, litmus 4/4, AVX2 4/4 100.42%, emit best-of-5 791 MB/s PASS (A/B 794/786/793 vs main 785/781/783), RSS 0.188 MiB PASS, bench 20 reps min 99.17% PASS, gfx samples headless rc=0 (`d3d11_scene` ff4040ff/1a2633ff), D3D11 doom 980 frames fps_x100 6889 DOOMREADBACK px==game, OpenLara 984/979/979, timedemo A/B 24 interleaved reps x2 neutral (-0.33%/-0.44% median, 9/24 wins each), baseline build 1,268,738 B OK (normal build 434 beyond-ARMv8.0-A findings vs 428 on 0.0.25), cross-target IR 88/91 shards + zig cc 10/10. Binary 1,302,850 -> 1,319,378 B (+16,528 B).
