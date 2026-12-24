// gfx_metal.m — host-side Metal / AppKit glue for the Vulkan thunk layer.
//
// A Windows guest asks for a Win32 window and a Win32 Vulkan surface. On macOS the host
// side owns the real NSWindow: its content view is backed by a CAMetalLayer, and the layer
// pointer is what MoltenVK's VkMetalSurfaceCreateInfoEXT wants. This file also rewrites
// the guest's VkInstanceCreateInfo extension list (win32_surface → metal_surface, portability
// enumeration) and packages VkMetalSurfaceCreateInfoEXT for the surface thunk.
#import <Cocoa/Cocoa.h>
#import <QuartzCore/CAMetalLayer.h>
#import <Metal/Metal.h>
#import <stdint.h>
#import <string.h>

static NSWindow *g_window = nil;
static CAMetalLayer *g_layer = nil;
static NSApplication *g_app = nil;
static int32_t g_w = 0;
static int32_t g_h = 0;

// Creates (once) an NSWindow whose content view is backed by a CAMetalLayer and returns the
// layer pointer, or 0 when the window server refuses a window.
uint64_t lysis_gfx_metal_layer_create(int32_t w, int32_t h) {
    if (g_layer) return (uint64_t)(__bridge void *)g_layer;
    if (w <= 0) w = 960;
    if (h <= 0) h = 540;
    @autoreleasepool {
        NSApplication *app = [NSApplication sharedApplication];
        g_app = app;
        [app setActivationPolicy:NSApplicationActivationPolicyRegular];
        [app finishLaunching];
        NSRect frame = NSMakeRect(80, 80, (CGFloat)w, (CGFloat)h);
        NSWindowStyleMask style = NSWindowStyleMaskTitled | NSWindowStyleMaskClosable | NSWindowStyleMaskMiniaturizable;
        NSWindow *win = [[NSWindow alloc] initWithContentRect:frame
                                                    styleMask:style
                                                      backing:NSBackingStoreBuffered
                                                        defer:NO];
        [win setTitle:@"lysis"];
        [win setReleasedWhenClosed:NO];
        NSView *view = [[NSView alloc] initWithFrame:NSMakeRect(0, 0, (CGFloat)w, (CGFloat)h)];
        [view setWantsLayer:YES];
        CAMetalLayer *layer = [CAMetalLayer layer];
        layer.contentsScale = 1.0;
        layer.drawableSize = CGSizeMake((CGFloat)w, (CGFloat)h);
        layer.framebufferOnly = NO;
        [view setLayer:layer];
        [win setContentView:view];
        [win makeKeyAndOrderFront:nil];
        [app activateIgnoringOtherApps:YES];
        [[NSRunLoop currentRunLoop] runUntilDate:[NSDate dateWithTimeIntervalSinceNow:0.05]];
        g_window = win;
        g_layer = layer;
        g_w = w;
        g_h = h;
        return (uint64_t)(__bridge void *)layer;
    }
}

void lysis_gfx_metal_pump(void) {
    @autoreleasepool {
        NSApplication *app = g_app ?: [NSApplication sharedApplication];
        NSEvent *ev;
        int n = 0;
        while (n < 64) {
            ev = [app nextEventMatchingMask:NSEventMaskAny
                                  untilDate:[NSDate distantPast]
                                     inMode:NSDefaultRunLoopMode
                                    dequeue:YES];
            if (!ev) break;
            [app sendEvent:ev];
            n++;
        }
    }
}

void lysis_gfx_metal_destroy(void) {
    @autoreleasepool {
        if (g_window) {
            [g_window orderOut:nil];
            [g_window close];
            g_window = nil;
        }
        g_layer = nil;
    }
}

int32_t lysis_gfx_metal_layer_alive(void) {
    return g_layer != nil ? 1 : 0;
}

int32_t lysis_gfx_metal_window_number(void) {
    return g_window ? (int32_t)[g_window windowNumber] : 0;
}

// Vulkan structs mirrored from vulkan_core.h (kept dependency-free: no Vulkan headers here).
typedef struct {
    uint32_t sType;
    const void *pNext;
    uint32_t flags;
    const void *pApplicationInfo;
    uint32_t enabledLayerCount;
    const char *const *ppEnabledLayerNames;
    uint32_t enabledExtensionCount;
    const char *const *ppEnabledExtensionNames;
} VkInstanceCreateInfoC;

typedef struct {
    uint32_t sType;
    const void *pNext;
    uint32_t flags;
    const void *pLayer;
} VkMetalSurfaceCreateInfoC;

static VkInstanceCreateInfoC g_inst_ci;
static const char *g_inst_exts[64];
static VkMetalSurfaceCreateInfoC g_metal_ci;
static uint32_t g_scratch[16];

// 64 bytes of host scratch (u32 counts etc.) for the Vulkan thunk layer.
uint64_t lysis_gfx_scratch(void) {
    return (uint64_t)(uintptr_t)&g_scratch[0];
}

// Rewrites a guest VkInstanceCreateInfo for MoltenVK: maps win32 surface to metal surface,
// drops X11/Wayland surface names, ensures VK_EXT_metal_surface and portability enumeration
// are enabled, and sets the portability enumeration flag. Returns a host pointer to a
// rewritten copy (or 0 when p_ci is NULL).
uint64_t lysis_gfx_vk_rewrite_instance(uint64_t p_ci) {
    if (!p_ci) return 0;
    VkInstanceCreateInfoC *in = (VkInstanceCreateInfoC *)(uintptr_t)p_ci;
    g_inst_ci = *in;
    g_inst_ci.flags = in->flags | 1u; // VK_INSTANCE_CREATE_ENUMERATE_PORTABILITY_BIT_KHR
    int n = 0;
    int has_metal = 0;
    int has_port = 0;
    uint32_t i = 0;
    while (i < in->enabledExtensionCount && n < 62) {
        const char *e = in->ppEnabledExtensionNames ? in->ppEnabledExtensionNames[i] : 0;
        i++;
        if (!e) continue;
        if (!strcmp(e, "VK_KHR_win32_surface")) e = "VK_EXT_metal_surface";
        if (!strcmp(e, "VK_KHR_xlib_surface") || !strcmp(e, "VK_KHR_xcb_surface") ||
            !strcmp(e, "VK_KHR_wayland_surface")) continue;
        if (!strcmp(e, "VK_EXT_metal_surface")) has_metal = 1;
        if (!strcmp(e, "VK_KHR_portability_enumeration")) has_port = 1;
        g_inst_exts[n++] = e;
    }
    if (!has_metal) g_inst_exts[n++] = "VK_EXT_metal_surface";
    if (!has_port) g_inst_exts[n++] = "VK_KHR_portability_enumeration";
    g_inst_ci.enabledExtensionCount = (uint32_t)n;
    g_inst_ci.ppEnabledExtensionNames = g_inst_exts;
    return (uint64_t)(uintptr_t)&g_inst_ci;
}

// Builds the VkMetalSurfaceCreateInfoEXT for a guest HWND (creating the host window/layer
// on first use) and returns its host pointer, or 0 when no layer is available.
uint64_t lysis_gfx_vk_metal_surface_ci(uint64_t hwnd, uint32_t w, uint32_t h) {
    (void)hwnd;
    uint64_t layer = lysis_gfx_metal_layer_create((int32_t)w, (int32_t)h);
    if (!layer) return 0;
    g_metal_ci.sType = 1000217000u; // VK_STRUCTURE_TYPE_METAL_SURFACE_CREATE_INFO_EXT
    g_metal_ci.pNext = 0;
    g_metal_ci.flags = 0;
    g_metal_ci.pLayer = (const void *)(uintptr_t)layer;
    return (uint64_t)(uintptr_t)&g_metal_ci;
}
