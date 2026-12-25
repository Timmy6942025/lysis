#!/bin/sh
# Build the Gate 3 graphics samples:
#   out/vk_clear.exe        x86-64 PE32+ importing vulkan-1.dll (run under `lysis run`)
#   out/vk_clear_native     arm64 Mach-O linked against libMoltenVK (fps baseline)
set -eu
cd "$(dirname "$0")"
OUT=out
mkdir -p "$OUT"
LLD_LINK="${LLD_LINK:-lld-link}"
CC="${CC:-clang}"
VK_INC="${VK_INC:-$(ls -d "$HOME"/.homebrew/Cellar/vulkan-headers/*/include 2>/dev/null | head -1)}"
MVK_LIB="${MVK_LIB:-$HOME/.homebrew/lib}"
if [ -z "$VK_INC" ] || [ ! -f "$VK_INC/vulkan/vulkan_core.h" ]; then
  echo "vulkan headers not found (set VK_INC)" >&2
  exit 1
fi
CFLAGS="--target=x86_64-pc-windows-msvc -O2 -ffreestanding -fno-stack-protector -mno-stack-arg-probe"

cat > "$OUT/kernel32.def" <<'DEF'
LIBRARY kernel32.dll
EXPORTS
ExitProcess
QueryPerformanceCounter
QueryPerformanceFrequency
GetCommandLineA
GetStdHandle
WriteFile
CloseHandle
CreateFileA
Sleep
DEF

cat > "$OUT/ucrtbase.def" <<'DEF'
LIBRARY ucrtbase.dll
EXPORTS
printf
exit
fflush
DEF

cat > "$OUT/user32.def" <<'DEF'
LIBRARY user32.dll
EXPORTS
CreateWindowExA
ShowWindow
PeekMessageA
RegisterClassExA
TranslateMessage
DispatchMessageA
DefWindowProcA
PostQuitMessage
SetCapture
GetCapture
ReleaseCapture
ClipCursor
GetClipCursor
SetCursorPos
GetCursorPos
GetKeyState
GetAsyncKeyState
DEF

cat > "$OUT/vulkan-1.def" <<'DEF'
LIBRARY vulkan-1.dll
EXPORTS
vkCreateInstance
vkDestroyInstance
vkEnumeratePhysicalDevices
vkGetPhysicalDeviceProperties
vkGetPhysicalDeviceQueueFamilyProperties
vkGetPhysicalDeviceMemoryProperties
vkGetPhysicalDeviceSurfaceSupportKHR
vkGetPhysicalDeviceSurfaceCapabilitiesKHR
vkGetPhysicalDeviceSurfaceFormatsKHR
vkGetPhysicalDeviceSurfacePresentModesKHR
vkCreateWin32SurfaceKHR
vkDestroySurfaceKHR
vkCreateDevice
vkDestroyDevice
vkGetDeviceQueue
vkCreateSwapchainKHR
vkDestroySwapchainKHR
vkGetSwapchainImagesKHR
vkAcquireNextImageKHR
vkQueuePresentKHR
vkQueueSubmit
vkDeviceWaitIdle
vkCreateSemaphore
vkDestroySemaphore
vkCreateFence
vkDestroyFence
vkWaitForFences
vkResetFences
vkCreateCommandPool
vkDestroyCommandPool
vkResetCommandPool
vkAllocateCommandBuffers
vkBeginCommandBuffer
vkEndCommandBuffer
vkCmdPipelineBarrier
vkCmdClearColorImage
vkCmdCopyImageToBuffer
vkCreateBuffer
vkDestroyBuffer
vkGetBufferMemoryRequirements
vkAllocateMemory
vkFreeMemory
vkBindBufferMemory
vkMapMemory
vkUnmapMemory
DEF

for dll in kernel32 ucrtbase user32 vulkan-1; do
  "$LLD_LINK" /dll /noentry /machine:x64 "/def:$OUT/$dll.def" "/out:$OUT/$dll.lib"
done

"$CC" $CFLAGS -I"$VK_INC" -c vk_clear.c -o "$OUT/vk_clear.obj"
"$LLD_LINK" /entry:mainCRTStartup /subsystem:console /nodefaultlib /machine:x64 \
  "/out:$OUT/vk_clear.exe" "$OUT/vk_clear.obj" \
  "$OUT/kernel32.lib" "$OUT/ucrtbase.lib" "$OUT/user32.lib" "$OUT/vulkan-1.lib"

"$CC" -arch arm64 -O2 -DNATIVE_MACOS -I"$VK_INC" vk_clear.c ../../src/ffi/gfx_metal.m \
  -framework AppKit -framework QuartzCore -framework Metal \
  -L"$MVK_LIB" -lMoltenVK -Wl,-rpath,"$MVK_LIB" -o "$OUT/vk_clear_native"

cat > "$OUT/d3d11.def" <<'DEF'
LIBRARY d3d11.dll
EXPORTS
D3D11CreateDeviceAndSwapChain
DEF
"$LLD_LINK" /dll /noentry /machine:x64 "/def:$OUT/d3d11.def" "/out:$OUT/d3d11.lib"
"$CC" $CFLAGS -c d3d11_clear.c -o "$OUT/d3d11_clear.obj"
"$LLD_LINK" /entry:mainCRTStartup /subsystem:console /nodefaultlib /machine:x64 \
  "/out:$OUT/d3d11_clear.exe" "$OUT/d3d11_clear.obj" \
  "$OUT/kernel32.lib" "$OUT/ucrtbase.lib" "$OUT/user32.lib" "$OUT/d3d11.lib"

# DXVK: patch stock DXVK 2.5.3 d3d11.dll for MoltenVK's feature-level probe and stage the
# dxgi shim next to it (see patch_dxvk.py and section 11.5 of docs/GFX-PLAN.md).
DXVK_SRC="${DXVK_SRC:-$HOME/.capy/work/lysis-gfx/dxvk-2.5.3/x64}"
if [ -f "$DXVK_SRC/d3d11.dll" ] && [ -f "$DXVK_SRC/dxgi.dll" ]; then
  python3 patch_dxvk.py "$DXVK_SRC/d3d11.dll" "$OUT/dxvk_d3d11.dll"
  cp "$DXVK_SRC/dxgi.dll" "$OUT/dxvk_dxgi.dll"
else
  echo "DXVK 2.5.3 not found at $DXVK_SRC (set DXVK_SRC); skipping dxvk_d3d11.dll/dxvk_dxgi.dll" >&2
fi

"$CC" $CFLAGS -I. -c d3d11_tri.c -o "$OUT/d3d11_tri.obj"
"$LLD_LINK" /entry:mainCRTStartup /subsystem:console /nodefaultlib /machine:x64 \
  "/out:$OUT/d3d11_tri.exe" "$OUT/d3d11_tri.obj" \
  "$OUT/kernel32.lib" "$OUT/ucrtbase.lib" "$OUT/user32.lib" "$OUT/d3d11.lib"

"$CC" $CFLAGS -I. -c d3d11_scene.c -o "$OUT/d3d11_scene.obj"
"$LLD_LINK" /entry:mainCRTStartup /subsystem:console /nodefaultlib /machine:x64 \
  "/out:$OUT/d3d11_scene.exe" "$OUT/d3d11_scene.obj" \
  "$OUT/kernel32.lib" "$OUT/ucrtbase.lib" "$OUT/user32.lib" "$OUT/d3d11.lib"

"$CC" $CFLAGS -I. -c d3d11_quad.c -o "$OUT/d3d11_quad.obj"
"$LLD_LINK" /entry:mainCRTStartup /subsystem:console /nodefaultlib /machine:x64 \
  "/out:$OUT/d3d11_quad.exe" "$OUT/d3d11_quad.obj" \
  "$OUT/kernel32.lib" "$OUT/ucrtbase.lib" "$OUT/user32.lib" "$OUT/d3d11.lib"

"$CC" $CFLAGS -I. -c d3d11_bench.c -o "$OUT/d3d11_bench.obj"
"$LLD_LINK" /entry:mainCRTStartup /subsystem:console /nodefaultlib /machine:x64 \
  "/out:$OUT/d3d11_bench.exe" "$OUT/d3d11_bench.obj" \
  "$OUT/kernel32.lib" "$OUT/ucrtbase.lib" "$OUT/user32.lib" "$OUT/d3d11.lib"

"$CC" $CFLAGS -I. -c win32_input_test.c -o "$OUT/win32_input_test.obj"
"$LLD_LINK" /entry:mainCRTStartup /subsystem:console /nodefaultlib /machine:x64 \
  "/out:$OUT/win32_input_test.exe" "$OUT/win32_input_test.obj" \
  "$OUT/kernel32.lib" "$OUT/ucrtbase.lib" "$OUT/user32.lib"

ls -la "$OUT/vk_clear.exe" "$OUT/vk_clear_native" "$OUT/d3d11_clear.exe" "$OUT/d3d11_tri.exe" "$OUT/d3d11_scene.exe" "$OUT/d3d11_quad.exe" "$OUT/d3d11_bench.exe" "$OUT/win32_input_test.exe"
