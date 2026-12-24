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

static uint64_t g_ctx = 0;
uint64_t lysis_dyn_get_ctx(void) { return g_ctx; }
void lysis_dyn_set_ctx(uint64_t p) { g_ctx = p; }

uint64_t lysis_dyn_dlsym(const char *name) {
  if (!name) return 0;
  void *p = dlsym(RTLD_DEFAULT, name);
  if (!p) {
    void *h = dlopen(0, RTLD_NOW | RTLD_GLOBAL);
    if (h) p = dlsym(h, name);
  }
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
  SP_FWRITE = 31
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

uint64_t lysis_dyn_fprintf_c(uint64_t *w) {
  uint64_t stream = w[7];
  const char *fmt = (const char *)(uintptr_t)w[6];
  int n = fmt_core(w, 2, 0, fmt ? fmt : "(null)", g_fmtbuf, sizeof g_fmtbuf);
  size_t m = (size_t)n < sizeof g_fmtbuf ? (size_t)n : sizeof g_fmtbuf - 1;
  FILE *f = stream == 2 ? stderr : stdout;
  fwrite(g_fmtbuf, 1, m, f);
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

uint64_t lysis_dyn_helper(uint64_t code) {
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
