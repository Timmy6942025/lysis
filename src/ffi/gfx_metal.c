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
#include <stdlib.h>
#include <time.h>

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

static void wm_pump_events(void);

void lysis_gfx_metal_pump(void) {
    wm_pump_events();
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

// ---- Win32 input / message queue (W6-1) -------------------------------------
// The AppKit pump translates NSEvents into Win32 messages in a fixed ring buffer.
// Blood's Win32 layer (src/win32/input.blood) reads the queue through the WinMem
// service (lysis_wm_* symbols).

#define WM_EV_CAP 256
#define WM_HWND 0x10001u

typedef struct {
    uint32_t msg;
    uint32_t time;
    uint64_t hwnd;
    uint64_t wparam;
    uint64_t lparam;
    int32_t x, y;
    uint32_t ch;
    uint32_t vk;
    uint32_t scan;
    uint32_t flags;
} WmEvent;

static WmEvent g_wm_ev[WM_EV_CAP];
static uint32_t g_wm_head, g_wm_count;
static uint8_t g_wm_key_down[256];
static uint8_t g_wm_key_pressed[256];
static uint32_t g_wm_key_char[256];
static int32_t g_wm_cursor_x, g_wm_cursor_y;
static int32_t g_wm_show_cursor = 1;
static uint64_t g_wm_capture;
static int32_t g_wm_clip_on;
static int32_t g_wm_clip[4];
static uint32_t g_wm_pump_count;
static int g_wm_was_visible;
static uint64_t g_wm_wndproc;
static char g_wm_class_name[64];
static uint64_t g_wm_class_proc;
static int g_wm_have_class;
static int g_wm_script_loaded;
static int g_wm_script_n;
static struct { uint32_t pump; char kind; int32_t a, b; } g_wm_script[32];

static uint32_t wm_now_ms(void) {
    struct timespec ts;
    clock_gettime(CLOCK_MONOTONIC, &ts);
    return (uint32_t)((uint64_t)ts.tv_sec * 1000u + (uint64_t)ts.tv_nsec / 1000000u);
}

static void wm_push(uint32_t msg, uint64_t hwnd, uint64_t wp, uint64_t lp, uint32_t ch, uint32_t vk, uint32_t scan, uint32_t flags) {
    if (g_wm_count >= WM_EV_CAP) {
        g_wm_head = (g_wm_head + 1) % WM_EV_CAP;
        g_wm_count--;
    }
    uint32_t idx = (g_wm_head + g_wm_count) % WM_EV_CAP;
    WmEvent *e = &g_wm_ev[idx];
    e->msg = msg;
    e->time = wm_now_ms();
    e->hwnd = hwnd;
    e->wparam = wp;
    e->lparam = lp;
    e->x = (int32_t)(int16_t)(lp & 0xffff);
    e->y = (int32_t)(int16_t)((lp >> 16) & 0xffff);
    e->ch = ch;
    e->vk = vk;
    e->scan = scan;
    e->flags = flags;
    g_wm_count++;
}

// macOS virtual keycode -> Windows VK code (ANSI layout).
static uint32_t mac_to_vk(uint32_t kc) {
    switch (kc) {
    case 0x00: return 'A'; case 0x01: return 'S'; case 0x02: return 'D'; case 0x03: return 'F';
    case 0x04: return 'H'; case 0x05: return 'G'; case 0x06: return 'Z'; case 0x07: return 'X';
    case 0x08: return 'C'; case 0x09: return 'V'; case 0x0B: return 'B'; case 0x0C: return 'Q';
    case 0x0D: return 'W'; case 0x0E: return 'E'; case 0x0F: return 'R'; case 0x10: return 'Y';
    case 0x11: return 'T'; case 0x12: return '1'; case 0x13: return '2'; case 0x14: return '3';
    case 0x15: return '4'; case 0x16: return '6'; case 0x17: return '5'; case 0x18: return 0xBB; // =
    case 0x19: return '9'; case 0x1A: return '7'; case 0x1B: return 0xBD; // -
    case 0x1C: return '8'; case 0x1D: return '0'; case 0x1E: return 0xDD; // ]
    case 0x1F: return 'O'; case 0x20: return 'U'; case 0x21: return 0xDB; // [
    case 0x22: return 'I'; case 0x23: return 'P'; case 0x24: return 0x0D; // Return
    case 0x25: return 'L'; case 0x26: return 'J'; case 0x27: return 0xDE; // '
    case 0x28: return 'K'; case 0x29: return 0xBA; // ;
    case 0x2A: return 0xDC; // backslash
    case 0x2B: return 0xBC; // ,
    case 0x2C: return 0xBF; // /
    case 0x2D: return 'N'; case 0x2E: return 'M'; case 0x2F: return 0xBE; // .
    case 0x30: return 0x09; // Tab
    case 0x31: return 0x20; // Space
    case 0x32: return 0xC0; // `
    case 0x33: return 0x08; // Backspace
    case 0x35: return 0x1B; // Escape
    case 0x37: return 0x5B; // Command -> LWIN
    case 0x38: return 0x10; // Shift
    case 0x39: return 0x14; // CapsLock
    case 0x3A: return 0x12; // Option -> MENU
    case 0x3B: return 0x11; // Control
    case 0x3C: return 0xA1; // RightShift
    case 0x3D: return 0xA5; // RightOption
    case 0x3E: return 0xA3; // RightControl
    case 0x40: return 0x80; // F17
    case 0x41: return 0x6E; // KeypadDecimal
    case 0x43: return 0x6A; // KeypadMultiply
    case 0x45: return 0x6B; // KeypadPlus
    case 0x47: return 0x0C; // KeypadClear
    case 0x4B: return 0x6F; // KeypadDivide
    case 0x4C: return 0x0D; // KeypadEnter
    case 0x4E: return 0x6D; // KeypadMinus
    case 0x4F: return 0x81; // F18
    case 0x50: return 0x82; // F19
    case 0x51: return 0xBB; // KeypadEquals
    case 0x52: return 0x60; case 0x53: return 0x61; case 0x54: return 0x62; case 0x55: return 0x63;
    case 0x56: return 0x64; case 0x57: return 0x65; case 0x58: return 0x66; case 0x59: return 0x67;
    case 0x5B: return 0x68; case 0x5C: return 0x69;
    case 0x60: return 0x74; // F5
    case 0x61: return 0x75; // F6
    case 0x62: return 0x76; // F7
    case 0x63: return 0x72; // F3
    case 0x64: return 0x77; // F8
    case 0x65: return 0x78; // F9
    case 0x67: return 0x7A; // F11
    case 0x69: return 0x7C; // F13
    case 0x6A: return 0x7F; // F16
    case 0x6B: return 0x7D; // F14
    case 0x6D: return 0x79; // F10
    case 0x6F: return 0x7B; // F12
    case 0x71: return 0x7E; // F15
    case 0x72: return 0x2F; // Help
    case 0x73: return 0x24; // Home
    case 0x74: return 0x21; // PageUp
    case 0x75: return 0x2E; // ForwardDelete
    case 0x76: return 0x73; // F4
    case 0x77: return 0x23; // End
    case 0x78: return 0x71; // F2
    case 0x79: return 0x22; // PageDown
    case 0x7A: return 0x70; // F1
    case 0x7B: return 0x25; // Left
    case 0x7C: return 0x27; // Right
    case 0x7D: return 0x28; // Down
    case 0x7E: return 0x26; // Up
    default: return 0;
    }
}

// Windows VK -> PC set 1 scancode | (extended << 8).
static uint32_t vk_to_scan(uint32_t vk) {
    switch (vk) {
    case 'A': return 0x1E; case 'B': return 0x30; case 'C': return 0x2E; case 'D': return 0x20;
    case 'E': return 0x12; case 'F': return 0x21; case 'G': return 0x22; case 'H': return 0x23;
    case 'I': return 0x17; case 'J': return 0x24; case 'K': return 0x25; case 'L': return 0x26;
    case 'M': return 0x32; case 'N': return 0x31; case 'O': return 0x18; case 'P': return 0x19;
    case 'Q': return 0x10; case 'R': return 0x13; case 'S': return 0x1F; case 'T': return 0x14;
    case 'U': return 0x16; case 'V': return 0x2F; case 'W': return 0x11; case 'X': return 0x2D;
    case 'Y': return 0x15; case 'Z': return 0x2C;
    case '1': return 0x02; case '2': return 0x03; case '3': return 0x04; case '4': return 0x05;
    case '5': return 0x06; case '6': return 0x07; case '7': return 0x08; case '8': return 0x09;
    case '9': return 0x0A; case '0': return 0x0B;
    case 0x0D: return 0x1C; case 0x1B: return 0x01; case 0x08: return 0x0E; case 0x09: return 0x0F;
    case 0x20: return 0x39; case 0xBD: return 0x0C; case 0xBB: return 0x0D; case 0xDB: return 0x1A;
    case 0xDD: return 0x1B; case 0xDC: return 0x2B; case 0xBA: return 0x27; case 0xDE: return 0x28;
    case 0xC0: return 0x29; case 0xBC: return 0x33; case 0xBE: return 0x34; case 0xBF: return 0x35;
    case 0x10: return 0x2A; case 0xA0: return 0x2A; case 0xA1: return 0x36;
    case 0x11: return 0x1D; case 0xA2: return 0x1D; case 0xA3: return 0x11D;
    case 0x12: return 0x38; case 0xA4: return 0x38; case 0xA5: return 0x138;
    case 0x26: return 0x148; case 0x28: return 0x150; case 0x25: return 0x14B; case 0x27: return 0x14D;
    case 0x24: return 0x147; case 0x23: return 0x14F; case 0x21: return 0x149; case 0x22: return 0x151;
    case 0x2D: return 0x152; case 0x2E: return 0x153;
    case 0x70: return 0x3B; case 0x71: return 0x3C; case 0x72: return 0x3D; case 0x73: return 0x3E;
    case 0x74: return 0x3F; case 0x75: return 0x40; case 0x76: return 0x41; case 0x77: return 0x42;
    case 0x78: return 0x43; case 0x79: return 0x44; case 0x7A: return 0x57; case 0x7B: return 0x58;
    default: return 0;
    }
}

static void wm_key(uint32_t vk, int down, uint32_t ch, uint32_t scan, int repeat) {
    if (vk == 0 || vk >= 256) return;
    uint32_t ext = (scan >> 8) & 1;
    uint32_t sc = scan & 0xff;
    if (down) {
        if (!g_wm_key_down[vk]) g_wm_key_pressed[vk] = 1;
        g_wm_key_down[vk] = 1;
        if (ch == 0) {
            if (vk == 0x0D) ch = 0x0D;
            else if (vk == 0x08) ch = 0x08;
            else if (vk == 0x09) ch = 0x09;
            else if (vk == 0x1B) ch = 0x1B;
            else if (vk == 0x20) ch = 0x20;
        }
        if (ch != 0) g_wm_key_char[vk] = ch;
        uint64_t lp = 1u | ((uint64_t)sc << 16) | ((uint64_t)ext << 24) | (repeat ? (1ull << 30) : 0);
        wm_push(0x0100, WM_HWND, vk, lp, ch, vk, scan, 0);
    } else {
        g_wm_key_down[vk] = 0;
        uint64_t lp = 1u | ((uint64_t)sc << 16) | ((uint64_t)ext << 24) | (1ull << 30) | (1ull << 31);
        wm_push(0x0101, WM_HWND, vk, lp, 0, vk, scan, 0);
    }
}

static void wm_flags_changed(uint64_t flags) {
    int shift = (flags & (1ull << 17)) != 0;
    int ctrl = (flags & (1ull << 18)) != 0;
    int alt = (flags & (1ull << 19)) != 0;
    int caps = (flags & (1ull << 16)) != 0;
    if (shift != (g_wm_key_down[0x10] != 0)) wm_key(0x10, shift, 0, vk_to_scan(0x10), 0);
    if (ctrl != (g_wm_key_down[0x11] != 0)) wm_key(0x11, ctrl, 0, vk_to_scan(0x11), 0);
    if (alt != (g_wm_key_down[0x12] != 0)) wm_key(0x12, alt, 0, vk_to_scan(0x12), 0);
    g_wm_key_down[0x14] = caps ? 1 : 0;
}

static uint32_t wm_buttons(uint64_t flags) {
    uint32_t b = 0;
    if (flags & (1ull << 17)) b |= 0x0004; // MK_SHIFT
    if (flags & (1ull << 18)) b |= 0x0008; // MK_CONTROL
    return b;
}

static void wm_mouse(uint32_t msg, int32_t x, int32_t y, uint32_t buttons) {
    g_wm_cursor_x = x;
    g_wm_cursor_y = y;
    uint64_t lp = ((uint64_t)(uint32_t)y << 16) | ((uint64_t)(uint32_t)x & 0xffff);
    wm_push(msg, WM_HWND, buttons, lp, 0, 0, 0, 0);
    if (msg == 0x0201) { g_wm_key_down[0x01] = 1; g_wm_key_pressed[0x01] = 1; }
    if (msg == 0x0202) g_wm_key_down[0x01] = 0;
    if (msg == 0x0204) { g_wm_key_down[0x02] = 1; g_wm_key_pressed[0x02] = 1; }
    if (msg == 0x0205) g_wm_key_down[0x02] = 0;
}

static void wm_script_load(void) {
    if (g_wm_script_loaded) return;
    g_wm_script_loaded = 1;
    const char *s = getenv("LYSIS_WM_SCRIPT");
    if (!s) return;
    while (*s && g_wm_script_n < 32) {
        while (*s == ',' || *s == ' ') s++;
        if (!*s) break;
        uint32_t pump = 0;
        while (*s >= '0' && *s <= '9') { pump = pump * 10 + (uint32_t)(*s - '0'); s++; }
        if (*s != ':') break;
        s++;
        char kind = *s ? *s++ : 'k';
        if (*s != ':') break;
        s++;
        int32_t a = 0, b = 0;
        int neg = 0;
        if (*s == '-') { neg = 1; s++; }
        while (*s >= '0' && *s <= '9') { a = a * 10 + (*s - '0'); s++; }
        if (neg) a = -a;
        if (*s == ':') {
            s++;
            neg = 0;
            if (*s == '-') { neg = 1; s++; }
            while (*s >= '0' && *s <= '9') { b = b * 10 + (*s - '0'); s++; }
            if (neg) b = -b;
        }
        g_wm_script[g_wm_script_n].pump = pump;
        g_wm_script[g_wm_script_n].kind = kind;
        g_wm_script[g_wm_script_n].a = a;
        g_wm_script[g_wm_script_n].b = b;
        g_wm_script_n++;
        while (*s && *s != ',') s++;
    }
}

static void wm_script_fire(void) {
    wm_script_load();
    if (g_wm_script_n == 0 || !g_loaded || !g_app) return;
    for (int i = 0; i < g_wm_script_n; i++) {
        if (g_wm_script[i].pump != g_wm_pump_count) continue;
        char kind = g_wm_script[i].kind;
        id ev = 0;
        if (kind == 'k') {
            void *cg = 0;
            void *(*create_kb)(void *, unsigned short, int) = (void *(*)(void *, unsigned short, int))dlsym(RTLD_DEFAULT, "CGEventCreateKeyboardEvent");
            if (!create_kb) return;
            cg = create_kb(0, (unsigned short)g_wm_script[i].a, g_wm_script[i].b ? 1 : 0);
            if (!cg) return;
            ev = send1pr(class_named("NSEvent"), "eventWithCGEvent:", cg);
            void (*cf_release)(void *) = (void (*)(void *))dlsym(RTLD_DEFAULT, "CFRelease");
            if (cf_release) cf_release(cg);
        } else if (kind == 'm' || kind == 'd' || kind == 'u') {
            void *cg = 0;
            void *(*create_mouse)(void *, uint32_t, CGPoint, uint32_t) = (void *(*)(void *, uint32_t, CGPoint, uint32_t))dlsym(RTLD_DEFAULT, "CGEventCreateMouseEvent");
            if (!create_mouse) return;
            uint32_t mt = kind == 'm' ? 5u : (kind == 'd' ? 1u : 2u);
            CGPoint pt;
            pt.x = (double)g_wm_script[i].a;
            pt.y = (double)g_wm_script[i].b;
            cg = create_mouse(0, mt, pt, 0);
            if (!cg) return;
            ev = send1pr(class_named("NSEvent"), "eventWithCGEvent:", cg);
            void (*cf_release)(void *) = (void (*)(void *))dlsym(RTLD_DEFAULT, "CFRelease");
            if (cf_release) cf_release(cg);
        }
        if (ev) send2rr(g_app, "postEvent:atStart:", ev, (void *)0);
    }
}

static const char *send0s(id o, const char *s) {
    return (const char *)((msg0r)p_objc_msgSend)(o, p_sel_registerName(s));
}

typedef CGPoint (*msg0pt)(id, SEL);
static CGPoint send0pt(id o, const char *s) {
    return ((msg0pt)p_objc_msgSend)(o, p_sel_registerName(s));
}

typedef double (*msg0d)(id, SEL);
static double send0d(id o, const char *s) {
    return ((msg0d)p_objc_msgSend)(o, p_sel_registerName(s));
}

static void wm_pump_events(void) {
    if (!g_loaded) gfx_load();
    if (!g_loaded) return;
    if (!g_app) {
        g_app = send0(class_named("NSApplication"), "sharedApplication");
        if (!g_app) return;
        send1l(g_app, "setActivationPolicy:", 0);
        send0v(g_app, "finishLaunching");
    }
    g_wm_pump_count++;
    wm_script_fire();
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
        long type = send1lr(ev, "type");
        if (type == 10 || type == 11) { // NSKeyDown / NSKeyUp
            uint32_t kc = (uint32_t)send1lr(ev, "keyCode") & 0xffff;
            uint32_t vk = mac_to_vk(kc);
            uint32_t ch = 0;
            id chars = send0(ev, "characters");
            if (chars) {
                const char *cs = send0s(chars, "UTF8String");
                if (cs && cs[0] && (unsigned char)cs[0] < 0x80) ch = (unsigned char)cs[0];
            }
            long flags = send1lr(ev, "modifierFlags");
            int repeat = (int)(send1lr(ev, "isARepeat") & 0xff);
            wm_key(vk, type == 10, ch, vk_to_scan(vk), repeat);
            wm_flags_changed((uint64_t)flags);
        } else if (type == 12) { // NSFlagsChanged
            wm_flags_changed((uint64_t)send1lr(ev, "modifierFlags"));
        } else if (type == 1 || type == 2 || type == 3 || type == 4 || type == 5 || type == 6 || type == 7) {
            CGPoint pt = send0pt(ev, "locationInWindow");
            int32_t x = (int32_t)pt.x;
            int32_t y = (int32_t)((double)g_h - pt.y);
            uint32_t b = wm_buttons((uint64_t)send1lr(ev, "modifierFlags"));
            if (type == 1 || type == 6) b |= 0x0001;
            if (type == 3 || type == 7) b |= 0x0002;
            uint32_t msg = 0x0200;
            if (type == 1) msg = 0x0201;
            else if (type == 2) msg = 0x0202;
            else if (type == 3) msg = 0x0204;
            else if (type == 4) msg = 0x0205;
            wm_mouse(msg, x, y, b);
        } else if (type == 22) { // NSScrollWheel
            double dy = send0d(ev, "scrollingDeltaY");
            int32_t delta = (int32_t)(dy * 120.0);
            uint64_t wp = ((uint64_t)(uint32_t)delta << 16);
            uint64_t lp = ((uint64_t)(uint32_t)g_wm_cursor_y << 16) | ((uint64_t)(uint32_t)g_wm_cursor_x & 0xffff);
            wm_push(0x020A, WM_HWND, wp, lp, 0, 0, 0, 0);
        }
        send1p(app, "sendEvent:", ev);
        n++;
    }
    if (g_window) {
        int vis = (int)(send1lr(g_window, "isVisible") & 0xff);
        if (vis && !g_wm_was_visible) g_wm_was_visible = 1;
        if (!vis && g_wm_was_visible) {
            g_wm_was_visible = 0;
            wm_push(0x0012, 0, 0, 0, 0, 0, 0, 0); // WM_QUIT
        }
    }
    if (pool && p_objc_autoreleasePoolPop) p_objc_autoreleasePoolPop(pool);
}

// ---- WinMem service entry points (lysis_wm_*) ----

uint32_t lysis_wm_pump(void) {
    wm_pump_events();
    return g_wm_count;
}

uint32_t lysis_wm_event_count(void) {
    return g_wm_count;
}

uint64_t lysis_wm_event_get(uint32_t idx, uint32_t field) {
    if (idx >= g_wm_count) return 0;
    WmEvent *e = &g_wm_ev[(g_wm_head + idx) % WM_EV_CAP];
    switch (field) {
    case 0: return e->msg;
    case 1: return e->wparam;
    case 2: return e->lparam;
    case 3: return e->time;
    case 4: return (uint64_t)(uint32_t)e->x;
    case 5: return (uint64_t)(uint32_t)e->y;
    case 6: return e->ch;
    case 7: return e->vk;
    case 8: return e->scan;
    case 9: return e->flags;
    case 10: return e->hwnd;
    default: return 0;
    }
}

void lysis_wm_event_remove(uint32_t idx) {
    if (idx >= g_wm_count) return;
    for (uint32_t i = idx; i + 1 < g_wm_count; i++) {
        g_wm_ev[(g_wm_head + i) % WM_EV_CAP] = g_wm_ev[(g_wm_head + i + 1) % WM_EV_CAP];
    }
    g_wm_count--;
}

void lysis_wm_event_push(uint32_t msg, uint64_t hwnd, uint64_t wp, uint64_t lp, uint32_t ch, uint32_t vk, uint32_t scan) {
    wm_push(msg, hwnd, wp, lp, ch, vk, scan, 0);
}

void lysis_wm_event_clear(void) {
    g_wm_head = 0;
    g_wm_count = 0;
}

uint32_t lysis_wm_key_state(uint32_t vk) {
    if (vk >= 256) return 0;
    uint32_t r = g_wm_key_down[vk] ? 0x8000u : 0u;
    if (g_wm_key_pressed[vk]) { r |= 1u; g_wm_key_pressed[vk] = 0; }
    return r;
}

uint32_t lysis_wm_key_down(uint32_t vk) {
    if (vk >= 256) return 0;
    return g_wm_key_down[vk] ? 0x8000u : 0u;
}

void lysis_wm_key_set(uint32_t vk, uint32_t down) {
    if (vk >= 256) return;
    if (down) {
        if (!g_wm_key_down[vk]) g_wm_key_pressed[vk] = 1;
        g_wm_key_down[vk] = 1;
    } else {
        g_wm_key_down[vk] = 0;
    }
}

uint32_t lysis_wm_key_char(uint32_t vk) {
    if (vk >= 256) return 0;
    return g_wm_key_char[vk];
}

void lysis_wm_set_key_char(uint32_t vk, uint32_t ch) {
    if (vk >= 256) return;
    g_wm_key_char[vk] = ch;
}

int32_t lysis_wm_cursor_x(void) { return g_wm_cursor_x; }
int32_t lysis_wm_cursor_y(void) { return g_wm_cursor_y; }
void lysis_wm_set_cursor(int32_t x, int32_t y) { g_wm_cursor_x = x; g_wm_cursor_y = y; }

int32_t lysis_wm_show_cursor(int32_t show) {
    if (show > 0) g_wm_show_cursor++;
    else if (show < 0) g_wm_show_cursor--;
    return g_wm_show_cursor;
}

void lysis_wm_clip_cursor(int32_t x0, int32_t y0, int32_t x1, int32_t y1, int32_t on) {
    g_wm_clip[0] = x0; g_wm_clip[1] = y0; g_wm_clip[2] = x1; g_wm_clip[3] = y1;
    g_wm_clip_on = on ? 1 : 0;
}

int32_t lysis_wm_clip_get(uint32_t i) {
    if (i >= 4) return 0;
    return g_wm_clip[i];
}

int32_t lysis_wm_clip_on(void) { return g_wm_clip_on; }

void lysis_wm_set_capture(uint64_t hwnd) { g_wm_capture = hwnd; }
uint64_t lysis_wm_get_capture(void) { return g_wm_capture; }

static void wm_copy_name(char *dst, uint64_t src, uint32_t wide) {
    if (!src) { dst[0] = 0; return; }
    int i = 0;
    if (wide) {
        const uint16_t *w = (const uint16_t *)(uintptr_t)src;
        while (i < 63 && w[i]) { dst[i] = (char)(w[i] < 128 ? w[i] : '?'); i++; }
    } else {
        const char *c = (const char *)(uintptr_t)src;
        while (i < 63 && c[i]) { dst[i] = c[i]; i++; }
    }
    dst[i] = 0;
}

void lysis_wm_register_class(uint64_t name_ptr, uint32_t wide, uint64_t proc) {
    wm_copy_name(g_wm_class_name, name_ptr, wide);
    g_wm_class_proc = proc;
    g_wm_have_class = 1;
}

void lysis_wm_create_window(uint64_t class_ptr, uint32_t wide) {
    char name[64];
    wm_copy_name(name, class_ptr, wide);
    if (g_wm_have_class && strcmp(name, g_wm_class_name) == 0) {
        g_wm_wndproc = g_wm_class_proc;
    } else {
        g_wm_wndproc = 0;
    }
    g_wm_was_visible = 0;
}

uint64_t lysis_wm_window_proc(uint64_t hwnd) {
    if (hwnd == WM_HWND) return g_wm_wndproc;
    return 0;
}

uint32_t lysis_wm_host_window(void) { return g_window ? 1 : 0; }

uint32_t lysis_wm_window_visible(void) {
    if (!g_window) return 1;
    return (uint32_t)(send1lr(g_window, "isVisible") & 0xff);
}

void lysis_wm_set_title(uint64_t title_ptr, uint32_t wide) {
    if (!g_loaded || !g_window) return;
    char buf[256];
    wm_copy_name(buf, title_ptr, wide);
    id ns = send1sr(class_named("NSString"), "stringWithUTF8String:", buf);
    if (ns) send1p(g_window, "setTitle:", ns);
}
