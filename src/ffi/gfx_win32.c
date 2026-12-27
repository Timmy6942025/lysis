// Windows arm64 native window/input host backend (mirrors the gfx_metal.c service surface).
// Compiled only on _WIN32; the macOS implementation remains src/ffi/gfx_metal.c.
#if defined(_WIN32)

#define WIN32_LEAN_AND_MEAN
#include <windows.h>
#include <stdint.h>
#include <string.h>
#include <stdlib.h>

#define WM_EV_CAP 256
#define WM_HWND 0x10001u

typedef struct {
    uint32_t msg;
    uint32_t time;
    uint64_t hwnd;
    uint64_t wparam;
    uint64_t lparam;
    int32_t x;
    int32_t y;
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
static uint64_t g_wm_wndproc;
static char g_wm_class_name[64];
static uint64_t g_wm_class_proc;
static int g_wm_have_class;
static HWND g_hwnd;
static int g_class_registered;
static uint32_t g_scratch[16];

static uint32_t wm_now_ms(void) {
    return (uint32_t)GetTickCount64();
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

static LRESULT CALLBACK lysis_wndproc(HWND hwnd, UINT msg, WPARAM wp, LPARAM lp) {
    uint64_t gh = WM_HWND;
    switch (msg) {
    case WM_KEYDOWN:
    case WM_SYSKEYDOWN:
        if (wp < 256) { if (!g_wm_key_down[wp]) g_wm_key_pressed[wp] = 1; g_wm_key_down[wp] = 1; }
        wm_push((uint32_t)msg, gh, (uint64_t)wp, (uint64_t)lp, 0, (uint32_t)wp, (uint32_t)((lp >> 16) & 0xff), 0);
        return 0;
    case WM_KEYUP:
    case WM_SYSKEYUP:
        if (wp < 256) g_wm_key_down[wp] = 0;
        wm_push((uint32_t)msg, gh, (uint64_t)wp, (uint64_t)lp, 0, (uint32_t)wp, (uint32_t)((lp >> 16) & 0xff), 0);
        return 0;
    case WM_CHAR:
    case WM_SYSCHAR:
        wm_push((uint32_t)msg, gh, (uint64_t)wp, (uint64_t)lp, (uint32_t)wp, 0, (uint32_t)((lp >> 16) & 0xff), 0);
        return 0;
    case WM_MOUSEMOVE:
    case WM_LBUTTONDOWN:
    case WM_LBUTTONUP:
    case WM_RBUTTONDOWN:
    case WM_RBUTTONUP:
    case WM_MBUTTONDOWN:
    case WM_MBUTTONUP:
    case WM_MOUSEWHEEL:
        g_wm_cursor_x = (int32_t)(int16_t)LOWORD(lp);
        g_wm_cursor_y = (int32_t)(int16_t)HIWORD(lp);
        wm_push((uint32_t)msg, gh, (uint64_t)wp, (uint64_t)lp, 0, 0, 0, 0);
        return 0;
    case WM_SIZE:
        wm_push((uint32_t)msg, gh, (uint64_t)wp, (uint64_t)lp, 0, 0, 0, 0);
        return 0;
    case WM_CLOSE:
        wm_push((uint32_t)msg, gh, 0, 0, 0, 0, 0, 0);
        return 0;
    case WM_DESTROY:
        wm_push((uint32_t)msg, gh, 0, 0, 0, 0, 0, 0);
        return 0;
    default:
        return DefWindowProcW(hwnd, msg, wp, lp);
    }
}

static int wm_make_window(int32_t w, int32_t h) {
    if (g_hwnd) return 0;
    if (w <= 0) w = 960;
    if (h <= 0) h = 540;
    HINSTANCE inst = GetModuleHandleW(NULL);
    if (!g_class_registered) {
        WNDCLASSW wc;
        memset(&wc, 0, sizeof wc);
        wc.style = CS_HREDRAW | CS_VREDRAW;
        wc.lpfnWndProc = lysis_wndproc;
        wc.hInstance = inst;
        wc.hCursor = LoadCursor(NULL, IDC_ARROW);
        wc.lpszClassName = L"LysisGfxWin32";
        if (!RegisterClassW(&wc)) return -1;
        g_class_registered = 1;
    }
    DWORD style = WS_OVERLAPPEDWINDOW;
    g_hwnd = CreateWindowExW(0, L"LysisGfxWin32", L"lysis", style,
                             CW_USEDEFAULT, CW_USEDEFAULT, w, h, NULL, NULL, inst, NULL);
    if (!g_hwnd) return -2;
    const char *headless = getenv("LYSIS_GFX_HEADLESS");
    if (!headless || !*headless || strcmp(headless, "0") == 0) {
        ShowWindow(g_hwnd, SW_SHOW);
        UpdateWindow(g_hwnd);
    }
    return 0;
}

static void wm_pump_win(void) {
    MSG msg;
    while (PeekMessageW(&msg, NULL, 0, 0, PM_REMOVE)) {
        TranslateMessage(&msg);
        DispatchMessageW(&msg);
    }
}

// ---- MetalGfx-style service surface ----

uint64_t lysis_gfx_metal_layer_create(int32_t w, int32_t h) {
    if (wm_make_window(w, h) != 0 && !g_hwnd) return 0;
    return (uint64_t)(uintptr_t)g_hwnd;
}

void lysis_gfx_metal_pump(void) { wm_pump_win(); }
void lysis_gfx_metal_destroy(void) {
    if (g_hwnd) { DestroyWindow(g_hwnd); g_hwnd = NULL; }
    g_wm_count = 0; g_wm_head = 0;
}
int32_t lysis_gfx_metal_layer_alive(void) { return g_hwnd ? 1 : 0; }
int32_t lysis_gfx_metal_window_number(void) { return (int32_t)(uintptr_t)g_hwnd; }

uint64_t lysis_gfx_scratch(void) { return (uint64_t)(uintptr_t)&g_scratch[0]; }

// Native Windows Vulkan: keep the guest instance create info unchanged.
uint64_t lysis_gfx_vk_rewrite_instance(uint64_t p_ci) { return p_ci; }

typedef struct {
    uint32_t sType;
    const void *pNext;
    uint32_t flags;
    HINSTANCE hinstance;
    HWND hwnd;
} LysisVkWin32SurfaceCI;
static LysisVkWin32SurfaceCI g_win32_ci;

uint64_t lysis_gfx_vk_metal_surface_ci(uint64_t hwnd, uint32_t w, uint32_t h) {
    (void)hwnd;
    if (!g_hwnd) wm_make_window((int32_t)w, (int32_t)h);
    if (!g_hwnd) return 0;
    g_win32_ci.sType = 1000009000u; // VK_STRUCTURE_TYPE_WIN32_SURFACE_CREATE_INFO_KHR
    g_win32_ci.pNext = NULL;
    g_win32_ci.flags = 0;
    g_win32_ci.hinstance = GetModuleHandleW(NULL);
    g_win32_ci.hwnd = g_hwnd;
    return (uint64_t)(uintptr_t)&g_win32_ci;
}

// ---- WinMem window/input entry points ----

uint32_t lysis_wm_pump(void) { wm_pump_win(); return g_wm_count; }
uint32_t lysis_wm_event_count(void) { return g_wm_count; }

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
    for (uint32_t i = idx; i + 1 < g_wm_count; i++)
        g_wm_ev[(g_wm_head + i) % WM_EV_CAP] = g_wm_ev[(g_wm_head + i + 1) % WM_EV_CAP];
    g_wm_count--;
}

void lysis_wm_event_push(uint32_t msg, uint64_t hwnd, uint64_t wp, uint64_t lp, uint32_t ch, uint32_t vk, uint32_t scan) {
    wm_push(msg, hwnd, wp, lp, ch, vk, scan, 0);
}
void lysis_wm_event_clear(void) { g_wm_head = 0; g_wm_count = 0; }

uint32_t lysis_wm_key_state(uint32_t vk) {
    if (vk >= 256) return 0;
    uint32_t r = g_wm_key_down[vk] ? 0x8000u : 0u;
    if (g_wm_key_pressed[vk]) { r |= 1u; g_wm_key_pressed[vk] = 0; }
    return r;
}
uint32_t lysis_wm_key_down(uint32_t vk) { return vk < 256 && g_wm_key_down[vk] ? 0x8000u : 0u; }
void lysis_wm_key_set(uint32_t vk, uint32_t down) {
    if (vk >= 256) return;
    if (down) { if (!g_wm_key_down[vk]) g_wm_key_pressed[vk] = 1; g_wm_key_down[vk] = 1; }
    else g_wm_key_down[vk] = 0;
}
uint32_t lysis_wm_key_char(uint32_t vk) { return vk < 256 ? g_wm_key_char[vk] : 0; }
void lysis_wm_set_key_char(uint32_t vk, uint32_t ch) { if (vk < 256) g_wm_key_char[vk] = ch; }

int32_t lysis_wm_cursor_x(void) { return g_wm_cursor_x; }
int32_t lysis_wm_cursor_y(void) { return g_wm_cursor_y; }
void lysis_wm_set_cursor(int32_t x, int32_t y) { g_wm_cursor_x = x; g_wm_cursor_y = y; }
int32_t lysis_wm_show_cursor(int32_t show) {
    if (show > 0) g_wm_show_cursor++;
    else if (show < 0) g_wm_show_cursor--;
    ShowCursor(g_wm_show_cursor > 0 ? TRUE : FALSE);
    return g_wm_show_cursor;
}
void lysis_wm_clip_cursor(int32_t x0, int32_t y0, int32_t x1, int32_t y1, int32_t on) {
    g_wm_clip[0] = x0; g_wm_clip[1] = y0; g_wm_clip[2] = x1; g_wm_clip[3] = y1;
    g_wm_clip_on = on ? 1 : 0;
    if (on) {
        RECT r; r.left = x0; r.top = y0; r.right = x1; r.bottom = y1;
        ClipCursor(&r);
    } else {
        ClipCursor(NULL);
    }
}
int32_t lysis_wm_clip_get(uint32_t i) { return i < 4 ? g_wm_clip[i] : 0; }
int32_t lysis_wm_clip_on(void) { return g_wm_clip_on; }
void lysis_wm_set_capture(uint64_t hwnd) {
    g_wm_capture = hwnd;
    if (hwnd && g_hwnd) SetCapture(g_hwnd);
    else ReleaseCapture();
}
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
    if (g_wm_have_class && strcmp(name, g_wm_class_name) == 0) g_wm_wndproc = g_wm_class_proc;
    else g_wm_wndproc = 0;
    if (!g_hwnd) wm_make_window(960, 540);
}

uint64_t lysis_wm_window_proc(uint64_t hwnd) {
    if (hwnd == WM_HWND) return g_wm_wndproc;
    return 0;
}
uint32_t lysis_wm_host_window(void) { return g_hwnd ? 1 : 0; }
uint32_t lysis_wm_window_visible(void) { return g_hwnd ? (IsWindowVisible(g_hwnd) ? 1u : 0u) : 1u; }

void lysis_wm_set_title(uint64_t title_ptr, uint32_t wide) {
    if (!g_hwnd) return;
    if (wide) {
        const uint16_t *w = (const uint16_t *)(uintptr_t)title_ptr;
        SetWindowTextW(g_hwnd, (LPCWSTR)w);
    } else {
        char buf[256];
        wm_copy_name(buf, title_ptr, 0);
        SetWindowTextA(g_hwnd, buf);
    }
}

#endif
