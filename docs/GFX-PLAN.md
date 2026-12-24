# Graphics routing plan — DirectX → DXVK / VKD3D-Proton → Vulkan / MoltenVK

Status: W1-19 seam design + implementation (2026-12-24). Owner: `src/gfx/*.blood`,
`tests/gfx_tests.blood`, this document. References: the W0-6 handoff `WIN32-SURFACE.md` §5, [PE32-LOADER.md](PE32-LOADER.md),
[SPEC.md](SPEC.md).

## 1. The path

```mermaid
flowchart TD
  G["Game EXE (x86-64 PE, guest)"] -->|"imports d3d11/dxgi/d3d9/d3d12"| RT["src/gfx/routing.blood"]
  RT -->|"d3d11.dll → dxvk_d3d11.dll"| DXVK["DXVK x86-64 PE (guest under DBT)"]
  RT -->|"dxgi.dll → dxvk_dxgi.dll"| DXVK
  RT -->|"d3d9.dll → dxvk_d3d9.dll"| DXVK
  RT -->|"d3d12.dll + d3d12core.dll"| VKD["VKD3D-Proton x86-64 PE (guest under DBT)"]
  DXVK -->|"vkGetInstanceProcAddr / vkGetDeviceProcAddr"| VK["guest vulkan-1.dll (our thunk layer)"]
  VKD --> VK
  VK -->|"AAPCS64 host thunk (src/gfx/vulkan.blood)"| MV["MoltenVK 1.4.2 (native arm64 dylib)"]
  MV -->|"VK_EXT_metal_surface"| MTL["CAMetalLayer / Metal 3"]
  DXVK -.->|"phase 2: native arm64 build + COM proxies"| MV
```

Nothing in `src/gfx/` runs in the translator hot path: the Vulkan table is read only at
`GetProcAddress`-style resolution, and D3D calls go straight to the guest DXVK/VKD3D PE (phase 1).

## 2. What this seam ships

| file | contents |
|---|---|
| `src/gfx/routing.blood` | Windows DLL → implementation table (`Provider` = `.Dxvk`, `.Vkd3d`, `.Thunk`, `.D3dCompiler`), case-insensitive lookup, `.dll` optional |
| `src/gfx/vulkan.blood` | 229-entry Vulkan export table (guest name → MoltenVK symbol, call level, special case), `ProcScope` filtering, extension rewrite/filter policy, `Library` dlopen/dlsym, host-call ARM64 thunk emitter, `MetalSurfacePlan` |
| `src/gfx/dxgi.blood` | DXGI constants, GUIDs + `Guid.to_bytes`, `IDXGIFactory`/`IDXGISwapChain`/`IDXGIAdapter` vtable order, minimal `Factory`/`Swapchain` surface state machine |
| `src/gfx/d3d11.blood` | `d3d11.dll` exports, driver/feature-level constants, `ID3D11Device` vtable order (43 entries) |
| `src/gfx/d3d12.blood` | `d3d12.dll` exports, D3D12 constants, interface ids, `ID3D12Device` vtable order (44 entries) |
| `src/gfx/d3d9.blood` | `d3d9.dll` exports, `D3DPRESENT_PARAMETERS` model, `IDirect3D9`/`IDirect3DDevice9` vtable prefixes |
| `tests/gfx_tests.blood` | 15 unit tests + 2 live MoltenVK smoke tests |

## 3. DLL routing table

`lysis.gfx.routing.find("D3D11.dll")` (case-insensitive, `.dll` omissible) returns an id; helpers
give the guest PE to map and the phase-2 native replacement:

| requested | guest PE (phase 1) | provider | native (phase 2) |
|---|---|---|---|
| `d3d8.dll` | `dxvk_d3d8.dll` | DXVK | `dxvk_d3d8.dylib` |
| `d3d9.dll` | `dxvk_d3d9.dll` | DXVK | `dxvk_d3d9.dylib` |
| `d3d10core.dll` | `dxvk_d3d10core.dll` | DXVK | `dxvk_d3d10core.dylib` |
| `d3d11.dll` | `dxvk_d3d11.dll` | DXVK | `dxvk_d3d11.dylib` |
| `dxgi.dll` | `dxvk_dxgi.dll` | DXVK | `dxvk_dxgi.dylib` |
| `d3d12.dll` | `d3d12.dll` | VKD3D-Proton | `vkd3d_proton_d3d12.dylib` |
| `d3d12core.dll` | `d3d12core.dll` | VKD3D-Proton | `vkd3d_proton_d3d12core.dylib` |
| `vulkan-1.dll` | `vulkan-1.dll` (our stub module) | Thunk | `libMoltenVK.dylib` |
| `d3dcompiler_47.dll` | `d3dcompiler_47.dll` | Wine d3dcompiler | `d3dcompiler_47.dylib` |
| `d3d9on12.dll` | `dxvk_d3d9.dll` | DXVK | `dxvk_d3d9.dylib` |

The PE loader resolves the game's imports through this table: the routed file is looked up beside
the game EXE first, then `system32` (so a DXVK DLL dropped next to the EXE wins, and our builtin
`vulkan-1.dll` thunk serves DXVK's Vulkan imports). Unknown modules are not handled here.

## 4. Vulkan thunk layer (`vulkan-1.dll` → MoltenVK)

### 4.1 Library

MoltenVK 1.4.2 is installed user-level on this Mac:

```sh
~/.homebrew/bin/brew install molten-vk vulkan-headers
# /Users/Timothy/.homebrew/lib/libMoltenVK.dylib  (545 exported vk* symbols)
# /Users/Timothy/.homebrew/Cellar/vulkan-headers/1.4.370.0  (reference headers)
```

MoltenVK exports the full Vulkan 1.3 core + supported extension entry points directly (no Khronos
loader needed — lysis is the loader). `vulkan.open_moltenvk()` searches, in order:
`$LYSIS_MOLTENVK`, `$HOME/.homebrew/lib/libMoltenVK.dylib`, `./tools/gfx/libMoltenVK.dylib`
(vendored fallback), `/usr/local/lib/libMoltenVK.dylib`, then the default dyld name.

### 4.2 Export table

`src/gfx/vulkan.blood` holds 229 guest names: Vulkan 1.0–1.3 core (instance, physical device,
device, queue, memory, buffers, images, samplers, shaders, pipelines, descriptor sets, render
passes, framebuffers, command pools/buffers, all `vkCmd*` used by DXVK, fences, semaphores, events,
queries, debug utils, private data), swapchain/WSI, plus KHR aliases (`vkQueueSubmit2KHR`,
`vkCmdPipelineBarrier2KHR`, `vkGetSemaphoreCounterValueKHR`, `vkGetBufferDeviceAddressKHR`, …).
Every non-special entry is verified to `dlsym` non-zero against MoltenVK 1.4.2 by a test.

Each entry has:
- `ProcLevel` (`.Global`, `.Instance`, `.Device`) — drives proc-address filtering;
- `Special` (`.Pass`, `.ProcAddr`, `.Win32Surface`, `.Win32Present`).

### 4.3 Proc-address filtering (spec behaviour DXVK relies on)

`resolve(lib, scope, name)` returns `None` when the scope forbids the call, mirroring
`vkGetInstanceProcAddr`/`vkGetDeviceProcAddr`:

| scope | returned levels |
|---|---|
| `.GlobalOnly` (`vkGetInstanceProcAddr(NULL, name)`) | `.Global` only |
| `.Any` (`vkGetInstanceProcAddr(instance, name)`) | all |
| `.DeviceOnly` (`vkGetDeviceProcAddr(device, name)`) | `.Device` only |

Special entries: `vkGetInstanceProcAddr`/`vkGetDeviceProcAddr` (`.ProcAddr`) and
`vkGetPhysicalDeviceWin32PresentationSupportKHR` (`.Win32Present`) are answered by our dispatch
(`host == 0`); `.Win32Surface` resolves to MoltenVK's `vkCreateMetalSurfaceEXT`.

### 4.4 Windows → Metal rewrite

- `vkCreateWin32SurfaceKHR` → `vkCreateMetalSurfaceEXT`. The thunk takes the guest HWND, looks up the
  `NSWindow`/`NSView` from the user32 window table and reads its `CAMetalLayer`; `plan_win32_surface`
  packages `{ structure_type = 1000217000, flags = 0, layer, hwnd }` for the
  `VkMetalSurfaceCreateInfoEXT`.
- `vkEnumerateInstanceExtensionProperties` advertises `VK_KHR_win32_surface` (synthesized) so the
  Windows DXVK/VKD3D sees its expected WSI; `rewrite_instance_extension` maps it to
  `VK_EXT_metal_surface` in the enabled list and drops `VK_KHR_xlib_surface`/`xcb_surface`/
  `wayland_surface`.
- `vkCreateInstance`: `portability_flags(requested)` ORs in
  `VK_INSTANCE_CREATE_ENUMERATE_PORTABILITY_BIT_KHR` (0x1) so MoltenVK's portability ICD is listed.
- `vkEnumerateDeviceExtensionProperties`/`vkCreateDevice`: `device_extension_supported(name)` drops
  extensions MoltenVK does not implement (mesh shaders, ray tracing, shader object, GPL, tile image,
  fragment density map, and the `VK_NV_*`/`VK_AMD_*`/`VK_INTEL_*` families) so enumeration reports
  them unavailable and DXVK/VKD3D take fallbacks.

### 4.5 Call path (MS x64 guest → AAPCS64 MoltenVK)

Vulkan's ABI is pointer and 32/64-bit-integer neutral, so a call needs no per-argument conversion:
the guest stub reads the Microsoft x64 arguments (RCX, RDX, R8, R9, stack), the runtime writes
`target, arg0..arg7` into a 9-word state block and branches through the host thunk. For the native
side, `vulkan.emit_host_thunk` emits:

```
ldr x9, [x0, #0]      ; target
ldr x1..x7, [x0, #16..#64]
ldr x0, [x0, #8]      ; arg0 (last, overwrites the state pointer)
br  x9
```

`emit_host_thunk` is pure code generation; the caller writes the buffer into a 64-byte MAP_JIT
region (`lysis.runtime.write_code_buf`), sets `state` in a `Cpu` and calls
`lysis.runtime.call_block(region, 0, cpu)` — which hands `&state[0]` to the thunk in X0. Keep the
`std.Unsafe` capability at the runtime root (not in `src/gfx/`); the smoke test drives this path
directly. The production runtime will cache one prepared thunk; W1-15's generated stubs will
replace the direct host-call path. On macOS the state block carries pointers into the guest address space, which
is native (same address space) — only COM proxies (phase 2) need guest-side object memory.

## 5. Phase 1 — guest DXVK / VKD3D-Proton under the DBT

1. Vendor or place DXVK x64 Windows DLLs (`dxvk_d3d8.dll`, `dxvk_d3d9.dll`, `dxvk_d3d10core.dll`,
   `dxvk_d3d11.dll`, `dxvk_dxgi.dll`) and VKD3D-Proton (`d3d12.dll`, `d3d12core.dll`) next to the
   game EXE (or in `system32` of the game rootfs). `d3dcompiler_47.dll` (Wine x86-64) for runtime
   HLSL compilation.
2. The PE loader serves `vulkan-1.dll` from our thunk module: exports `vkGetInstanceProcAddr`,
   `vkGetDeviceProcAddr`, plus every table name as a guest trap stub. Imports resolve through
   `routing.find`.
3. `GetProcAddress` on `d3d11.dll`/`dxgi.dll` returns DXVK's own exports (`D3D11CreateDevice`,
   `D3D11CreateDeviceAndSwapChain`, `CreateDXGIFactory1`, …) because those DLLs are the routed
   implementations. `dxgi` COM objects are DXVK's own guest vtables — no COM proxy is needed in
   phase 1.
4. Boot order / tests: (a) `dxgi.dll` factory + adapter enumeration; (b) D3D11 device + swapchain
   clear to colour; (c) triangle; (d) D3D9 test app; (e) D3D12 smoke; (f) real game.
5. Guest-visible environment knobs pass through unchanged: `DXVK_LOG_LEVEL`, `DXVK_HUD`,
   `DXVK_CONFIG_FILE`, `DXVK_FEATURE_LEVEL`, `DXVK_FILTER_DEVICE_NAME`, `VKD3D_CONFIG`,
   `VKD3D_FEATURE_LEVEL`, `VKD3D_SHADER_CACHE_PATH`. Host MoltenVK knobs: `MVK_CONFIG_LOG_LEVEL`,
   `MVK_CONFIG_SYNCHRONOUS_QUEUE_SUBMITS=0`, `MVK_CONFIG_USE_METAL_ARGUMENTS_BUFFERS=1`,
   `MVK_CONFIG_RESUME_LOST_DEVICE=1`, `MVK_CONFIG_PREFILL_METAL_COMMAND_BUFFERS=1`.
6. Swapchain path: `CreateWindowExW` creates an `NSWindow` whose content view is backed by a
   `CAMetalLayer` from the start. `vkCreateWin32SurfaceKHR` builds the Metal surface from that
   layer; `vkCreateSwapchainKHR`/`vkAcquireNextImageKHR`/`vkQueuePresentKHR` pass straight through
   MoltenVK. Window state lives in the user32 seam; `dxgi.Swapchain` mirrors desc/present/resize for
   the routing layer and tests.

## 6. Phase 2 — native arm64 DXVK + COM proxies

Trigger: phase-1 DBT cost on CPU-bound D3D11/D3D12 titles (expect 1.5–3× on DXVK's CPU side).

A native DXVK build calls MoltenVK directly (AAPCS64). The game is x86-64 guest code, so every COM
object handed to the game becomes a guest-mode COM proxy: guest memory holds the object header and a
guest vtable whose slots are x86-64 trap stubs, one per method. Each stub traps with
`(object_id, method_index)`; the runtime maps it to the native method, with `this` = the native
object from `object_id`, arguments converted by W1-15's generated stubs, and the result converted
back. `QueryInterface` selects the native interface by IID; `Map`/`GetBuffer`/`GetDesc` and PSO
blobs need guest-visible buffers that we own and copy across.

The vtable orders the generator needs are already in this seam: `dxgi.IDXGIFACTORY_METHODS` (12),
`dxgi.IDXGISWAPCHAIN_METHODS` (15), `dxgi.IDXGIADAPTER_METHODS` (10), `d3d11.ID3D11DEVICE_METHODS`
(43), `d3d12.ID3D12DEVICE_METHODS` (44), `d3d9.IDIRECT3D9_METHODS` (11),
`d3d9.IDIRECT3DDEVICE9_METHODS` (prefix through `GetBackBuffer`). Interface ids are exposed as
`Guid` values (`dxgi.iid_idxgi_factory1()`, `d3d12.iid_id3d12_device()`, …) and byte-order checked
against the Windows memory layout in tests. The alternative (llvm-mingw aarch64 PE DXVK executed
natively) still crosses the same guest↔native boundary, so it does not avoid proxies.

## 7. Known gaps

- Mesh shaders (`VK_EXT_mesh_shader`/`VK_NV_mesh_shader`) and ray tracing are unavailable on
  MoltenVK; D3D12 Ultimate titles that require them fail at device/PSO creation. The filter reports
  them unsupported.
- MoltenVK has no `VK_KHR_win32_surface`: it is synthesized and translated; `vkGetPhysicalDeviceWin32PresentationSupportKHR`
  answers true.
- No macOS Vulkan loader/ICD JSON is installed by this seam — we `dlopen` `libMoltenVK.dylib`
  directly and act as the loader.
- Descriptor limits are Apple-GPU sized; DXVK/VKD3D query and adapt.
- The COM proxy stubs (phase 2) and the guest `vulkan-1.dll` PE stub (phase 1, W1-13/W1-15) are
  owned by other seams; this seam supplies the tables, routing and the native host-call thunk.

## 8. Verification (commands + actual output)

```
$ export PATH="$HOME/.blood/bin:$PATH" && blood test
ok listed=0 picked=26 executed=13 passed=26 failed=0 skipped=0 refused=0

$ nm -gU ~/.homebrew/lib/libMoltenVK.dylib | grep -c ' T _vk'      # 545 vk symbols
$ blood check
$ blood lint
```

The two live tests (`moltenvk links and resolves every export`,
`moltenvk enumerates instance extension properties through the host thunk`) `dlopen`
`libMoltenVK.dylib`, `dlsym` all 227 pass-through/surface entries, and call
`vkEnumerateInstanceExtensionProperties(NULL, &count, NULL)` through the emitted ARM64 thunk,
observing `VK_SUCCESS` and a non-zero extension count.

## 9. Gate 3 real graphics — Vulkan PE under lysis (W4-3)

### 9.1 Host Metal shim (`src/ffi/gfx_metal.m`, `src/gfx/metal.blood`)

The Vulkan thunk layer's host side is a small Objective-C file linked into the `lysis`
binary via `package.blood` (`common: Link { c_sources: [..., "src/ffi/gfx_metal.m"],
frameworks: ["AppKit", "QuartzCore", "Metal"] }`), declared as the `lysis.gfx.metal.MetalGfx`
extern service:

- `lysis_gfx_metal_layer_create(w, h)` — creates (once) an `NSApplication` + `NSWindow` whose
  content view is backed by a `CAMetalLayer` (960×540, `contentsScale = 1`, `framebufferOnly =
  NO`), orders it front and returns the layer pointer.
- `lysis_gfx_metal_pump()` — drains pending AppKit events (called around acquire/present).
- `lysis_gfx_vk_rewrite_instance(pCreateInfo)` — copies a guest `VkInstanceCreateInfo`,
  rewrites `VK_KHR_win32_surface` → `VK_EXT_metal_surface`, drops X11/Wayland surface names and
  appends `VK_EXT_metal_surface` if needed. (MoltenVK 1.4.2 on this host does not advertise
  `VK_KHR_portability_enumeration`, so the rewrite leaves flags/extensions otherwise intact.)
- `lysis_gfx_vk_metal_surface_ci(hwnd, w, h)` — lazily creates the window/layer and fills a
  static `VkMetalSurfaceCreateInfoEXT` (`sType = 1000217000`).
- `lysis_gfx_scratch()` — 64 host bytes for count in/out values.

### 9.2 Guest Vulkan dispatch (`lysis.gfx.vulkan.dispatch`)

The PE runner's Vulkan trampoline range (`VK_TRAMP_OFFSET .. +256`) now routes through
`lysis.gfx.vulkan.dispatch(lib, thunk, id, args, vk_base)` instead of resolving the symbol
blindly:

| guest call | behaviour |
|---|---|
| `vkGetInstanceProcAddr` / `vkGetDeviceProcAddr` | returns the synthetic guest trampoline slot `vk_base + id*16` (or 0 when scope forbids), so a guest that loads entry points dynamically calls back through the runner |
| `vkCreateInstance` | argument 0 replaced with the rewritten `VkInstanceCreateInfo` |
| `vkCreateWin32SurfaceKHR` | HWND (offset 32 of the create info) → host Metal surface create info → MoltenVK `vkCreateMetalSurfaceEXT` |
| `vkGetPhysicalDeviceWin32PresentationSupportKHR` | returns `VK_TRUE` |
| `vkEnumerateInstanceExtensionProperties` | appends a synthetic `VK_KHR_win32_surface` (spec 6) entry |
| `vkAcquireNextImageKHR` / `vkQueuePresentKHR` | pumps AppKit events before/after the call |
| everything else | forwarded unchanged through the emitted AAPCS64 host thunk |

`lysis.win32` also gained `CreateWindowExA`, `ShowWindow`, `DestroyWindow`, `PeekMessageA`
(fake HWND `0x10001`; the real window is the shim's), and `GetProcAddress` now falls back to
the Vulkan export table so `GetProcAddress(vulkan-1.dll, "vk…")` returns the right slot.

### 9.2.1 More than 8 arguments

Vulkan calls with >8 parameters (`vkCmdPipelineBarrier` takes 10) are marshalled in full: the PE
runner's `read_ms_args16` collects the 4 register args plus 12 stack slots from the guest MS x64
frame, `dispatch`/`call_host` carry `[u64; 16]` state words, and the emitted AAPCS64 host thunk
places args 8..15 at `[sp+0..sp+56]` (80-byte frame, 16-byte aligned, LR saved at `[sp+64]`),
calls the target with `blr`, restores LR/SP and returns. Previously only x0-x7 were passed, so
`vkCmdPipelineBarrier` reached MoltenVK with garbage stack args and crashed with SIGBUS.

### 9.3 Sample ladder

`tools/gfx/vk_clear.c` + `tools/gfx/build_samples.sh` (no Windows SDK; clang
`--target=x86_64-pc-windows-msvc` + `lld-link`, import libs generated from .def files):

1. **PE32+ Vulkan clear+present** (`tools/gfx/out/vk_clear.exe`, 47 `vulkan-1.dll` imports +
   `kernel32`/`user32`/`ucrtbase`): `CreateWindowExA` → `vkCreateInstance` (requests
   `VK_KHR_surface` + `VK_KHR_win32_surface`) → `vkCreateWin32SurfaceKHR` →
   `vkCreateDevice` (Apple M4 Pro) → swapchain 960×540 B8G8R8A8 FIFO → 240 frames of
   `vkCmdClearColorImage` (animated colour) + `vkQueuePresentKHR`. Frame 0 is copied to a
   staging buffer, and `PIXEL ff26408c` / `FRAME_DUMP 960 540` match the native run.
2. **Native arm64 baseline** (`out/vk_clear_native`, linked to libMoltenVK, same loop).

Measured (2026-12-24, Apple M4 Pro, 960×540, 240 frames):

| build | present mode | frames | time | fps |
|---|---|---|---|---|
| PE under `lysis run` (DBT) | FIFO (vsync) | 240 | 2.032 s | **118.1** |
| native arm64 | FIFO (vsync) | 240 | 1.993 s | **120.4** (98.1% of native) |
| PE under `lysis run` (DBT) | IMMEDIATE (`-DNOVSYNC=1`) | 600 | 5.039 s | **119.1** |
| native arm64 | IMMEDIATE | 600 | 4.993 s | **120.2** |

The rendered frame dumped from the swapchain image is in
`~/.capy/artifacts/captain-lysis/renders/vk_clear_frame.png` (solid `#26408c`, the exact
clear colour). `screencapture` is unavailable in this headless session ("could not create
image from display"), so the swapchain readback is the visual proof.

Runner fix required on the way: `install_block` used to clip a translation unit to the end of
the current 4 KiB page, so any instruction straddling a page boundary failed with
`fault=2`; it now fetches up to `PE_FETCH_MAX` bytes straight across pages (clamped at
`code_hi`).

### 9.4 DXVK / D3D11 progress

- DXVK 2.5.3 x64 fetched to `~/.capy/work/lysis-gfx/dxvk-2.5.3/x64/` (26 MB; not committed).
  `sh tools/gfx/dxvk_report.sh` downloads it and runs `tools/win/inspect_imports.py`.
- Missing Win32 imports before/after this seam: `d3d11.dll` 118 → **91** of 199,
  `dxgi.dll` 120 → **93** of 201, `d3d9.dll` 150 → ~123 of 233.
- Added in `src/win32/gfx_extra.blood` (+ exports, registry regenerated to 248 APIs):
  `CreateSemaphoreA/W`, `ReleaseSemaphore`, `GetEnvironmentVariableA/W`,
  `GetModuleHandleExA/W`, `GetTempFileNameA`, `GetThreadContext`, `SetThreadContext`,
  `GetProcessAffinityMask`, `SetProcessAffinityMask`, `DeviceIoControl`,
  `GetHandleInformation`, `GetThreadPriority`, `SetThreadPriority`, `OpenProcess`,
  `GetCurrentProcessorNumber`, `FlushProcessWriteBuffers`, `GetClientRect`, `GetWindowRect`,
  `GetMonitorInfoW`, `MonitorFromWindow`, `MonitorFromPoint`, `AdjustWindowRectEx`,
  `GetWindowLongPtrA/W`, `SetWindowLongPtrA/W`, `ClientToScreen`, `ScreenToClient`, `GetDC`,
  `ReleaseDC`, `IsWindowVisible`, `GetWindowThreadProcessId`, `SetForegroundWindow`,
  `ShowCursor`, `GetCursorPos`, `GetSystemMetricsForDpi`, `strncmp`, `strncpy`, `strchr`,
  `memchr`, `strtoul`, `wcslen`, `wcscmp`, `_wcsicmp`.
- `tools/gfx/d3d11_clear.c` (`out/d3d11_clear.exe`) builds a real D3D11 clear+present
  callsite (`D3D11CreateDeviceAndSwapChain`). Under `lysis run --trace` it currently lands on
  the unresolved-import fallback (`PE api unimplemented -> 0`): **the PE runner maps only the
  main EXE**, it does not yet load a routed guest DLL (`d3d11.dll` →
  `dxvk_d3d11.dll`) or run its `DllMain`, and `run_pe` rejects code outside the EXE's
  `[code_lo, code_hi)`. That guest-DLL loader (loader/pe.blood has `load_dll`/`load_library`
  ready, runner needs a lazy resolver hook + multi-range code map + DllMain call) is the next
  step for DXVK.
- Remaining missing buckets for `d3d11.dll` (91): CRT stdio 26 (`__stdio_common_v*`,
  `fopen`/`fclose`/`fflush`/`_wfopen`/`_get_osfhandle`), user32 14 (`ChangeDisplaySettingsExW`,
  DisplayConfig, `EnumDisplayMonitors`, `GetWindowLongW`, `IsWindow`, `MoveWindow`,
  `OffsetRect`, `SetRect`, `QueryDisplayConfig`), CRT runtime 9 (`_beginthreadex`,
  `_errno`, `signal`, `strerror`), CRT string 8, CRT time 6, advapi32 5 (registry stubs),
  CRT locale 4, kernel32 3 (`SleepConditionVariableSRW`, `SuspendThread`, `SwitchToThread`),
  CRT heap/math/convert/private, and `dxgi.dll: CreateDXGIFactory1` (satisfied once
  `dxvk_dxgi.dll` loads).

### 9.5 Verification commands

```
export PATH="$HOME/.blood/bin:$PATH"
sh tools/gfx/build_samples.sh
blood build
./lysis run tools/gfx/out/vk_clear.exe          # PIXEL ff26408c ; FRAME_DUMP 960 540 ; RESULT fps_x100=11809
./tools/gfx/out/vk_clear_native                 # PIXEL ff26408c ; RESULT fps_x100=12044
./lysis run tools/gfx/out/d3d11_clear.exe       # fallback: rc=0 swap=0x0 dev=0x0 (DLL loader pending)
blood test                                      # 825 passed, 0 failed, 0 refused
blood check                                     # ok: check
bash tools/oracle/run_diff.sh --kernels --build --lysis ./lysis   # 43/43
```


## 10. Guest DLL loader (feat/gate3-dxvk)

`run_pe_file` now creates one `PeProcess`, loads routed guest DLLs placed beside the EXE
(`dxvk_dxgi.dll` → `dxgi.dll`, `dxvk_d3d10core.dll`, `dxvk_d3d9.dll`, `dxvk_d3d11.dll`), binds
their exports into the resolver under the Windows DLL name (`lysis.loader.pe.bind_exports`),
loads the EXE into the same process (`load_pe_in_process`), widens the block loop's code check
to a `CodeMap` (EXE + each DLL range), and runs each DLL's `DllMain(DLL_PROCESS_ATTACH)` entry
point through the block loop before the EXE entry. DLLs are only loaded when the EXE's bytes
mention the corresponding Windows DLL name.

Observed with DXVK 2.5.3 (`tools/gfx/out/d3d11_clear.exe`, pre-#37 base):
`dxvk_dxgi.dll` maps with 5 bound exports, `dxvk_d3d11.dll` with 4, both DllMains run for
~9,500 traced blocks (CRT startup, onexit registration, malloc/memcpy/strlen calls) and then
the runner hits a guest control-flow fault at dxgi RVA `0x12b7ec` (mid-instruction `call`
displacement → SIGILL in the translated block). Next: trace the bad return/jump, then fill in
the missing CRT stdio/runtime imports.

Note: `origin/main` (dacf027, after #37) currently regresses `vk_clear.exe`: it crashes
(SIGSEGV) in the block at `0x140001288` (test/setcc/and/cmp byte sequence); the pre-#37 commit
`d3a8cbb` runs it 3× at 118.6–118.7 fps. Fixing #37 is required before this branch can pass
the vk_clear gate on main.

## 11. Gate 3.1 — Linux x86-64 ELF graphics (SDL2 / OpenGL / Vulkan)

The dynamic-ELF path (Gate 2, decision 0006) now resolves guest graphics libraries by name to
host images instead of only host libc/libm/pthread.

### 11.1 Host library mapping (`src/ffi/dyn_glue.c`)

`dyn_setup` parses `DT_NEEDED` (tag 1) into a fixed 32-entry array and calls
`lysis_dyn_dlopen(strtab + offset)` for each name after the tag scan. The glue maps:

| guest soname | host image |
|---|---|
| `libSDL2-2.0.so.0`, `libSDL2.so` | `$HOME/.homebrew/lib/libSDL2.dylib` (or `/opt/homebrew`, `libSDL2-2.0.0.dylib`) |
| `libSDL2_image-2.0.so.0`, `libSDL2_ttf-2.0.so.0` | `libSDL2_image.dylib`, `libSDL2_ttf.dylib` |
| `libGL.so.1`, `libGLX.so.0`, `libOpenGL.so.0` | `/System/Library/Frameworks/OpenGL.framework/OpenGL` (dyld shared cache) |
| `libEGL.so.1`, `libGLESv2.so.2` | `libEGL.dylib`, `libGLESv2.dylib` when installed |
| `libvulkan.so.1` | `$HOME/.homebrew/lib/libMoltenVK.dylib` |

Import symbols are still resolved by name: `lysis_dyn_dlsym` searches `RTLD_DEFAULT`, then the
already-loaded guest-library handles, then lazily loads every mapped host library and retries.
Core sonames (`libc.so.6`, `libm.so.6`, `libpthread`, `libdl`, `librt`, `libgcc_s`, `ld-linux`)
stay on the host libc. `DYN_FIRST_GENERIC` moved from 32 to 64 so special import codes up to 63
do not collide with generic thunk slots.

New special imports (handled in C with the guest `Cpu.words` register frame):

- `clock_gettime`/`clock_getres`: Linux clock ids are translated to macOS ids
  (`CLOCK_MONOTONIC` 1→6, `CLOCK_PROCESS_CPUTIME_ID` 2→12, `CLOCK_THREAD_CPUTIME_ID` 3→16).
- `glReadPixels` (7 args): the 7th argument is read from the saved guest RSP (`[rsp+8]`) because
  the generic SysV→AAPCS64 thunk carries only the 6 register arguments.
- Vulkan WSI: `vkCreateInstance` rewrites the instance create info via
  `lysis_gfx_vk_rewrite_instance` (`VK_KHR_xlib_surface`/`VK_KHR_xcb_surface` →
  `VK_EXT_metal_surface`); `vkCreateXlibSurfaceKHR`/`vkCreateXcbSurfaceKHR`/`vkCreateWaylandSurfaceKHR`
  ignore the guest X11 struct and build the `CAMetalLayer` surface through
  `lysis_gfx_vk_metal_surface_ci` → MoltenVK `vkCreateMetalSurfaceEXT`;
  `vkGetPhysicalDevice{Xlib,Xcb}PresentationSupportKHR` returns `VK_TRUE`;
  `vkAcquireNextImageKHR`/`vkQueuePresentKHR` pump AppKit before/after MoltenVK;
  `vkEnumerateInstanceExtensionProperties` appends synthetic `VK_KHR_xlib_surface`/`VK_KHR_xcb_surface`.
- Vulkan wide calls (>6 args: `vkCmdPipelineBarrier`, `vkCmdWaitEvents`, `vkCmdBlitImage`,
  `vkCmdResolveImage`, `vkCmdBindDescriptorSets`) read overflow args from the guest stack and
  call MoltenVK with 12 argument words.
- `fprintf`/`fwrite`/`fputc`/`fputs` treat stream arguments ≥ 4096 as host `FILE*` values
  (returned by guest `fopen`), so guest file writes work.

RSS probes `lysis_dyn_rss_kib`/`lysis_dyn_peak_rss_kib` are exposed as pseudo-imports for
measurement.

### 11.2 Samples (`tools/gfx/linux/`)

`build.sh` cross-compiles x86-64 Linux PIE binaries with `clang --target=x86_64-linux-gnu`
against the Ubuntu 24.04 rootfs, generating stub `.so` files (correct `DT_NEEDED` + undefined
PLT symbols) from the compiled object's undefined symbols; `run.sh` runs each binary natively
and under `lysis run`, compares pixels/fps, and reports peak RSS.

| sample | guest imports | rendered check |
|---|---|---|
| `sdl_render` | `SDL_Init/CreateWindow/CreateRenderer/…` from `libSDL2-2.0.so.0` | SDL Metal renderer, `SDL_RenderReadPixels` center `fff0c828` |
| `sdl_gl` | SDL2 + `glViewport/glClearColor/glClear/glReadPixels` from `libGL.so.1` | OpenGL 2.1 Metal, `glReadPixels` center `854053ff` |
| `vk_linux` | `vk*` from `libvulkan.so.1`, requests `VK_KHR_xlib_surface` | MoltenVK 960x540 clear+present, staging readback `PIXEL ff26408c`, PPM identical to native |

Measured on this Mac (Apple M4 Pro, 960x540, 600 frames, 3 reps of `run.sh`):

| sample | lysis fps | native fps | ratio |
|---|---|---|---|
| `sdl_render` (Metal renderer, 600 frames) | 119 | 119 | 99% |
| `sdl_gl` (OpenGL 2.1 on Metal) | 4072–4622 | 4150–5303 | 89–111% (noisy host GL) |
| `vk_linux --novsync` (IMMEDIATE) | 119 | 120 | 99% |
| `vk_linux` (FIFO) | 119 | 120 | 99% |

RSS during the runs: guest-entry RSS 12.8–14.3 MiB; translator delta against the same native
app's peak RSS (host SDL2/Metal allocations cancel) 7.3–8.2 MiB, under the 16 MiB gate.

Frame dump: `~/.capy/artifacts/captain-lysis/renders/W5-1/vk_linux_frame.png` (solid `#26408c`,
identical to the native PPM).

### 11.3 Limits

- The generic import thunk carries 6 integer + 8 FP registers; wide Vulkan calls are listed
  explicitly above. Guest callbacks into guest code (SDL audio/timer callbacks) and glibc TLS
  beyond `errno` are not supported.
- `vkGetInstanceProcAddr`/`vkGetDeviceProcAddr` are not intercepted: apps must import the Vulkan
  entry points directly (libvulkan.so.1 exports core + WSI symbols).
- OpenGL on this host is Apple's Metal-backed 2.1 implementation; EGL/GLES are mapped only if
  the dylibs are installed.

### 11.4 Third-party validation — QuakeSpasm 0.97.1 (SDL2 + OpenGL)

`tools/gfx/linux/quakespasm/build.sh` downloads QuakeSpasm 0.97.1 source, Mesa GL headers
and the freely distributable Quake 1.06 shareware data, then cross-builds a PIE x86-64
Linux binary (`qrun/quakespasm-pie`) against the Ubuntu rootfs and generated SDL2/GL stub
libraries.

Runtime support added to `src/ffi/dyn_glue.c` for older/third-party glibc binaries:

| import / behaviour | glue |
|---|---|
| `stat`/`lstat`/`__xstat`/`__lxstat` | host `stat` converted to the Linux x86-64 `struct stat` layout |
| `opendir`/`readdir`/`closedir` | host `DIR` + Linux `struct dirent` layout (`d_name` at offset 19) |
| `vsnprintf`/`vsprintf`/`vfprintf`/`vprintf` | guest SysV `va_list` walker (`gp_offset`/`fp_offset`/overflow area) + same formatter as `printf` |
| `setjmp`/`_setjmp`/`longjmp` | guest `jmp_buf` holding the 16 GPRs + return RIP/RSP; `longjmp` rewrites the stub return slot so the stub `ret` lands on the saved RIP |
| `SDL_SetEventFilter`/`SDL_GetEventFilter` | no-op (host SDL cannot call guest x86-64 callbacks) |
| `SDL_GL_GetProcAddress` | returns the guest import stub for names the binary force-imports (`glprocs_refs.c`), since host GL returns ARM64 pointers |

Special-import indices 56–60 are the Vulkan wide-arg entries and 63 is the loader's
init-continuation stub in `src/loader/elf.blood`; the new special codes skip those slots
(`SP_FTELL` is 64, not 63). A collision there previously made every `ftell` call dispatch
into the init-continuation entry.

What works under `lysis run ./quakespasm-pie -basedir . -nosound +timedemo demo1`:
SDL2 initialisation, window + OpenGL 2.1 (Metal) context, pak0/quakespasm.pak loading
(all 339 pak directory entries), console/GL drawing (`glTexCoord2f`/`glVertex2f`/`glEnd`/
`SDL_GL_SwapWindow`), default.cfg execution, cvar registration, demo start ("the
Necropolis", "Using protocol 15"), and reaching the demo play loop (2.9M guest steps).

Limitations still blocking the timedemo print and screenshot, all outside this seam:

1. The official prebuilt `quakespasm-sdl2` release is a dynamic **ET_EXEC** at 0x400000;
   macOS cannot map below 4 GiB, the loader maps it with a bias and does not relocate
   absolute code references, so it faults at 0x405060. It also imports libvorbisfile /
   libvorbis / libogg / libmad, which are not present on the host. The PIE rebuild avoids
   both.
2. QuakeSpasm's own `Q_strcmp` compiled as a pointer-walking loop returns 0 for unequal
   strings under the current translator (a cvar lookup for `fov` matched `fraglimit`, and
   `SCR_Init` then aborted with `Bad fov: 0`). Rebuilding that function as `strcmp()`
   (host libc via the dyn thunk) gets past cvar registration into the timedemo loop, but
   the run then ends early (host SIGSEGV in the 0x3e3 range or a quiet `HALT_RIP`) before
   `CL_FinishTimeDemo` prints frames/fps. A standalone reproducer of the same loop passes,
   so the trigger is build/context specific; both need the translator seam
   (`src/translate/*`) and a minimal reproducer.

### 11.5 Gate 3 D3D11 status (DXVK 2.5.3 on MoltenVK)

`tools/gfx/d3d11_clear.exe` now reaches DXVK's Vulkan device and swapchain:

- `tools/gfx/out/dxvk_d3d11.dll` is upstream DXVK 2.5.3 x64 `d3d11.dll` patched with
  `tools/gfx/patch_dxvk.py` (RVA `0x182a0` -> `mov eax,0xB100; ret`, forcing the feature-level
  probe to 11_1). `tools/gfx/out/dxvk_dxgi.dll` is stock DXVK 2.5.3.
- `src/gfx/vulkan.blood` `vkCreateDevice` clears `VkPhysicalDeviceRobustness2FeaturesKHR`
  booleans and the `geometryShader` / `shaderCullDistance` core flags before forwarding to
  MoltenVK; without that MoltenVK returns `VK_ERROR_FEATURE_NOT_PRESENT` (-8).
- `run_pe` schedules up to 8 cooperative guest threads (`CreateThread` spawns a guest context
  with a 1 MiB stack; blocking SRW/CS/event/Sleep/condition-variable calls yield at the
  trampoline). This lets DXVK's worker threads run on one host thread.
- Verified output: `D3D11CreateDeviceAndSwapChain rc=0 swap=… dev=… ctx=… fl=700000b000`,
  `GetBuffer rc=0`, `CreateRenderTargetView rc=0`, `CreateTexture2D rc=0`.
- The render loop deadlock was a missing Vulkan device command: DXVK resolves dynamic-state 3,
  maintenance5, and core 1.2/1.3 command pointers via `vkGetDeviceProcAddr`, and our shim
  returned 0 for 37 of them (`vkCmdSetRasterizerDiscardEnable`, `vkCmdSetPolygonModeEXT`,
  `vkResetQueryPool`, `vkCmdBindIndexBuffer2KHR`, `vkGetDeviceImageSubresourceLayoutKHR`, …).
  They are now in the shim table (`NAMES`/`SYMS`/`LEVELS`) and resolve to MoltenVK.
- Verified output: `ClearRenderTargetView(0.25,0.5,0.75,1.0)` → staging readback
  `PIXEL 4080bfff` (RGBA 0x40,0x80,0xbf,0xff), `FPSX100 10970 frames=120 us=1093849`
  (~109.7 fps at 960×540).
- Reproduce from a clean build: `bash tools/gfx/build_samples.sh` stages and patches
  `tools/gfx/out/dxvk_d3d11.dll` + `dxvk_dxgi.dll` from `DXVK_SRC` (default
  `~/.capy/work/lysis-gfx/dxvk-2.5.3/x64`); `bash tools/gfx/dxvk_report.sh` builds and runs
  `tools/gfx/out/d3d11_clear.exe`.

### 11.6 D3D11 shader/draw sample (in progress)

`tools/gfx/d3d11_tri.c` adds a vertex + pixel shader (precompiled DXBC bytecode from SDL2's
zlib-licensed D3D11 shaders, in `d3d11_tri_shaders.h`), input layout, vertex/constant buffers
and a triangle draw into the swapchain back buffer, with staging readback and frame timing.
DXVK creates the shaders, input layout, pipeline and submits the first frame
(`Present rc=0`). The second frame currently hangs in DXVK's 0x180-byte block comparison loop
(vertex/index layout comparison) because a translator block that begins at
`d3d11_base + 0xc26e3` (`nopw...; xor eax,eax; ... pcmpeqb` sequence) leaves RAX nonzero at
the following `movdqa (%rdx,%rax)` loop entry (observed RAX=0x1001f instead of 0). Reported as
a translator repro; see docs/GFX-PLAN.md and the W4-1 translator seam.
