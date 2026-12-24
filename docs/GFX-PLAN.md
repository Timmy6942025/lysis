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
