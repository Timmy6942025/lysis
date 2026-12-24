// gfx_metal.c — lazy host-side Metal / AppKit glue for the Vulkan thunk layer.
//
// The frameworks (AppKit, QuartzCore, Metal) are not linked into the CLI: loading them
// eagerly costs a few milliseconds on every process launch. They are dlopen'ed only when a
// Win32 Vulkan surface is actually created, and Objective-C messages are sent through the
// runtime's objc_msgSend.

#include <stdint.h>
#include <string.h>
#include <stdbool.h>
#include <dlfcn.h>
#include <stddef.h>

typedef void *id;
typedef void *SEL;
typedef void *Class;
typedef struct { double x, y; } CGPoint;
typedef struct { double w, h; } CGSize;
typedef struct { CGPoint origin; CGSize size; } NSRect;

static void *g_objc;
static id (*p_objc_getClass)(const char *);
static SEL (*p_sel_registerName)(const char *);
static void *(*p_objc_msgSend)(void);
static void *(*p_objc_autoreleasePoolPush)(void);
static void (*p_objc_autoreleasePoolPop)(void *);
static int g_loaded;

typedef void (*msg0)(id, SEL);
typedef id (*msg0r)(id, SEL);
typedef void (*msg1p)(id, SEL, void *);
typedef id (*msg1pr)(id, SEL, void *);
typedef void (*msg1l)(id, SEL, long);
typedef long (*msg1lr)(id, SEL);
typedef void (*msg1d)(id, SEL, double);
typedef id (*msg1sr)(id, SEL, const char *);
typedef id (*msg1dr)(id, SEL, double);
typedef id (*msg2rr)(id, SEL, void *, void *);
typedef id (*msg3rrr)(id, SEL, void *, void *, void *);
typedef id (*msg4rrrr)(id, SEL, void *, void *, void *, long);
typedef id (*msg2ccadd)(id, SEL, unsigned long, void *, void *, long);
typedef id (*msgInitRect)(id, SEL, NSRect, unsigned long, unsigned long, long);
typedef void (*msgRect)(id, SEL, NSRect);
typedef void (*msgSize)(id, SEL, CGSize);

static id send0(id o, const char *s) { return ((msg0r)p_objc_msgSend)(o, p_sel_registerName(s)); }
static void send0v(id o, const char *s) { ((msg0)p_objc_msgSend)(o, p_sel_registerName(s)); }
static void send1p(id o, const char *s, void *a) { ((msg1p)p_objc_msgSend)(o, p_sel_registerName(s), a); }
static id send1pr(id o, const char *s, void *a) { return ((msg1pr)p_objc_msgSend)(o, p_sel_registerName(s), a); }
static void send1l(id o, const char *s, long a) { ((msg1l)p_objc_msgSend)(o, p_sel_registerName(s), a); }
static long send1lr(id o, const char *s) { return ((msg1lr)p_objc_msgSend)(o, p_sel_registerName(s)); }
static void send1d(id o, const char *s, double a) { ((msg1d)p_objc_msgSend)(o, p_sel_registerName(s), a); }
static id send1sr(id o, const char *s, const char *a) { return ((msg1sr)p_objc_msgSend)(o, p_sel_registerName(s), a); }
static id send2rr(id o, const char *s, void *a, void *b) { return ((msg2rr)p_objc_msgSend)(o, p_sel_registerName(s), a, b); }
static id send3rrr(id o, const char *s, void *a, void *b, void *c) { return ((msg3rrr)p_objc_msgSend)(o, p_sel_registerName(s), a, b, c); }
static void sendSize(id o, const char *s, CGSize z) { ((msgSize)p_objc_msgSend)(o, p_sel_registerName(s), z); }

static id g_window;
static id g_layer;
static id g_app;
static int32_t g_w;
static int32_t g_h;

static id class_named(const char *name) {
    return p_objc_getClass(name);
}

static void gfx_load(void) {
    if (g_loaded) return;
    g_objc = dlopen("/usr/lib/libobjc.A.dylib", RTLD_NOW | RTLD_GLOBAL);
    if (!g_objc) return;
    p_objc_getClass = (id (*)(const char *))dlsym(g_objc, "objc_getClass");
    p_sel_registerName = (SEL (*)(const char *))dlsym(g_objc, "sel_registerName");
    p_objc_msgSend = (void *(*)(void))dlsym(g_objc, "objc_msgSend");
    p_objc_autoreleasePoolPush = (void *(*)(void))dlsym(g_objc, "objc_autoreleasePoolPush");
    p_objc_autoreleasePoolPop = (void (*)(void *))dlsym(g_objc, "objc_autoreleasePoolPop");
    if (!p_objc_getClass || !p_sel_registerName || !p_objc_msgSend) return;
    dlopen("/System/Library/Frameworks/Foundation.framework/Foundation", RTLD_NOW | RTLD_GLOBAL);
    dlopen("/System/Library/Frameworks/AppKit.framework/AppKit", RTLD_NOW | RTLD_GLOBAL);
    dlopen("/System/Library/Frameworks/QuartzCore.framework/QuartzCore", RTLD_NOW | RTLD_GLOBAL);
    dlopen("/System/Library/Frameworks/Metal.framework/Metal", RTLD_NOW | RTLD_GLOBAL);
    g_loaded = 1;
}

static NSRect make_rect(double x, double y, double w, double h) {
    NSRect r;
    r.origin.x = x;
    r.origin.y = y;
    r.size.w = w;
    r.size.h = h;
    return r;
}

uint64_t lysis_gfx_metal_layer_create(int32_t w, int32_t h) {
    if (g_layer) return (uint64_t)(uintptr_t)g_layer;
    gfx_load();
    if (!g_loaded) return 0;
    if (w <= 0) w = 960;
    if (h <= 0) h = 540;
    void *pool = p_objc_autoreleasePoolPush ? p_objc_autoreleasePoolPush() : 0;
    id app = send0(class_named("NSApplication"), "sharedApplication");
    g_app = app;
    send1l(app, "setActivationPolicy:", 0);
    send0v(app, "finishLaunching");
    NSRect frame = make_rect(80, 80, (double)w, (double)h);
    unsigned long style = 1 | 2 | 4;
    id win = ((msg0r)p_objc_msgSend)(class_named("NSWindow"), p_sel_registerName("alloc"));
    win = ((msgInitRect)p_objc_msgSend)(win, p_sel_registerName("initWithContentRect:styleMask:backing:defer:"), frame, style, 2, 0);
    id title = send1sr(class_named("NSString"), "stringWithUTF8String:", "lysis");
    send1p(win, "setTitle:", title);
    send1l(win, "setReleasedWhenClosed:", 0);
    NSRect vf = make_rect(0, 0, (double)w, (double)h);
    id view = ((msg0r)p_objc_msgSend)(class_named("NSView"), p_sel_registerName("alloc"));
    view = ((msgInitRect)p_objc_msgSend)(view, p_sel_registerName("initWithFrame:"), vf, 0, 0, 0);
    send1l(view, "setWantsLayer:", 1);
    id layer = send0(class_named("CAMetalLayer"), "layer");
    send1d(layer, "setContentsScale:", 1.0);
    CGSize z = { (double)w, (double)h };
    sendSize(layer, "setDrawableSize:", z);
    send1l(layer, "setFramebufferOnly:", 0);
    send1p(view, "setLayer:", layer);
    send1p(win, "setContentView:", view);
    send1p(win, "makeKeyAndOrderFront:", 0);
    send1l(app, "activateIgnoringOtherApps:", 1);
    id runloop = send0(class_named("NSRunLoop"), "currentRunLoop");
    id date = ((msg1dr)p_objc_msgSend)(class_named("NSDate"), p_sel_registerName("dateWithTimeIntervalSinceNow:"), 0.05);
    send1p(runloop, "runUntilDate:", date);
    g_window = win;
    g_layer = layer;
    g_w = w;
    g_h = h;
    if (pool && p_objc_autoreleasePoolPop) p_objc_autoreleasePoolPop(pool);
    return (uint64_t)(uintptr_t)layer;
}

void lysis_gfx_metal_pump(void) {
    if (!g_loaded || !g_app) return;
    void *pool = p_objc_autoreleasePoolPush ? p_objc_autoreleasePoolPush() : 0;
    id app = g_app;
    id mode = 0;
    void *sym = dlsym(RTLD_DEFAULT, "NSDefaultRunLoopMode");
    if (sym) mode = *(id *)sym;
    id date = send0(class_named("NSDate"), "distantPast");
    int n = 0;
    while (n < 64) {
        id ev = ((msg2ccadd)p_objc_msgSend)(app, p_sel_registerName("nextEventMatchingMask:untilDate:inMode:dequeue:"), ~0UL, date, mode, 1);
        if (!ev) break;
        send1p(app, "sendEvent:", ev);
        n++;
    }
    if (pool && p_objc_autoreleasePoolPop) p_objc_autoreleasePoolPop(pool);
}

void lysis_gfx_metal_destroy(void) {
    if (!g_loaded) return;
    void *pool = p_objc_autoreleasePoolPush ? p_objc_autoreleasePoolPush() : 0;
    if (g_window) {
        send1p(g_window, "orderOut:", 0);
        send0v(g_window, "close");
        g_window = 0;
    }
    g_layer = 0;
    if (pool && p_objc_autoreleasePoolPop) p_objc_autoreleasePoolPop(pool);
}

int32_t lysis_gfx_metal_layer_alive(void) {
    return g_layer != 0 ? 1 : 0;
}

int32_t lysis_gfx_metal_window_number(void) {
    if (!g_window) return 0;
    return (int32_t)send1lr(g_window, "windowNumber");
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

uint64_t lysis_gfx_scratch(void) {
    return (uint64_t)(uintptr_t)&g_scratch[0];
}

uint64_t lysis_gfx_vk_rewrite_instance(uint64_t p_ci) {
    if (!p_ci) return 0;
    VkInstanceCreateInfoC *in = (VkInstanceCreateInfoC *)(uintptr_t)p_ci;
    g_inst_ci = *in;
    g_inst_ci.flags = in->flags;
    int n = 0;
    int has_metal = 0;
    uint32_t i = 0;
    while (i < in->enabledExtensionCount && n < 62) {
        const char *e = in->ppEnabledExtensionNames ? in->ppEnabledExtensionNames[i] : 0;
        i++;
        if (!e) continue;
        if (!strcmp(e, "VK_KHR_win32_surface")) e = "VK_EXT_metal_surface";
        if (!strcmp(e, "VK_KHR_xlib_surface") || !strcmp(e, "VK_KHR_xcb_surface") ||
            !strcmp(e, "VK_KHR_wayland_surface")) continue;
        if (!strcmp(e, "VK_EXT_metal_surface")) has_metal = 1;
        g_inst_exts[n++] = e;
    }
    if (!has_metal) g_inst_exts[n++] = "VK_EXT_metal_surface";
    g_inst_ci.enabledExtensionCount = (uint32_t)n;
    g_inst_ci.ppEnabledExtensionNames = g_inst_exts;
    return (uint64_t)(uintptr_t)&g_inst_ci;
}

uint64_t lysis_gfx_vk_metal_surface_ci(uint64_t hwnd, uint32_t w, uint32_t h) {
    (void)hwnd;
    uint64_t layer = lysis_gfx_metal_layer_create((int32_t)w, (int32_t)h);
    if (!layer) return 0;
    g_metal_ci.sType = 1000217000u;
    g_metal_ci.pNext = 0;
    g_metal_ci.flags = 0;
    g_metal_ci.pLayer = (const void *)(uintptr_t)layer;
    return (uint64_t)(uintptr_t)&g_metal_ci;
}
