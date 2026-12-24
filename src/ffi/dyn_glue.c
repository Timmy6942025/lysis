// dyn_glue.c — host-side glue for Gate 2: thunking a dynamically linked x86-64 Linux
// (glibc) binary's libc/libm/pthread imports onto the native macOS libc.
//
// The Blood dynamic loader resolves each imported symbol: function symbols are pointed at
// guest x86-64 stub bytes (mov eax, THUNK_BASE|idx; syscall; ret) and the stub's syscall
// re-enters Blood's dispatch, which jumps to a JIT SysV->AAPCS64 thunk that calls the host
// symbol. Variadic printf-family calls cannot be forwarded through a plain C ABI thunk
// (the guest's register-save area is SysV, not Apple's stack varargs), so they are
// formatted here by walking the guest format string and pulling integer/FP arguments
// from the guest Cpu words in SysV order. pthread_create/join run guest start routines on
// host pthreads that re-enter Blood through the exported lysis_guest_thread_start.
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <dlfcn.h>
#include <pthread.h>
#include <sched.h>
#include <unistd.h>
#include <sys/mman.h>
#include <sys/resource.h>
#include <time.h>
#ifdef __APPLE__
#include <mach/mach.h>
#endif

static uint64_t g_ctx = 0;
uint64_t lysis_dyn_get_ctx(void) { return g_ctx; }
void lysis_dyn_set_ctx(uint64_t p) { g_ctx = p; }

// -- Gate 3.1: guest DT_NEEDED soname -> host dylib mapping -------------------------
// Linux graphics binaries declare libSDL2-2.0.so.0 / libGL.so.1 / libvulkan.so.1 in
// DT_NEEDED. The host equivalents are the user-level SDL2 dylib, the OpenGL framework
// (dyld shared cache) and MoltenVK. Imports are still resolved by symbol name through
// dlsym; this table only decides which host images are dlopen'ed.
typedef struct {
  const char *soname;
  const char *paths[4];
} GuestLib;

static const GuestLib g_guest_libs[] = {
  {"libSDL2-2.0.so.0", {"%s/.homebrew/lib/libSDL2.dylib", "/opt/homebrew/lib/libSDL2.dylib", "libSDL2-2.0.0.dylib", 0}},
  {"libSDL2.so", {"%s/.homebrew/lib/libSDL2.dylib", "/opt/homebrew/lib/libSDL2.dylib", "libSDL2-2.0.0.dylib", 0}},
  {"libSDL2_image-2.0.so.0", {"%s/.homebrew/lib/libSDL2_image.dylib", "/opt/homebrew/lib/libSDL2_image.dylib", 0, 0}},
  {"libSDL2_ttf-2.0.so.0", {"%s/.homebrew/lib/libSDL2_ttf.dylib", "/opt/homebrew/lib/libSDL2_ttf.dylib", 0, 0}},
  {"libGL.so.1", {"/System/Library/Frameworks/OpenGL.framework/OpenGL", "%s/.homebrew/lib/libGL.dylib", 0, 0}},
  {"libGLX.so.0", {"/System/Library/Frameworks/OpenGL.framework/OpenGL", 0, 0, 0}},
  {"libOpenGL.so.0", {"/System/Library/Frameworks/OpenGL.framework/OpenGL", 0, 0, 0}},
  {"libEGL.so.1", {"%s/.homebrew/lib/libEGL.dylib", "/opt/homebrew/lib/libEGL.dylib", "libEGL.dylib", 0}},
  {"libGLESv2.so.2", {"%s/.homebrew/lib/libGLESv2.dylib", "/opt/homebrew/lib/libGLESv2.dylib", "libGLESv2.dylib", 0}},
  {"libvulkan.so.1", {"%s/.homebrew/lib/libMoltenVK.dylib", "/usr/local/lib/libMoltenVK.dylib", "libMoltenVK.dylib", 0}},
};

static const char *g_vk_wide_names[] = {
  "vkCmdPipelineBarrier",
  "vkCmdWaitEvents",
  "vkCmdBlitImage",
  "vkCmdResolveImage",
  "vkCmdBindDescriptorSets",
};
#define VK_WIDE_N 5
#define GUEST_LIB_N ((int)(sizeof g_guest_libs / sizeof g_guest_libs[0]))
static void *g_lib_handles[GUEST_LIB_N];
static int g_lib_tried[GUEST_LIB_N];

static int starts_with(const char *s, const char *p) {
  while (*p) {
    if (*s++ != *p++) return 0;
  }
  return 1;
}

static int find_guest_lib(const char *soname) {
  if (!soname) return -1;
  for (int i = 0; i < GUEST_LIB_N; i++) {
    const char *s = g_guest_libs[i].soname;
    if (starts_with(soname, s)) {
      size_t n = strlen(s);
      if (soname[n] == 0 || soname[n] == '.' || !strcmp(s, "libSDL2.so")) return i;
    }
  }
  return -1;
}

static void *load_guest_lib_idx(int i) {
  if (i < 0 || i >= GUEST_LIB_N) return 0;
  if (g_lib_tried[i]) return g_lib_handles[i];
  g_lib_tried[i] = 1;
  const char *home = getenv("HOME");
  char buf[1024];
  for (int k = 0; k < 4; k++) {
    const char *p = g_guest_libs[i].paths[k];
    if (!p) break;
    if (strstr(p, "%s")) {
      if (!home) continue;
      snprintf(buf, sizeof buf, p, home);
    } else {
      snprintf(buf, sizeof buf, "%s", p);
    }
    void *h = dlopen(buf, RTLD_NOW | RTLD_LOCAL);
    if (h) {
      g_lib_handles[i] = h;
      return h;
    }
  }
  return 0;
}

static void *guest_lib_handle(const char *soname) {
  int i = find_guest_lib(soname);
  return i < 0 ? 0 : load_guest_lib_idx(i);
}

static int core_lib(const char *s) {
  return starts_with(s, "libc.so") || starts_with(s, "libm.so") || starts_with(s, "libpthread") ||
         starts_with(s, "libdl.so") || starts_with(s, "librt.so") || starts_with(s, "libgcc_s") ||
         starts_with(s, "ld-linux") || starts_with(s, "linux-vdso");
}

// Called by src/loader/elf.blood for each DT_NEEDED entry.
uint64_t lysis_dyn_dlopen(const char *soname) {
  if (!soname) return 0;
  if (core_lib(soname)) return 1;
  int i = find_guest_lib(soname);
  if (i < 0) return 0;
  return load_guest_lib_idx(i) ? 1 : 0;
}

uint64_t lysis_dyn_rss_kib(void) {
#ifdef __APPLE__
  mach_task_basic_info_data_t info;
  mach_msg_type_number_t count = MACH_TASK_BASIC_INFO_COUNT;
  if (task_info(mach_task_self(), MACH_TASK_BASIC_INFO, (task_info_t)&info, &count) == KERN_SUCCESS)
    return (uint64_t)(info.resident_size / 1024);
#endif
  return 0;
}

uint64_t lysis_dyn_peak_rss_kib(void) {
  struct rusage ru;
  if (getrusage(RUSAGE_SELF, &ru) == 0) {
#ifdef __APPLE__
    return (uint64_t)(ru.ru_maxrss / 1024);
#else
    return (uint64_t)ru.ru_maxrss;
#endif
  }
  return 0;
}

long lysis_host_sum8(long, long, long, long, long, long, long, long);
typedef struct { long quot; long rem; } lysis_ldiv_t;
lysis_ldiv_t lysis_host_ldiv(long, long);

uint64_t lysis_dyn_dlsym(const char *name) {
  if (!name) return 0;
  if (!strcmp(name, "lysis_dyn_rss_kib")) return (uint64_t)(uintptr_t)lysis_dyn_rss_kib;
  if (!strcmp(name, "lysis_dyn_peak_rss_kib")) return (uint64_t)(uintptr_t)lysis_dyn_peak_rss_kib;
  if (!strcmp(name, "lysis_host_sum8")) return (uint64_t)(uintptr_t)lysis_host_sum8;
  if (!strcmp(name, "lysis_host_ldiv")) return (uint64_t)(uintptr_t)lysis_host_ldiv;
  void *p = dlsym(RTLD_DEFAULT, name);
  if (p) return (uint64_t)(uintptr_t)p;
  for (int i = 0; i < GUEST_LIB_N; i++) {
    if (g_lib_handles[i]) {
      p = dlsym(g_lib_handles[i], name);
      if (p) return (uint64_t)(uintptr_t)p;
    }
  }
  for (int i = 0; i < GUEST_LIB_N; i++) {
    void *h = load_guest_lib_idx(i);
    if (h) {
      p = dlsym(h, name);
      if (p) return (uint64_t)(uintptr_t)p;
    }
  }
  void *h = dlopen(0, RTLD_NOW | RTLD_GLOBAL);
  if (h) p = dlsym(h, name);
  return (uint64_t)(uintptr_t)p;
}

// Special-import codes shared with src/loader/elf.blood.
enum {
  SP_NONE = 0,
  SP_EXIT = 1,
  SP_PRINTF = 2,
  SP_FPRINTF = 3,
  SP_SNPRINTF = 4,
  SP_SPRINTF = 5,
  SP_START_MAIN = 6,
  SP_THREAD_EXIT = 7,
  SP_PTHREAD_CREATE = 8,
  SP_PTHREAD_JOIN = 9,
  SP_MUTEX_LOCK = 10,
  SP_MUTEX_UNLOCK = 11,
  SP_MUTEX_TRYLOCK = 12,
  SP_PTHREAD_SELF = 13,
  SP_PTHREAD_EQUAL = 14,
  SP_ERRNO_LOC = 15,
  SP_STACK_CHK_FAIL = 16,
  SP_CXA_FINALIZE = 17,
  SP_CXA_ATEXIT = 18,
  SP_STDOUT = 19,
  SP_STDERR = 20,
  SP_STDIN = 21,
  SP_PRINTF_CHK = 22,
  SP_FPRINTF_CHK = 23,
  SP_SNPRINTF_CHK = 24,
  SP_SPRINTF_CHK = 25,
  SP_EXIT_GROUP = 26,
  SP_FFLUSH = 28,
  SP_FPUTS = 29,
  SP_FPUTC = 30,
  SP_FWRITE = 31,
  // Gate 3.1: Linux Vulkan surface path (Xlib/XCB/Wayland -> VK_EXT_metal_surface).
  SP_VK_CREATE_INSTANCE = 32,
  SP_VK_ENUM_INSTANCE_EXT = 33,
  SP_VK_CREATE_SURFACE = 34,
  SP_VK_PRESENT_SUPPORT = 35,
  SP_VK_ACQUIRE_NEXT_IMAGE = 36,
  SP_VK_QUEUE_PRESENT = 37,
  // Linux clock ids differ from macOS (MONOTONIC 1 vs 6, *CPUTIME 2/3 vs 12/16).
  SP_CLOCK_GETTIME = 38,
  SP_CLOCK_GETRES = 39,
  // glReadPixels takes 7 arguments (6 regs + 1 stack); the generic thunk only carries
  // register args, so the glue reads the stack arg from the saved guest RSP.
  SP_GL_READ_PIXELS = 40,
  // Vulkan entry points with more than 6 integer/pointer args: the glue reads the
  // overflow args from the saved guest RSP (SysV stack layout).
  SP_VK_WIDE_BASE = 48
};

uint64_t lysis_dyn_special(const char *n) {
  if (!n) return 0;
  if (!strcmp(n, "printf")) return SP_PRINTF;
  if (!strcmp(n, "fprintf")) return SP_FPRINTF;
  if (!strcmp(n, "snprintf")) return SP_SNPRINTF;
  if (!strcmp(n, "sprintf")) return SP_SPRINTF;
  if (!strcmp(n, "__libc_start_main")) return SP_START_MAIN;
  if (!strcmp(n, "exit")) return SP_EXIT;
  if (!strcmp(n, "_exit") || !strcmp(n, "exit_group")) return SP_EXIT_GROUP;
  if (!strcmp(n, "pthread_create")) return SP_PTHREAD_CREATE;
  if (!strcmp(n, "pthread_join")) return SP_PTHREAD_JOIN;
  if (!strcmp(n, "pthread_mutex_lock")) return SP_MUTEX_LOCK;
  if (!strcmp(n, "pthread_mutex_unlock")) return SP_MUTEX_UNLOCK;
  if (!strcmp(n, "pthread_mutex_trylock")) return SP_MUTEX_TRYLOCK;
  if (!strcmp(n, "pthread_self")) return SP_PTHREAD_SELF;
  if (!strcmp(n, "pthread_equal")) return SP_PTHREAD_EQUAL;
  if (!strcmp(n, "__errno_location")) return SP_ERRNO_LOC;
  if (!strcmp(n, "__stack_chk_fail")) return SP_STACK_CHK_FAIL;
  if (!strcmp(n, "__cxa_finalize")) return SP_CXA_FINALIZE;
  if (!strcmp(n, "__cxa_atexit") || !strcmp(n, "atexit")) return SP_CXA_ATEXIT;
  if (!strcmp(n, "__printf_chk")) return SP_PRINTF_CHK;
  if (!strcmp(n, "__fprintf_chk")) return SP_FPRINTF_CHK;
  if (!strcmp(n, "__snprintf_chk")) return SP_SNPRINTF_CHK;
  if (!strcmp(n, "__sprintf_chk")) return SP_SPRINTF_CHK;
  if (!strcmp(n, "stdout")) return SP_STDOUT;
  if (!strcmp(n, "stderr")) return SP_STDERR;
  if (!strcmp(n, "stdin")) return SP_STDIN;
  if (!strcmp(n, "fflush")) return SP_FFLUSH;
  if (!strcmp(n, "fputs")) return SP_FPUTS;
  if (!strcmp(n, "fputc") || !strcmp(n, "putc")) return SP_FPUTC;
  if (!strcmp(n, "fwrite")) return SP_FWRITE;
  if (!strcmp(n, "vkCreateInstance")) return SP_VK_CREATE_INSTANCE;
  if (!strcmp(n, "vkEnumerateInstanceExtensionProperties")) return SP_VK_ENUM_INSTANCE_EXT;
  if (!strcmp(n, "vkCreateXlibSurfaceKHR") || !strcmp(n, "vkCreateXcbSurfaceKHR") ||
      !strcmp(n, "vkCreateWaylandSurfaceKHR"))
    return SP_VK_CREATE_SURFACE;
  if (!strcmp(n, "vkGetPhysicalDeviceXlibPresentationSupportKHR") ||
      !strcmp(n, "vkGetPhysicalDeviceXcbPresentationSupportKHR"))
    return SP_VK_PRESENT_SUPPORT;
  if (!strcmp(n, "vkAcquireNextImageKHR")) return SP_VK_ACQUIRE_NEXT_IMAGE;
  if (!strcmp(n, "vkQueuePresentKHR")) return SP_VK_QUEUE_PRESENT;
  if (!strcmp(n, "clock_gettime")) return SP_CLOCK_GETTIME;
  if (!strcmp(n, "clock_getres")) return SP_CLOCK_GETRES;
  if (!strcmp(n, "glReadPixels")) return SP_GL_READ_PIXELS;
  for (int i = 0; i < 4; i++)
    if (!strcmp(n, g_vk_wide_names[i])) return SP_VK_WIDE_BASE + (uint64_t)i;
  return 0;
}

static uint64_t get_int_arg(uint64_t *w, int idx) {
  static const int regw[6] = {7, 6, 2, 1, 8, 9};
  if (idx < 6) return w[regw[idx]];
  uint64_t rsp = w[4];
  return *(uint64_t *)(uintptr_t)(rsp + 8 + 8 * (idx - 6));
}

static uint64_t get_fp_arg(uint64_t *w, int idx) {
  if (idx < 8) return w[24 + 2 * idx];
  uint64_t rsp = w[4];
  return *(uint64_t *)(uintptr_t)(rsp + 8 + 8 * (6 + (idx - 8)));
}

static int fmt_core(uint64_t *w, int int_i, int fp_i, const char *fmt, char *out, size_t cap) {
  size_t len = 0;
  const char *p = fmt;
  while (*p) {
    char c = *p++;
    if (c != '%') {
      if (len + 1 < cap) out[len] = c;
      len++;
      continue;
    }
    if (*p == '%') {
      p++;
      if (len + 1 < cap) out[len] = '%';
      len++;
      continue;
    }
    char spec[80];
    int si = 0;
    spec[si++] = '%';
    while (*p && strchr("-+ #0'", *p)) {
      if (si < 48) spec[si++] = *p;
      p++;
    }
    if (*p == '*') {
      p++;
      int wv = (int)(int64_t)get_int_arg(w, int_i++);
      si += snprintf(spec + si, 16, "%d", wv);
    } else {
      while (*p >= '0' && *p <= '9') {
        if (si < 56) spec[si++] = *p;
        p++;
      }
    }
    if (*p == '.') {
      if (si < 60) spec[si++] = *p;
      p++;
      if (*p == '*') {
        p++;
        int pv = (int)(int64_t)get_int_arg(w, int_i++);
        si += snprintf(spec + si, 16, "%d", pv);
      } else {
        while (*p >= '0' && *p <= '9') {
          if (si < 60) spec[si++] = *p;
          p++;
        }
      }
    }
    int is_long = 0;
    while (*p && strchr("hljztLq", *p)) {
      if (*p == 'l' || *p == 'j' || *p == 'z' || *p == 't' || *p == 'q') is_long = 1;
      p++;
    }
    char conv = *p ? *p++ : ' ';
    char buf[512];
    int n = 0;
    switch (conv) {
    case 'd':
    case 'i': {
      uint64_t raw = get_int_arg(w, int_i++);
      int64_t v = is_long ? (int64_t)raw : (int64_t)(int32_t)raw;
      spec[si] = 'l';
      spec[si + 1] = 'l';
      spec[si + 2] = conv;
      spec[si + 3] = 0;
      n = snprintf(buf, sizeof buf, spec, (long long)v);
      break;
    }
    case 'u':
    case 'x':
    case 'X':
    case 'o': {
      uint64_t raw = get_int_arg(w, int_i++);
      uint64_t v = is_long ? raw : (uint64_t)(uint32_t)raw;
      spec[si] = 'l';
      spec[si + 1] = 'l';
      spec[si + 2] = conv;
      spec[si + 3] = 0;
      n = snprintf(buf, sizeof buf, spec, (unsigned long long)v);
      break;
    }
    case 'c': {
      int v = (int)get_int_arg(w, int_i++);
      spec[si] = conv;
      spec[si + 1] = 0;
      n = snprintf(buf, sizeof buf, spec, v);
      break;
    }
    case 's': {
      const char *s = (const char *)(uintptr_t)get_int_arg(w, int_i++);
      if (!s) s = "(null)";
      spec[si] = conv;
      spec[si + 1] = 0;
      n = snprintf(buf, sizeof buf, spec, s);
      break;
    }
    case 'p': {
      void *v = (void *)(uintptr_t)get_int_arg(w, int_i++);
      spec[si] = 'p';
      spec[si + 1] = 0;
      n = snprintf(buf, sizeof buf, spec, v);
      break;
    }
    case 'f':
    case 'F':
    case 'e':
    case 'E':
    case 'g':
    case 'G':
    case 'a':
    case 'A': {
      union {
        uint64_t u;
        double d;
      } u;
      u.u = get_fp_arg(w, fp_i++);
      spec[si] = conv;
      spec[si + 1] = 0;
      n = snprintf(buf, sizeof buf, spec, u.d);
      break;
    }
    case 'n': {
      (void)get_int_arg(w, int_i++);
      n = 0;
      break;
    }
    default: {
      spec[si] = conv;
      spec[si + 1] = 0;
      n = snprintf(buf, sizeof buf, "%%%s", spec + 1);
      break;
    }
    }
    if (n < 0) n = 0;
    if (n > (int)sizeof buf) n = (int)sizeof buf;
    for (int k = 0; k < n; k++) {
      if (len + 1 < cap) out[len] = buf[k];
      len++;
    }
  }
  if (cap) out[len < cap ? len : cap - 1] = 0;
  return (int)len;
}

static char g_fmtbuf[1 << 20];

uint64_t lysis_dyn_printf_c(uint64_t *w) {
  const char *fmt = (const char *)(uintptr_t)w[7];
  int n = fmt_core(w, 1, 0, fmt ? fmt : "(null)", g_fmtbuf, sizeof g_fmtbuf);
  size_t m = (size_t)n < sizeof g_fmtbuf ? (size_t)n : sizeof g_fmtbuf - 1;
  fwrite(g_fmtbuf, 1, m, stdout);
  return (uint64_t)n;
}

static FILE *guest_stream(uint64_t s);

uint64_t lysis_dyn_fprintf_c(uint64_t *w) {
  uint64_t stream = w[7];
  const char *fmt = (const char *)(uintptr_t)w[6];
  int n = fmt_core(w, 2, 0, fmt ? fmt : "(null)", g_fmtbuf, sizeof g_fmtbuf);
  size_t m = (size_t)n < sizeof g_fmtbuf ? (size_t)n : sizeof g_fmtbuf - 1;
  FILE *f = guest_stream(stream);
  if (f) fwrite(g_fmtbuf, 1, m, f);
  return (uint64_t)n;
}

uint64_t lysis_dyn_snprintf_c(uint64_t *w) {
  char *buf = (char *)(uintptr_t)w[7];
  size_t cap = (size_t)w[6];
  const char *fmt = (const char *)(uintptr_t)w[2];
  int n = fmt_core(w, 3, 0, fmt ? fmt : "(null)", g_fmtbuf, sizeof g_fmtbuf);
  if (buf && cap > 0) {
    size_t m = (size_t)n < cap - 1 ? (size_t)n : cap - 1;
    memcpy(buf, g_fmtbuf, m);
    buf[m] = 0;
  }
  return (uint64_t)n;
}

uint64_t lysis_dyn_sprintf_c(uint64_t *w) {
  char *buf = (char *)(uintptr_t)w[7];
  const char *fmt = (const char *)(uintptr_t)w[6];
  int n = fmt_core(w, 2, 0, fmt ? fmt : "(null)", g_fmtbuf, sizeof g_fmtbuf);
  if (buf) memcpy(buf, g_fmtbuf, (size_t)n + 1);
  return (uint64_t)n;
}

uint64_t lysis_dyn_printf_chk_c(uint64_t *w) {
  const char *fmt = (const char *)(uintptr_t)w[6];
  int n = fmt_core(w, 2, 0, fmt ? fmt : "(null)", g_fmtbuf, sizeof g_fmtbuf);
  size_t m = (size_t)n < sizeof g_fmtbuf ? (size_t)n : sizeof g_fmtbuf - 1;
  fwrite(g_fmtbuf, 1, m, stdout);
  return (uint64_t)n;
}

uint64_t lysis_dyn_fprintf_chk_c(uint64_t *w) {
  uint64_t stream = w[7];
  const char *fmt = (const char *)(uintptr_t)w[2];
  int n = fmt_core(w, 3, 0, fmt ? fmt : "(null)", g_fmtbuf, sizeof g_fmtbuf);
  size_t m = (size_t)n < sizeof g_fmtbuf ? (size_t)n : sizeof g_fmtbuf - 1;
  fwrite(g_fmtbuf, 1, m, stream == 2 ? stderr : stdout);
  return (uint64_t)n;
}

uint64_t lysis_dyn_snprintf_chk_c(uint64_t *w) {
  char *buf = (char *)(uintptr_t)w[7];
  size_t cap = (size_t)w[6];
  const char *fmt = (const char *)(uintptr_t)w[8];
  int n = fmt_core(w, 5, 0, fmt ? fmt : "(null)", g_fmtbuf, sizeof g_fmtbuf);
  if (buf && cap > 0) {
    size_t m = (size_t)n < cap - 1 ? (size_t)n : cap - 1;
    memcpy(buf, g_fmtbuf, m);
    buf[m] = 0;
  }
  return (uint64_t)n;
}

uint64_t lysis_dyn_sprintf_chk_c(uint64_t *w) {
  char *buf = (char *)(uintptr_t)w[7];
  const char *fmt = (const char *)(uintptr_t)w[1];
  int n = fmt_core(w, 4, 0, fmt ? fmt : "(null)", g_fmtbuf, sizeof g_fmtbuf);
  if (buf) memcpy(buf, g_fmtbuf, (size_t)n + 1);
  return (uint64_t)n;
}

// -- pthreads -----------------------------------------------------------------------

#define MAX_T 64
typedef struct {
  uint64_t stack_top;
  uint64_t entry;
  uint64_t arg;
  uint64_t retval;
  volatile int done;
  int used;
  pthread_t pt;
} GThread;
static GThread g_th[MAX_T];
extern uint64_t lysis_guest_thread_start(uint64_t idx);

static void *th_main(void *p) {
  uint64_t idx = (uint64_t)(uintptr_t)p;
  lysis_guest_thread_start(idx);
  return (void *)(uintptr_t)g_th[idx].retval;
}

uint64_t lysis_dyn_thread_entry(uint64_t idx) { return idx < MAX_T ? g_th[idx].entry : 0; }
uint64_t lysis_dyn_thread_arg(uint64_t idx) { return idx < MAX_T ? g_th[idx].arg : 0; }
uint64_t lysis_dyn_thread_stack_top(uint64_t idx) { return idx < MAX_T ? g_th[idx].stack_top : 0; }
void lysis_dyn_thread_finish(uint64_t idx, uint64_t retval) {
  if (idx < MAX_T) {
    g_th[idx].retval = retval;
    g_th[idx].done = 1;
  }
}

uint64_t lysis_dyn_pthread_create_c(uint64_t *w) {
  uint64_t *tidp = (uint64_t *)(uintptr_t)w[7];
  uint64_t entry = w[2];
  uint64_t arg = w[1];
  int idx = -1;
  for (int i = 0; i < MAX_T; i++)
    if (!g_th[i].used) {
      idx = i;
      break;
    }
  if (idx < 0) return 11;
  GThread *t = &g_th[idx];
  memset(t, 0, sizeof *t);
  size_t sz = 1024 * 1024;
  void *stk = mmap(NULL, sz, PROT_READ | PROT_WRITE, MAP_PRIVATE | MAP_ANONYMOUS, -1, 0);
  if (stk == MAP_FAILED) return 12;
  t->stack_top = (uint64_t)(uintptr_t)stk + sz;
  t->entry = entry;
  t->arg = arg;
  t->used = 1;
  if (tidp) *tidp = (uint64_t)(idx + 1);
  if (pthread_create(&t->pt, NULL, th_main, (void *)(uintptr_t)idx) != 0) {
    t->used = 0;
    return 11;
  }
  return 0;
}

uint64_t lysis_dyn_pthread_join_c(uint64_t *w) {
  uint64_t h = w[7];
  uint64_t retp = w[6];
  if (h == 0 || h > MAX_T) return 22;
  GThread *t = &g_th[h - 1];
  pthread_join(t->pt, NULL);
  if (retp) *(uint64_t *)(uintptr_t)retp = t->retval;
  t->used = 0;
  return 0;
}

uint64_t lysis_dyn_mutex_lock_c(uint64_t *w) {
  volatile int *l = (volatile int *)(uintptr_t)w[7];
  if (!l) return 22;
  int spins = 0;
  for (;;) {
    int e = 0;
    if (__atomic_compare_exchange_n(l, &e, 1, 0, __ATOMIC_ACQUIRE, __ATOMIC_RELAXED)) return 0;
    if (++spins > 400) {
      sched_yield();
      spins = 0;
    }
  }
}

uint64_t lysis_dyn_mutex_unlock_c(uint64_t *w) {
  volatile int *l = (volatile int *)(uintptr_t)w[7];
  if (!l) return 22;
  __atomic_store_n(l, 0, __ATOMIC_RELEASE);
  return 0;
}

uint64_t lysis_dyn_mutex_trylock_c(uint64_t *w) {
  volatile int *l = (volatile int *)(uintptr_t)w[7];
  if (!l) return 22;
  int e = 0;
  if (__atomic_compare_exchange_n(l, &e, 1, 0, __ATOMIC_ACQUIRE, __ATOMIC_RELAXED)) return 0;
  return 16;
}

uint64_t lysis_dyn_pthread_self_c(uint64_t *w) {
  (void)w;
  return (uint64_t)(uintptr_t)pthread_self();
}

uint64_t lysis_dyn_pthread_equal_c(uint64_t *w) { return w[7] == w[6] ? 1 : 0; }

static __thread int t_errno;
uint64_t lysis_dyn_errno_loc_c(uint64_t *w) {
  (void)w;
  return (uint64_t)(uintptr_t)&t_errno;
}

uint64_t lysis_dyn_stack_chk_fail_c(uint64_t *w) {
  (void)w;
  static const char msg[] = "stack smashing detected\n";
  (void)!write(2, msg, sizeof msg - 1);
  abort();
  return 0;
}

uint64_t lysis_dyn_zero_c(uint64_t *w) {
  (void)w;
  return 0;
}

// FILE* stream arguments arrive as the guest stdout/stderr/stdin sentinels
// (1/2/0) written into the executable's data cells; map them to host streams.
static FILE *guest_stream(uint64_t s) {
  if (s == 2) return stderr;
  if (s == 1) return stdout;
  if (s >= 4096) return (FILE *)(uintptr_t)s; // host FILE* from fopen/cloned stream
  return NULL;
}

uint64_t lysis_dyn_fflush_c(uint64_t *w) {
  uint64_t s = w[7];
  if (s == 0) return (uint64_t)fflush(NULL);
  FILE *f = guest_stream(s);
  if (!f) return 0;
  return (uint64_t)fflush(f);
}

uint64_t lysis_dyn_fputs_c(uint64_t *w) {
  const char *str = (const char *)(uintptr_t)w[7];
  FILE *f = guest_stream(w[6]);
  if (!f) return 0;
  if (!str) return 0;
  return (uint64_t)fputs(str, f);
}

uint64_t lysis_dyn_fputc_c(uint64_t *w) {
  int c = (int)w[7];
  FILE *f = guest_stream(w[6]);
  if (!f) return (uint64_t)(unsigned char)c;
  return (uint64_t)(unsigned char)fputc(c, f);
}

uint64_t lysis_dyn_fwrite_c(uint64_t *w) {
  const void *ptr = (const void *)(uintptr_t)w[7];
  size_t size = (size_t)w[6];
  size_t nmemb = (size_t)w[2];
  FILE *f = guest_stream(w[1]);
  if (!f || !ptr) return 0;
  return (uint64_t)fwrite(ptr, size, nmemb, f);
}

// -- Gate 3.1: Linux Vulkan WSI -> MoltenVK / Metal ---------------------------------
// A Linux Vulkan guest asks for VK_KHR_xlib_surface / VK_KHR_xcb_surface. On this host
// MoltenVK only implements VK_EXT_metal_surface: the instance create info is rewritten by
// gfx_metal.m, the guest surface create info is discarded and replaced with the
// NSWindow/CAMetalLayer surface, and acquire/present pump AppKit events.

extern uint64_t lysis_gfx_vk_rewrite_instance(uint64_t p_ci);
extern uint64_t lysis_gfx_vk_metal_surface_ci(uint64_t hwnd, uint32_t w, uint32_t h);
extern void lysis_gfx_metal_pump(void);

static uint64_t vk_fn(const char *name) {
  void *h = guest_lib_handle("libvulkan.so.1");
  if (!h) return 0;
  return (uint64_t)(uintptr_t)dlsym(h, name);
}

uint64_t lysis_dyn_vk_create_instance_c(uint64_t *w) {
  uint64_t p_ci = w[7], p_alloc = w[6], p_inst = w[2];
  uint64_t rci = p_ci ? lysis_gfx_vk_rewrite_instance(p_ci) : 0;
  uint64_t fn = vk_fn("vkCreateInstance");
  if (!fn) return (uint64_t)(uint32_t)(int32_t)-9;
  return (uint64_t)(uint32_t)((int32_t (*)(uint64_t, uint64_t, uint64_t))(uintptr_t)fn)(rci, p_alloc, p_inst);
}

typedef struct {
  char name[256];
  uint32_t spec_version;
} VkExtPropC;

uint64_t lysis_dyn_vk_enum_instance_ext_c(uint64_t *w) {
  uint64_t layer = w[7], p_count = w[6], p_props = w[2];
  if (!p_count) return (uint64_t)(uint32_t)(int32_t)-5; // VK_ERROR_INITIALIZATION_FAILED
  uint32_t *count = (uint32_t *)(uintptr_t)p_count;
  uint64_t fn = vk_fn("vkEnumerateInstanceExtensionProperties");
  if (!fn) return (uint64_t)(uint32_t)(int32_t)-9;
  int32_t (*enumfn)(uint64_t, uint32_t *, void *) = (int32_t (*)(uint64_t, uint32_t *, void *))(uintptr_t)fn;
  if (!p_props) {
    uint32_t n = 0;
    int32_t r = enumfn(layer, &n, 0);
    if (r != 0) return (uint64_t)(uint32_t)r;
    *count = n + 2;
    return 0;
  }
  uint32_t cap = *count;
  uint32_t n = cap;
  int32_t r = enumfn(layer, &n, (void *)(uintptr_t)p_props);
  if (r != 0 && r != 5) { // VK_INCOMPLETE: still append if room
    *count = n;
    return (uint64_t)(uint32_t)r;
  }
  VkExtPropC *out = (VkExtPropC *)(uintptr_t)p_props;
  static const char *extra[2] = {"VK_KHR_xlib_surface", "VK_KHR_xcb_surface"};
  uint32_t total = n;
  for (int i = 0; i < 2; i++) {
    if (total < cap) {
      memset(&out[total], 0, sizeof out[total]);
      strncpy(out[total].name, extra[i], sizeof out[total].name - 1);
      out[total].spec_version = 6;
    }
    total++;
  }
  *count = total;
  return 0;
}

uint64_t lysis_dyn_vk_create_surface_c(uint64_t *w) {
  uint64_t inst = w[7], p_alloc = w[2], p_surf = w[1];
  uint64_t mci = lysis_gfx_vk_metal_surface_ci(0, 960, 540);
  uint64_t fn = vk_fn("vkCreateMetalSurfaceEXT");
  if (!fn || !mci) return (uint64_t)(uint32_t)(int32_t)-7; // VK_ERROR_EXTENSION_NOT_PRESENT
  return (uint64_t)(uint32_t)((int32_t (*)(uint64_t, uint64_t, uint64_t, uint64_t))(uintptr_t)fn)(
      inst, mci, p_alloc, p_surf);
}

uint64_t lysis_dyn_vk_present_support_c(uint64_t *w) {
  (void)w;
  return 1;
}

uint64_t lysis_dyn_vk_acquire_next_image_c(uint64_t *w) {
  uint64_t fn = vk_fn("vkAcquireNextImageKHR");
  if (!fn) return (uint64_t)(uint32_t)(int32_t)-3; // VK_ERROR_INITIALIZATION_FAILED
  int32_t r = ((int32_t (*)(uint64_t, uint64_t, uint64_t, uint64_t, uint64_t, uint64_t))(uintptr_t)fn)(
      w[7], w[6], w[2], w[1], w[8], w[9]);
  lysis_gfx_metal_pump();
  return (uint64_t)(uint32_t)r;
}

uint64_t lysis_dyn_vk_queue_present_c(uint64_t *w) {
  uint64_t fn = vk_fn("vkQueuePresentKHR");
  if (!fn) return (uint64_t)(uint32_t)(int32_t)-3;
  lysis_gfx_metal_pump();
  int32_t r = ((int32_t (*)(uint64_t, uint64_t))(uintptr_t)fn)(w[7], w[6]);
  lysis_gfx_metal_pump();
  return (uint64_t)(uint32_t)r;
}

static int map_clock_id(int c) {
  switch (c) {
  case 0: return 0;   // CLOCK_REALTIME
  case 1: return 6;   // CLOCK_MONOTONIC -> macOS CLOCK_MONOTONIC
  case 2: return 12;  // CLOCK_PROCESS_CPUTIME_ID
  case 3: return 16;  // CLOCK_THREAD_CPUTIME_ID
  case 4: return 4;   // CLOCK_MONOTONIC_RAW
  default: return c;
  }
}

uint64_t lysis_dyn_clock_gettime_c(uint64_t *w) {
  int clk = (int)w[7];
  uint64_t ts = w[6];
  struct timespec t;
  int r = clock_gettime(map_clock_id(clk), &t);
  if (r == 0 && ts) {
    *(int64_t *)(uintptr_t)ts = (int64_t)t.tv_sec;
    *(int64_t *)(uintptr_t)(ts + 8) = (int64_t)t.tv_nsec;
  }
  return (uint64_t)(int64_t)r;
}

uint64_t lysis_dyn_clock_getres_c(uint64_t *w) {
  int clk = (int)w[7];
  uint64_t ts = w[6];
  struct timespec t;
  int r = clock_getres(map_clock_id(clk), &t);
  if (r == 0 && ts) {
    *(int64_t *)(uintptr_t)ts = (int64_t)t.tv_sec;
    *(int64_t *)(uintptr_t)(ts + 8) = (int64_t)t.tv_nsec;
  }
  return (uint64_t)(int64_t)r;
}

uint64_t lysis_dyn_gl_read_pixels_c(uint64_t *w) {
  int x = (int)w[7], y = (int)w[6], ww = (int)w[2], hh = (int)w[1];
  unsigned fmt = (unsigned)w[8], type = (unsigned)w[9];
  void *data = (void *)(uintptr_t)get_int_arg(w, 6);
  void *h = guest_lib_handle("libGL.so.1");
  if (!h) return 0;
  void (*fn)(int, int, int, int, unsigned, unsigned, void *) =
      (void (*)(int, int, int, int, unsigned, unsigned, void *))dlsym(h, "glReadPixels");
  if (fn) fn(x, y, ww, hh, fmt, type, data);
  return 0;
}

static uint64_t call_wide_vk(const char *name, uint64_t *w) {
  uint64_t fn = vk_fn(name);
  if (!fn) return 0;
  uint64_t a[12];
  for (int i = 0; i < 12; i++) a[i] = get_int_arg(w, i);
  typedef uint64_t (*F12)(uint64_t, uint64_t, uint64_t, uint64_t, uint64_t, uint64_t,
                          uint64_t, uint64_t, uint64_t, uint64_t, uint64_t, uint64_t);
  return ((F12)(uintptr_t)fn)(a[0], a[1], a[2], a[3], a[4], a[5], a[6], a[7], a[8], a[9], a[10], a[11]);
}

#define VK_WIDE_WRAP(idx) \
  static uint64_t lysis_dyn_vk_wide_##idx(uint64_t *w) { return call_wide_vk(g_vk_wide_names[idx], w); }
VK_WIDE_WRAP(0)
VK_WIDE_WRAP(1)
VK_WIDE_WRAP(2)
VK_WIDE_WRAP(3)
VK_WIDE_WRAP(4)

uint64_t lysis_dyn_helper(uint64_t code) {
  if (code >= SP_VK_WIDE_BASE && code < SP_VK_WIDE_BASE + VK_WIDE_N) {
    int i = (int)(code - SP_VK_WIDE_BASE);
    if (i == 0) return (uint64_t)(uintptr_t)lysis_dyn_vk_wide_0;
    if (i == 1) return (uint64_t)(uintptr_t)lysis_dyn_vk_wide_1;
    if (i == 2) return (uint64_t)(uintptr_t)lysis_dyn_vk_wide_2;
    if (i == 3) return (uint64_t)(uintptr_t)lysis_dyn_vk_wide_3;
    if (i == 4) return (uint64_t)(uintptr_t)lysis_dyn_vk_wide_4;
  }
  switch (code) {
  case SP_PRINTF: return (uint64_t)(uintptr_t)lysis_dyn_printf_c;
  case SP_FPRINTF: return (uint64_t)(uintptr_t)lysis_dyn_fprintf_c;
  case SP_SNPRINTF: return (uint64_t)(uintptr_t)lysis_dyn_snprintf_c;
  case SP_SPRINTF: return (uint64_t)(uintptr_t)lysis_dyn_sprintf_c;
  case SP_PTHREAD_CREATE: return (uint64_t)(uintptr_t)lysis_dyn_pthread_create_c;
  case SP_PTHREAD_JOIN: return (uint64_t)(uintptr_t)lysis_dyn_pthread_join_c;
  case SP_MUTEX_LOCK: return (uint64_t)(uintptr_t)lysis_dyn_mutex_lock_c;
  case SP_MUTEX_UNLOCK: return (uint64_t)(uintptr_t)lysis_dyn_mutex_unlock_c;
  case SP_MUTEX_TRYLOCK: return (uint64_t)(uintptr_t)lysis_dyn_mutex_trylock_c;
  case SP_PTHREAD_SELF: return (uint64_t)(uintptr_t)lysis_dyn_pthread_self_c;
  case SP_PTHREAD_EQUAL: return (uint64_t)(uintptr_t)lysis_dyn_pthread_equal_c;
  case SP_ERRNO_LOC: return (uint64_t)(uintptr_t)lysis_dyn_errno_loc_c;
  case SP_STACK_CHK_FAIL: return (uint64_t)(uintptr_t)lysis_dyn_stack_chk_fail_c;
  case SP_CXA_FINALIZE: return (uint64_t)(uintptr_t)lysis_dyn_zero_c;
  case SP_CXA_ATEXIT: return (uint64_t)(uintptr_t)lysis_dyn_zero_c;
  case SP_PRINTF_CHK: return (uint64_t)(uintptr_t)lysis_dyn_printf_chk_c;
  case SP_FPRINTF_CHK: return (uint64_t)(uintptr_t)lysis_dyn_fprintf_chk_c;
  case SP_SNPRINTF_CHK: return (uint64_t)(uintptr_t)lysis_dyn_snprintf_chk_c;
  case SP_SPRINTF_CHK: return (uint64_t)(uintptr_t)lysis_dyn_sprintf_chk_c;
  case SP_FFLUSH: return (uint64_t)(uintptr_t)lysis_dyn_fflush_c;
  case SP_FPUTS: return (uint64_t)(uintptr_t)lysis_dyn_fputs_c;
  case SP_FPUTC: return (uint64_t)(uintptr_t)lysis_dyn_fputc_c;
  case SP_FWRITE: return (uint64_t)(uintptr_t)lysis_dyn_fwrite_c;
  case SP_VK_CREATE_INSTANCE: return (uint64_t)(uintptr_t)lysis_dyn_vk_create_instance_c;
  case SP_VK_ENUM_INSTANCE_EXT: return (uint64_t)(uintptr_t)lysis_dyn_vk_enum_instance_ext_c;
  case SP_VK_CREATE_SURFACE: return (uint64_t)(uintptr_t)lysis_dyn_vk_create_surface_c;
  case SP_VK_PRESENT_SUPPORT: return (uint64_t)(uintptr_t)lysis_dyn_vk_present_support_c;
  case SP_VK_ACQUIRE_NEXT_IMAGE: return (uint64_t)(uintptr_t)lysis_dyn_vk_acquire_next_image_c;
  case SP_VK_QUEUE_PRESENT: return (uint64_t)(uintptr_t)lysis_dyn_vk_queue_present_c;
  case SP_CLOCK_GETTIME: return (uint64_t)(uintptr_t)lysis_dyn_clock_gettime_c;
  case SP_CLOCK_GETRES: return (uint64_t)(uintptr_t)lysis_dyn_clock_getres_c;
  case SP_GL_READ_PIXELS: return (uint64_t)(uintptr_t)lysis_dyn_gl_read_pixels_c;
  case SP_STDOUT: return 1;
  case SP_STDERR: return 2;
  case SP_STDIN: return 0;
  default: return 0;
  }
}

// Data symbols the guest expects in libc (glibc pshared/stdout objects). Returns the
// value to store into the guest's GOT/COPY cell.
uint64_t lysis_dyn_data_value(const char *name) {
  if (!name) return 0;
  if (!strcmp(name, "stdout")) return 1;
  if (!strcmp(name, "stderr")) return 2;
  if (!strcmp(name, "stdin")) return 0;
  if (!strcmp(name, "__libc_single_threaded")) return 0;
  return 0;
}

void lysis_dyn_warn(const char *name) {
  fprintf(stderr, "lysis: unresolved dynamic symbol: %s\n", name ? name : "(null)");
}

// Call a JIT-emitted AAPCS64 thunk (X0 = &Cpu.words[0]) directly from C.
uint64_t lysis_dyn_call(uint64_t fn, uint64_t *w, uint64_t len) {
  (void)len;
  if (!fn) return 0;
  return ((uint64_t (*)(uint64_t *))fn)(w);
}

// Raw guest-memory access for C-ABI @export roots (which cannot hold std.Unsafe).
uint64_t lysis_mem_read64(uint64_t p) { return *(volatile uint64_t *)(uintptr_t)p; }
void lysis_mem_write64(uint64_t p, uint64_t v) { *(volatile uint64_t *)(uintptr_t)p = v; }
uint64_t lysis_mem_read8(uint64_t p) { return *(volatile uint8_t *)(uintptr_t)p; }
void lysis_mem_write8(uint64_t p, uint64_t v) { *(volatile uint8_t *)(uintptr_t)p = (uint8_t)v; }

// Gate 2.1 test helpers: >6 integer arguments and a 16-byte pair return through the
// generic SysV -> AAPCS64 thunk.
long lysis_host_sum8(long a, long b, long c, long d, long e, long f, long g, long h) {
  return a + b * 2 + c * 3 + d * 4 + e * 5 + f * 6 + g * 7 + h * 8;
}

lysis_ldiv_t lysis_host_ldiv(long a, long b) {
  lysis_ldiv_t r;
  r.quot = a / b;
  r.rem = a % b;
  return r;
}
