#if !defined(_WIN32)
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
#if defined(__linux__) && !defined(_GNU_SOURCE)
#define _GNU_SOURCE 1
#endif
#include <stdint.h>
#include <inttypes.h>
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
#include <ctype.h>
#include <wchar.h>
#include <stdarg.h>
#include <errno.h>
#include <math.h>
#include <sys/stat.h>
#include <dirent.h>
#include "arm64_baseline.h"
#ifdef __APPLE__
#include <mach/mach.h>
#include <mach/mach_host.h>
#include <sys/sysctl.h>
#endif
#ifdef __linux__
#include <sys/random.h>
#endif

static int dyn_trace_on(void);
static long host_page_bytes(void);


static uint64_t g_ctx = 0;
uint64_t lysis_dyn_get_ctx(void) { return g_ctx; }
void lysis_dyn_set_ctx(uint64_t p) { g_ctx = p; }
int lysis_dyn_dump_enabled(void) { static int v = -1; if (v < 0) v = getenv("LYSIS_DUMP_BLOCKS") ? 1 : 0; return v; }

// -- Gate 3.1: guest DT_NEEDED soname -> host dylib mapping -------------------------
// Linux graphics binaries declare libSDL2-2.0.so.0 / libGL.so.1 / libvulkan.so.1 in
// DT_NEEDED. The host equivalents are the user-level SDL2 dylib, the OpenGL framework
// (dyld shared cache) and MoltenVK. Imports are still resolved by symbol name through
// dlsym; this table only decides which host images are dlopen'ed.
typedef struct {
  const char *soname;
  const char *paths[4];
} GuestLib;

#ifdef __APPLE__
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
#elif defined(__linux__)
static const GuestLib g_guest_libs[] = {
  {"libSDL2-2.0.so.0", {"libSDL2-2.0.so.0", "libSDL2.so", 0, 0}},
  {"libSDL2.so", {"libSDL2.so", "libSDL2-2.0.so.0", 0, 0}},
  {"libSDL2_image-2.0.so.0", {"libSDL2_image-2.0.so.0", "libSDL2_image.so", 0, 0}},
  {"libSDL2_ttf-2.0.so.0", {"libSDL2_ttf-2.0.so.0", "libSDL2_ttf.so", 0, 0}},
  {"libGL.so.1", {"libGL.so.1", "libGLX.so.0", 0, 0}},
  {"libGLX.so.0", {"libGLX.so.0", "libGL.so.1", 0, 0}},
  {"libOpenGL.so.0", {"libOpenGL.so.0", "libGL.so.1", 0, 0}},
  {"libEGL.so.1", {"libEGL.so.1", 0, 0, 0}},
  {"libGLESv2.so.2", {"libGLESv2.so.2", 0, 0, 0}},
  {"libvulkan.so.1", {"libvulkan.so.1", 0, 0, 0}},
};
#else
static const GuestLib g_guest_libs[] = { {0, {0,0,0,0}} };
#endif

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
#elif defined(__linux__)
  FILE *f = fopen("/proc/self/statm", "r");
  if (f) {
    unsigned long size = 0, resident = 0;
    int n = fscanf(f, "%lu %lu", &size, &resident);
    fclose(f);
    if (n == 2) return (uint64_t)resident * (uint64_t)(host_page_bytes() / 1024);
  }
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


// -- glibc compatibility shims for real Linux binaries -------------------------
static FILE *guest_stream(uint64_t s);
static unsigned char g_fake_stdout[256];
static unsigned char g_fake_stderr[256];
static unsigned char g_fake_stdin[256];
static const unsigned short *g_ctype_b_ptr;
static const int *g_ctype_upper_ptr;
static const int *g_ctype_lower_ptr;
static unsigned short g_ctype_b[384];
static int g_ctype_upper[384];
static int g_ctype_lower[384];
static int g_ctype_ready;

static void ctype_init(void) {
  if (g_ctype_ready) return;
  for (int i = 0; i < 384; i++) {
    int c = i - 128;
    unsigned short f = 0;
    int uc = (c >= 0 && c < 256) ? c : 0;
    if (c >= 0 && c < 256) {
      if (isupper(uc)) f |= 0x0100;
      if (islower(uc)) f |= 0x0200;
      if (isalpha(uc)) f |= 0x0400;
      if (isdigit(uc)) f |= 0x0800;
      if (isxdigit(uc)) f |= 0x1000;
      if (isspace(uc)) f |= 0x2000;
      if (isprint(uc)) f |= 0x4000;
      if (isgraph(uc)) f |= 0x8000;
      if (uc == ' ' || uc == '\t') f |= 0x0001;
      if (iscntrl(uc)) f |= 0x0002;
      if (ispunct(uc)) f |= 0x0004;
      if (isalnum(uc)) f |= 0x0008;
    }
    g_ctype_b[i] = f;
    g_ctype_upper[i] = (c >= 0 && c < 256) ? toupper(uc) : c;
    g_ctype_lower[i] = (c >= 0 && c < 256) ? tolower(uc) : c;
  }
  g_ctype_b_ptr = g_ctype_b + 128;
  g_ctype_upper_ptr = g_ctype_upper + 128;
  g_ctype_lower_ptr = g_ctype_lower + 128;
  g_ctype_ready = 1;
}
#ifdef __APPLE__
const unsigned short **__ctype_b_loc(void) { ctype_init(); return &g_ctype_b_ptr; }
const int **__ctype_toupper_loc(void) { ctype_init(); return &g_ctype_upper_ptr; }
const int **__ctype_tolower_loc(void) { ctype_init(); return &g_ctype_lower_ptr; }
size_t __ctype_get_mb_cur_max(void) { return 1; }
int __fpending(FILE *f) { (void)f; return 0; }
int __freading(FILE *f) { (void)f; return 0; }
int fputs_unlocked(const char *s, FILE *f) { FILE *g = guest_stream((uint64_t)(uintptr_t)f); return g ? fputs(s, g) : 0; }
int fputc_unlocked(int c, FILE *f) { FILE *g = guest_stream((uint64_t)(uintptr_t)f); return g ? fputc(c, g) : c; }
char *fgets_unlocked(char *s, int n, FILE *f) { FILE *g = guest_stream((uint64_t)(uintptr_t)f); return g ? fgets(s, n, g) : NULL; }
int __overflow(FILE *f, int c) { FILE *g = guest_stream((uint64_t)(uintptr_t)f); return g ? fputc(c, g) : EOF; }
int __underflow(FILE *f) { (void)f; return EOF; }
char *textdomain(const char *d) { return (char *)(d ? d : "messages"); }
char *bindtextdomain(const char *d, const char *dir) { (void)d; return (char *)(dir ? dir : "/usr/share/locale"); }
char *dcgettext(const char *d, const char *msg, int cat) { (void)d; (void)cat; return (char *)msg; }
char *dgettext(const char *d, const char *msg) { (void)d; return (char *)msg; }
char *gettext(const char *msg) { return (char *)msg; }
int __isoc23_strtol(const char *s, char **e, int b) { return (int)strtol(s, e, b); }
long __isoc23_strtoul(const char *s, char **e, int b) { return (long)strtoul(s, e, b); }
long long __isoc23_strtoll(const char *s, char **e, int b) { return strtoll(s, e, b); }
unsigned long long __isoc23_strtoull(const char *s, char **e, int b) { return strtoull(s, e, b); }
uintmax_t __isoc23_strtoumax(const char *s, char **e, int b) { return strtoumax(s, e, b); }
intmax_t __isoc23_strtoimax(const char *s, char **e, int b) { return strtoimax(s, e, b); }
void *__mempcpy_chk(void *d, const void *s, size_t n, size_t dl) { (void)dl; return (char *)memcpy(d, s, n) + n; }
void *rawmemchr(const void *s, int c) { const unsigned char *p = (const unsigned char *)s; while (*p != (unsigned char)c) p++; return (void *)p; }
size_t __mbstowcs_chk(wchar_t *d, const char *s, size_t n, size_t dl) { (void)dl; size_t i = 0; if (!d) return strlen(s); while (i < n && s[i]) { d[i] = (wchar_t)(unsigned char)s[i]; i++; } return i; }
int mbrtoc32(uint32_t *p, const char *s, size_t n, mbstate_t *ps) {
  (void)ps;
  if (!s) return 0;
  if (n == 0) return (size_t)-2;
  if (p) *p = (uint32_t)(unsigned char)*s;
  return *s ? 1 : 0;
}
size_t mbrtowc(wchar_t *p, const char *s, size_t n, mbstate_t *ps) {
  (void)ps;
  if (!s) return 0;
  if (n == 0) return (size_t)-2;
  if (p) *p = (wchar_t)(unsigned char)*s;
  return *s ? 1 : 0;
}
void __assert_fail(const char *msg, const char *file, unsigned line, const char *fn) {
  fprintf(stderr, "assertion failed: %s (%s:%u in %s)\n", msg ? msg : "", file ? file : "", line, fn ? fn : "");
  abort();
}
void error(int status, int errnum, const char *fmt, ...) {
  va_list ap;
  va_start(ap, fmt);
  vfprintf(stderr, fmt, ap);
  va_end(ap);
  if (errnum) fprintf(stderr, ": %s", strerror(errnum));
  fputc('\n', stderr);
  fflush(stderr);
  if (status) _exit(status);
}

int __fpurge(FILE *f) { FILE *g = guest_stream((uint64_t)(uintptr_t)f); if (g) fflush(g); return 0; }
int posix_fadvise(int fd, long off, long len, int adv) { (void)fd; (void)off; (void)len; (void)adv; return 0; }
char *dcngettext(const char *d, const char *m1, const char *m2, unsigned long n, int cat) { (void)d;(void)m2;(void)n;(void)cat; return (char *)m1; }
ssize_t getrandom(void *buf, size_t len, unsigned flags) {
  (void)flags;
#ifdef __APPLE__
  arc4random_buf(buf, len);
  return (ssize_t)len;
#else
  return getentropy(buf, len) == 0 ? (ssize_t)len : -1;
#endif
}
int euidaccess(const char *p, int m) { return access(p, m); }
int inotify_init(void) { errno = ENOSYS; return -1; }
int inotify_init1(int f) { (void)f; errno = ENOSYS; return -1; }
int inotify_add_watch(int fd, const char *p, uint32_t m) { (void)fd;(void)p;(void)m; errno = ENOSYS; return -1; }
int inotify_rm_watch(int fd, int w) { (void)fd;(void)w; errno = ENOSYS; return -1; }
ssize_t copy_file_range(int a, long *b, int c, long *d, size_t e, unsigned f) { (void)a;(void)b;(void)c;(void)d;(void)e;(void)f; errno = ENOSYS; return -1; }
int getcon(char **con) { if (con) *con = NULL; return -1; }
int is_selinux_enabled(void) { return 0; }
int is_selinux_mls_enabled(void) { return 0; }
int __libc_current_sigrtmin(void) { return 34; }
int __libc_current_sigrtmax(void) { return 64; }
int __uflow(FILE *f) { FILE *g = guest_stream((uint64_t)(uintptr_t)f); return g ? getc(g) : EOF; }
int strverscmp(const char *a, const char *b) { return strcmp(a, b); }
int endmntent(FILE *f) { (void)f; return 1; }
char *canonicalize_file_name(const char *p) { char *r = realpath(p, NULL); return r; }
ssize_t __getdelim(char **line, size_t *cap, int delim, FILE *f) {
  FILE *g = guest_stream((uint64_t)(uintptr_t)f);
  if (!g) return -1;
  return getdelim(line, cap, delim, g);
}

#ifdef __APPLE__
size_t fread_unlocked(void *p, size_t sz, size_t n, FILE *f) { FILE *g = guest_stream((uint64_t)(uintptr_t)f); return g ? fread(p, sz, n, g) : 0; }
size_t __fread_unlocked_chk(void *p, size_t plen, size_t sz, size_t n, FILE *f) { (void)plen; return fread_unlocked(p, sz, n, f); }
#endif
void __explicit_bzero_chk(void *p, size_t n, size_t dl) { (void)dl; if (p) memset(p, 0, n); }
void explicit_bzero(void *p, size_t n) { if (p) memset(p, 0, n); }
#endif

static void put_uts(char *base, int off, const char *v) { strncpy(base + off, v, 64); base[off + 64] = 0; }
int lysis_uname(void *buf) {
  char *b = (char *)buf;
  if (!b) return -1;
  memset(b, 0, 390);
  put_uts(b, 0, "Linux"); put_uts(b, 65, "lysis"); put_uts(b, 130, "6.6.0-lysis");
  put_uts(b, 195, "#1 SMP lysis"); put_uts(b, 260, "x86_64"); put_uts(b, 325, "(none)");
  return 0;
}


#include <sys/stat.h>
static void put_linux_stat(void *dst, const struct stat *st) {
  unsigned char *d = (unsigned char *)dst;
  memset(d, 0, 144);
  *(uint64_t *)(d + 0) = (uint64_t)st->st_dev;
  *(uint64_t *)(d + 8) = (uint64_t)st->st_ino;
  *(uint64_t *)(d + 16) = (uint64_t)st->st_nlink;
  *(uint32_t *)(d + 24) = (uint32_t)st->st_mode;
  *(uint32_t *)(d + 28) = (uint32_t)st->st_uid;
  *(uint32_t *)(d + 32) = (uint32_t)st->st_gid;
  *(uint64_t *)(d + 40) = (uint64_t)st->st_rdev;
  *(uint64_t *)(d + 48) = (uint64_t)st->st_size;
  *(uint64_t *)(d + 56) = (uint64_t)st->st_blksize;
  *(uint64_t *)(d + 64) = (uint64_t)st->st_blocks;
  *(uint64_t *)(d + 72) = (uint64_t)st->st_atime;
  *(uint64_t *)(d + 88) = (uint64_t)st->st_mtime;
  *(uint64_t *)(d + 104) = (uint64_t)st->st_ctime;
}
int lysis_fstat(int fd, void *buf) { struct stat st; if (fstat(fd, &st)) return -1; put_linux_stat(buf, &st); return 0; }
int lysis_stat(const char *p, void *buf) { struct stat st; if (stat(p, &st)) return -1; put_linux_stat(buf, &st); return 0; }
int lysis_lstat(const char *p, void *buf) { struct stat st; if (lstat(p, &st)) return -1; put_linux_stat(buf, &st); return 0; }
int lysis_fstatat(int dirfd, const char *p, void *buf, int flags) { struct stat st; if (fstatat(dirfd, p, &st, flags)) return -1; put_linux_stat(buf, &st); return 0; }

#ifdef __APPLE__
void *mempcpy(void *d, const void *s, size_t n) { return (char *)memcpy(d, s, n) + n; }
#endif
char *lysis_stpcpy(char *d, const char *s) { size_t n = strlen(s); memcpy(d, s, n + 1); return d + n; }
size_t lysis_strnlen(const char *s, size_t n) { size_t i = 0; while (i < n && s[i]) i++; return i; }


#ifdef __APPLE__
size_t __fread_chk(void *p, size_t plen, size_t sz, size_t n, FILE *f) { (void)plen; FILE *g = guest_stream((uint64_t)(uintptr_t)f); return g ? fread(p, sz, n, g) : 0; }
#endif
size_t lysis_fread(void *p, size_t sz, size_t n, FILE *f) { FILE *g = guest_stream((uint64_t)(uintptr_t)f); return g ? fread(p, sz, n, g) : 0; }
char *lysis_fgets(char *s, int n, FILE *f) { FILE *g = guest_stream((uint64_t)(uintptr_t)f); return g ? fgets(s, n, g) : NULL; }
int lysis_fgetc(FILE *f) { FILE *g = guest_stream((uint64_t)(uintptr_t)f); return g ? fgetc(g) : EOF; }
int lysis_getc(FILE *f) { FILE *g = guest_stream((uint64_t)(uintptr_t)f); return g ? getc(g) : EOF; }
int lysis_ungetc(int c, FILE *f) { FILE *g = guest_stream((uint64_t)(uintptr_t)f); return g ? ungetc(c, g) : EOF; }
int lysis_fclose(FILE *f) { FILE *g = guest_stream((uint64_t)(uintptr_t)f); return g ? fclose(g) : 0; }
int lysis_feof(FILE *f) { FILE *g = guest_stream((uint64_t)(uintptr_t)f); return g ? feof(g) : 0; }
int lysis_ferror(FILE *f) { FILE *g = guest_stream((uint64_t)(uintptr_t)f); return g ? ferror(g) : 0; }
int lysis_fileno(FILE *f) { FILE *g = guest_stream((uint64_t)(uintptr_t)f); return g ? fileno(g) : -1; }
int lysis_fseek(FILE *f, long off, int w) { FILE *g = guest_stream((uint64_t)(uintptr_t)f); return g ? fseek(g, off, w) : -1; }
long lysis_ftell(FILE *f) { FILE *g = guest_stream((uint64_t)(uintptr_t)f); return g ? ftell(g) : -1; }
#ifdef __APPLE__
char *secure_getenv(const char *n) { return getenv(n); }
#endif
static int g_h_errno;
#ifdef __APPLE__
int *__h_errno_location(void) { return &g_h_errno; }
#endif
static int g_resyntax;

static int is_fake_stream(FILE *f) { uint64_t v = (uint64_t)(uintptr_t)f; return v == (uint64_t)(uintptr_t)g_fake_stdout || v == (uint64_t)(uintptr_t)g_fake_stderr || v == (uint64_t)(uintptr_t)g_fake_stdin; }
int lysis_setvbuf(FILE *f, char *buf, int mode, size_t size) { if (is_fake_stream(f)) return 0; FILE *g = guest_stream((uint64_t)(uintptr_t)f); return g ? setvbuf(g, buf, mode, size) : 0; }
void lysis_setbuf(FILE *f, char *buf) { if (is_fake_stream(f)) return; FILE *g = guest_stream((uint64_t)(uintptr_t)f); if (g) setbuf(g, buf); }
void lysis_setlinebuf(FILE *f) { if (is_fake_stream(f)) return; FILE *g = guest_stream((uint64_t)(uintptr_t)f); if (g) setlinebuf(g); }

static __thread int t_errno;

static int host_cpu_count(void) {
  long n = sysconf(_SC_NPROCESSORS_ONLN);
  if (n < 1) n = 1;
  if (n > 1024) n = 1024;
  return (int)n;
}

static long host_page_bytes(void) {
  long p = sysconf(_SC_PAGESIZE);
  return p > 0 ? p : 4096;
}

static long host_phys_pages(void) {
  long p = sysconf(_SC_PHYS_PAGES);
  return p > 0 ? p : 0;
}

static long host_avphys_pages(void) {
#if defined(__APPLE__)
  vm_statistics64_data_t vm;
  mach_msg_type_number_t count = HOST_VM_INFO64_COUNT;
  if (host_statistics64(mach_host_self(), HOST_VM_INFO64, (host_info64_t)&vm, &count) == KERN_SUCCESS)
    return (long)(vm.free_count + vm.inactive_count + vm.speculative_count);
#elif defined(__linux__)
  FILE *f = fopen("/proc/meminfo", "r");
  if (f) {
    char line[256];
    unsigned long kb = 0;
    while (fgets(line, sizeof line, f)) {
      if (strncmp(line, "MemAvailable:", 13) == 0) {
        if (sscanf(line + 13, "%lu", &kb) == 1 && kb > 0) {
          fclose(f);
          long page = host_page_bytes();
          return (long)((kb * 1024ul) / (unsigned long)(page > 0 ? page : 4096));
        }
      }
    }
    fclose(f);
  }
#endif
  return host_phys_pages();
}

static long sysctl_hw_long(const char *name) {
#if defined(__APPLE__)
  long v = 0;
  size_t sz = sizeof v;
  if (sysctlbyname(name, &v, &sz, NULL, 0) != 0) return -1;
  return v;
#else
  (void)name;
  return -1;
#endif
}

// Linux _SC_* -> macOS _SC_* (glibc bits/confname.h vs macOS unistd.h).
long lysis_sysconf(int name) {
#if !defined(__APPLE__)
  const long guest_page = 4096;
  long host_page = host_page_bytes();
  if (name == 30) return guest_page; // _SC_PAGESIZE
  if (name == 85) return host_phys_pages() * (host_page / guest_page); // _SC_PHYS_PAGES
  if (name == 86) return host_avphys_pages() * (host_page / guest_page); // _SC_AVPHYS_PAGES
  return sysconf(name);
#else
  long host_page = host_page_bytes();
  const long guest_page = 4096;
  switch (name) {
    case 30: return guest_page; // _SC_PAGESIZE / _SC_PAGE_SIZE: guest ABI is 4096 (AT_PAGESZ)
    case 85: return host_phys_pages() * (host_page / guest_page); // _SC_PHYS_PAGES
    case 86: return host_avphys_pages() * (host_page / guest_page); // _SC_AVPHYS_PAGES
    case 101: return 8; // _SC_CHAR_BIT
    case 102: return 127; // _SC_CHAR_MAX
    case 103: return -128; // _SC_CHAR_MIN
    case 104: return 2147483647L; // _SC_INT_MAX
    case 105: return (-2147483647L - 1); // _SC_INT_MIN
    case 106: return 64; // _SC_LONG_BIT
    case 107: return 64; // _SC_WORD_BIT
    case 108: return 16; // _SC_MB_LEN_MAX
    case 109: return 128; // _SC_NZERO
    case 110: return 9223372036854775807L; // _SC_SSIZE_MAX
    case 111: return 127; // _SC_SCHAR_MAX
    case 112: return -128; // _SC_SCHAR_MIN
    case 113: return 32767; // _SC_SHRT_MAX
    case 114: return -32768; // _SC_SHRT_MIN
    case 115: return 255; // _SC_UCHAR_MAX
    case 116: return 4294967295L; // _SC_UINT_MAX
    case 117: return -1L; // _SC_ULONG_MAX
    case 118: return 65535; // _SC_USHRT_MAX
    case 119: return 4096; // _SC_NL_ARGMAX
    case 120: return 2048; // _SC_NL_LANGMAX
    case 121: return 8192; // _SC_NL_MSGMAX
    case 122: return 131072; // _SC_NL_NMAX
    case 123: return 2048; // _SC_NL_SETMAX
    case 124: return 8192; // _SC_NL_TEXTMAX
    case 185: return sysctl_hw_long("hw.l1icachesize"); // _SC_LEVEL1_ICACHE_SIZE
    case 187: return sysctl_hw_long("hw.cachelinesize"); // _SC_LEVEL1_ICACHE_LINESIZE
    case 188: return sysctl_hw_long("hw.l1dcachesize"); // _SC_LEVEL1_DCACHE_SIZE
    case 190: return sysctl_hw_long("hw.cachelinesize"); // _SC_LEVEL1_DCACHE_LINESIZE
    case 191: return sysctl_hw_long("hw.l2cachesize"); // _SC_LEVEL2_CACHE_SIZE
    case 193: return sysctl_hw_long("hw.cachelinesize"); // _SC_LEVEL2_CACHE_LINESIZE
    case 194: return sysctl_hw_long("hw.l3cachesize"); // _SC_LEVEL3_CACHE_SIZE
    case 196: return sysctl_hw_long("hw.cachelinesize"); // _SC_LEVEL3_CACHE_LINESIZE
    case 213: return 2048; // _SC_MINSIGSTKSZ
    case 214: return 8192; // _SC_SIGSTKSZ
    default: break;
  }
  int mac = -1;
  switch (name) {
    case 0: mac = 1; break; // _SC_ARG_MAX
    case 1: mac = 2; break; // _SC_CHILD_MAX
    case 2: mac = 3; break; // _SC_CLK_TCK
    case 3: mac = 4; break; // _SC_NGROUPS_MAX
    case 4: mac = 5; break; // _SC_OPEN_MAX
    case 5: mac = 26; break; // _SC_STREAM_MAX
    case 6: mac = 27; break; // _SC_TZNAME_MAX
    case 7: mac = 6; break; // _SC_JOB_CONTROL
    case 8: mac = 7; break; // _SC_SAVED_IDS
    case 9: mac = 36; break; // _SC_REALTIME_SIGNALS
    case 10: mac = 35; break; // _SC_PRIORITY_SCHEDULING
    case 11: mac = 41; break; // _SC_TIMERS
    case 12: mac = 28; break; // _SC_ASYNCHRONOUS_IO
    case 13: mac = 34; break; // _SC_PRIORITIZED_IO
    case 14: mac = 40; break; // _SC_SYNCHRONIZED_IO
    case 15: mac = 38; break; // _SC_FSYNC
    case 16: mac = 47; break; // _SC_MAPPED_FILES
    case 17: mac = 30; break; // _SC_MEMLOCK
    case 18: mac = 31; break; // _SC_MEMLOCK_RANGE
    case 19: mac = 32; break; // _SC_MEMORY_PROTECTION
    case 20: mac = 33; break; // _SC_MESSAGE_PASSING
    case 21: mac = 37; break; // _SC_SEMAPHORES
    case 22: mac = 39; break; // _SC_SHARED_MEMORY_OBJECTS
    case 23: mac = 42; break; // _SC_AIO_LISTIO_MAX
    case 24: mac = 43; break; // _SC_AIO_MAX
    case 25: mac = 44; break; // _SC_AIO_PRIO_DELTA_MAX
    case 26: mac = 45; break; // _SC_DELAYTIMER_MAX
    case 27: mac = 46; break; // _SC_MQ_OPEN_MAX
    case 28: mac = 75; break; // _SC_MQ_PRIO_MAX
    case 29: mac = 8; break; // _SC_VERSION
    case 31: mac = 48; break; // _SC_RTSIG_MAX
    case 32: mac = 49; break; // _SC_SEM_NSEMS_MAX
    case 33: mac = 50; break; // _SC_SEM_VALUE_MAX
    case 34: mac = 51; break; // _SC_SIGQUEUE_MAX
    case 35: mac = 52; break; // _SC_TIMER_MAX
    case 36: mac = 9; break; // _SC_BC_BASE_MAX
    case 37: mac = 10; break; // _SC_BC_DIM_MAX
    case 38: mac = 11; break; // _SC_BC_SCALE_MAX
    case 39: mac = 12; break; // _SC_BC_STRING_MAX
    case 40: mac = 13; break; // _SC_COLL_WEIGHTS_MAX
    case 42: mac = 14; break; // _SC_EXPR_NEST_MAX
    case 43: mac = 15; break; // _SC_LINE_MAX
    case 44: mac = 16; break; // _SC_RE_DUP_MAX
    case 46: mac = 17; break; // _SC_2_VERSION
    case 47: mac = 18; break; // _SC_2_C_BIND
    case 48: mac = 19; break; // _SC_2_C_DEV
    case 49: mac = 21; break; // _SC_2_FORT_DEV
    case 50: mac = 22; break; // _SC_2_FORT_RUN
    case 51: mac = 24; break; // _SC_2_SW_DEV
    case 52: mac = 23; break; // _SC_2_LOCALEDEF
    case 60: mac = 56; break; // _SC_UIO_MAXIOV
    case 67: mac = 96; break; // _SC_THREADS
    case 68: mac = 91; break; // _SC_THREAD_SAFE_FUNCTIONS
    case 69: mac = 70; break; // _SC_GETGR_R_SIZE_MAX
    case 70: mac = 71; break; // _SC_GETPW_R_SIZE_MAX
    case 71: mac = 73; break; // _SC_LOGIN_NAME_MAX
    case 72: mac = 101; break; // _SC_TTY_NAME_MAX
    case 73: mac = 85; break; // _SC_THREAD_DESTRUCTOR_ITERATIONS
    case 74: mac = 86; break; // _SC_THREAD_KEYS_MAX
    case 75: mac = 93; break; // _SC_THREAD_STACK_MIN
    case 76: mac = 94; break; // _SC_THREAD_THREADS_MAX
    case 77: mac = 82; break; // _SC_THREAD_ATTR_STACKADDR
    case 78: mac = 83; break; // _SC_THREAD_ATTR_STACKSIZE
    case 79: mac = 89; break; // _SC_THREAD_PRIORITY_SCHEDULING
    case 80: mac = 87; break; // _SC_THREAD_PRIO_INHERIT
    case 81: mac = 88; break; // _SC_THREAD_PRIO_PROTECT
    case 82: mac = 90; break; // _SC_THREAD_PROCESS_SHARED
    case 83: mac = 57; break; // _SC_NPROCESSORS_CONF
    case 84: mac = 58; break; // _SC_NPROCESSORS_ONLN
    case 87: mac = 107; break; // _SC_ATEXIT_MAX
    case 88: mac = 131; break; // _SC_PASS_MAX
    case 89: mac = 116; break; // _SC_XOPEN_VERSION
    case 90: mac = 121; break; // _SC_XOPEN_XCU_VERSION
    case 91: mac = 115; break; // _SC_XOPEN_UNIX
    case 92: mac = 108; break; // _SC_XOPEN_CRYPT
    case 93: mac = 109; break; // _SC_XOPEN_ENH_I18N
    case 94: mac = 113; break; // _SC_XOPEN_SHM
    case 95: mac = 20; break; // _SC_2_CHAR_TERM
    case 97: mac = 25; break; // _SC_2_UPE
    case 125: mac = 122; break; // _SC_XBS5_ILP32_OFF32
    case 126: mac = 123; break; // _SC_XBS5_ILP32_OFFBIG
    case 127: mac = 124; break; // _SC_XBS5_LP64_OFF64
    case 128: mac = 125; break; // _SC_XBS5_LPBIG_OFFBIG
    case 129: mac = 110; break; // _SC_XOPEN_LEGACY
    case 130: mac = 111; break; // _SC_XOPEN_REALTIME
    case 131: mac = 112; break; // _SC_XOPEN_REALTIME_THREADS
    case 132: mac = 65; break; // _SC_ADVISORY_INFO
    case 133: mac = 66; break; // _SC_BARRIERS
    case 137: mac = 67; break; // _SC_CLOCK_SELECTION
    case 138: mac = 68; break; // _SC_CPUTIME
    case 139: mac = 84; break; // _SC_THREAD_CPUTIME
    case 147: mac = 69; break; // _SC_FILE_LOCKING
    case 149: mac = 74; break; // _SC_MONOTONIC_CLOCK
    case 153: mac = 76; break; // _SC_READER_WRITER_LOCKS
    case 154: mac = 80; break; // _SC_SPIN_LOCKS
    case 155: mac = 77; break; // _SC_REGEXP
    case 157: mac = 78; break; // _SC_SHELL
    case 159: mac = 79; break; // _SC_SPAWN
    case 160: mac = 81; break; // _SC_SPORADIC_SERVER
    case 161: mac = 92; break; // _SC_THREAD_SPORADIC_SERVER
    case 164: mac = 95; break; // _SC_TIMEOUTS
    case 165: mac = 102; break; // _SC_TYPED_MEMORY_OBJECTS
    case 168: mac = 59; break; // _SC_2_PBS
    case 169: mac = 60; break; // _SC_2_PBS_ACCOUNTING
    case 170: mac = 62; break; // _SC_2_PBS_LOCATE
    case 171: mac = 63; break; // _SC_2_PBS_MESSAGE
    case 172: mac = 64; break; // _SC_2_PBS_TRACK
    case 173: mac = 120; break; // _SC_SYMLOOP_MAX
    case 175: mac = 61; break; // _SC_2_PBS_CHECKPOINT
    case 176: mac = 103; break; // _SC_V6_ILP32_OFF32
    case 177: mac = 104; break; // _SC_V6_ILP32_OFFBIG
    case 178: mac = 105; break; // _SC_V6_LP64_OFF64
    case 179: mac = 106; break; // _SC_V6_LPBIG_OFFBIG
    case 180: mac = 72; break; // _SC_HOST_NAME_MAX
    case 181: mac = 97; break; // _SC_TRACE
    case 182: mac = 98; break; // _SC_TRACE_EVENT_FILTER
    case 183: mac = 99; break; // _SC_TRACE_INHERIT
    case 184: mac = 100; break; // _SC_TRACE_LOG
    case 235: mac = 118; break; // _SC_IPV6
    case 236: mac = 119; break; // _SC_RAW_SOCKETS
    case 241: mac = 126; break; // _SC_SS_REPL_MAX
    case 242: mac = 127; break; // _SC_TRACE_EVENT_NAME_MAX
    case 243: mac = 128; break; // _SC_TRACE_NAME_MAX
    case 244: mac = 129; break; // _SC_TRACE_SYS_MAX
    case 245: mac = 130; break; // _SC_TRACE_USER_EVENT_MAX
    case 246: mac = 114; break; // _SC_XOPEN_STREAMS
    default: break;
  }
  if (mac < 0) { errno = EINVAL; t_errno = EINVAL; return -1; }
  long r = sysconf(mac);
  if (r == -1) t_errno = errno;
  return r;
#endif
}

int lysis_getpagesize(void) { return 4096; }

static int rlimit_linux_to_mac(int r) {
#if !defined(__APPLE__)
  return r;
#else
  switch (r) {
    case 0: return 0; // CPU
    case 1: return 1; // FSIZE
    case 2: return 2; // DATA
    case 3: return 3; // STACK
    case 4: return 4; // CORE
    case 5: return 5; // RSS -> AS/RSS
    case 6: return 7; // NPROC
    case 7: return 8; // NOFILE
    case 8: return 6; // MEMLOCK
    case 9: return 5; // AS
    default: return -1;
  }
#endif
}

#define LINUX_RLIM_INFINITY (~(uint64_t)0)
#define MAC_RLIM_INFINITY (((uint64_t)1 << 63) - 1)
static uint64_t rlim_to_linux(uint64_t v) { return v == MAC_RLIM_INFINITY ? LINUX_RLIM_INFINITY : v; }
static uint64_t rlim_to_mac(uint64_t v) { return v == LINUX_RLIM_INFINITY ? MAC_RLIM_INFINITY : v; }

int lysis_getrlimit(int resource, void *rl) {
  int mr = rlimit_linux_to_mac(resource);
  if (mr < 0) { errno = EINVAL; t_errno = EINVAL; return -1; }
  struct rlimit h;
  if (getrlimit(mr, &h) != 0) { t_errno = errno; return -1; }
  uint64_t *out = (uint64_t *)rl;
#if defined(__APPLE__)
  out[0] = rlim_to_linux((uint64_t)h.rlim_cur);
  out[1] = rlim_to_linux((uint64_t)h.rlim_max);
#else
  out[0] = (uint64_t)h.rlim_cur;
  out[1] = (uint64_t)h.rlim_max;
#endif
  return 0;
}

int lysis_setrlimit(int resource, const void *rl) {
  int mr = rlimit_linux_to_mac(resource);
  if (mr < 0) { errno = EINVAL; t_errno = EINVAL; return -1; }
  const uint64_t *in = (const uint64_t *)rl;
  struct rlimit h;
#if defined(__APPLE__)
  h.rlim_cur = (rlim_t)rlim_to_mac(in[0]);
  h.rlim_max = (rlim_t)rlim_to_mac(in[1]);
#else
  h.rlim_cur = (rlim_t)in[0];
  h.rlim_max = (rlim_t)in[1];
#endif
  if (setrlimit(mr, &h) != 0) { t_errno = errno; return -1; }
  return 0;
}

int lysis_prlimit(int pid, int resource, const void *new_limit, void *old_limit) {
  if (pid != 0) { errno = EPERM; t_errno = EPERM; return -1; }
  if (old_limit && lysis_getrlimit(resource, old_limit) != 0) return -1;
  if (new_limit && lysis_setrlimit(resource, new_limit) != 0) return -1;
  return 0;
}

static char g_prctl_name[16] = "lysis";
static int g_prctl_no_new_privs = 0;
static int g_prctl_thp_disable = 0;
static int g_prctl_child_subreaper = 0;
static unsigned long g_prctl_timerslack = 50000;

int lysis_prctl(int option, unsigned long a2, unsigned long a3, unsigned long a4, unsigned long a5) {
  (void)a3; (void)a4; (void)a5;
  switch (option) {
    case 1: return 0; // PR_SET_PDEATHSIG
    case 2: if (a2) *(int *)(uintptr_t)a2 = 0; return 0; // PR_GET_PDEATHSIG
    case 3: return 1; // PR_GET_DUMPABLE
    case 4: return 0; // PR_SET_DUMPABLE
    case 7: return 0; // PR_GET_KEEPCAPS
    case 8: return 0; // PR_SET_KEEPCAPS
    case 13: return 0; // PR_GET_TIMING
    case 14: return 0; // PR_SET_TIMING
    case 15: { // PR_SET_NAME
      if (a2) {
        const char *src = (const char *)(uintptr_t)a2;
        size_t i = 0;
        for (; i < 15 && src[i]; i++) g_prctl_name[i] = src[i];
        g_prctl_name[i] = 0;
      }
      return 0;
    }
    case 16: { // PR_GET_NAME
      if (a2) {
        char *dst = (char *)(uintptr_t)a2;
        size_t i = 0;
        for (; i < 15 && g_prctl_name[i]; i++) dst[i] = g_prctl_name[i];
        dst[i] = 0;
      }
      return 0;
    }
    case 19: return 1; // PR_GET_ENDIAN -> PR_ENDIAN_LITTLE
    case 20: return 0; // PR_SET_ENDIAN
    case 21: return 0; // PR_GET_SECCOMP (disabled)
    case 22: errno = EINVAL; t_errno = EINVAL; return -1; // PR_SET_SECCOMP unsupported
    case 23: return 0; // PR_CAPBSET_READ
    case 24: return 0; // PR_CAPBSET_DROP
    case 29: g_prctl_timerslack = a2; return 0; // PR_SET_TIMERSLACK
    case 30: return (int)g_prctl_timerslack; // PR_GET_TIMERSLACK
    case 35: errno = EPERM; t_errno = EPERM; return -1; // PR_SET_MM
    case 36: g_prctl_child_subreaper = (int)a2; return 0; // PR_SET_CHILD_SUBREAPER
    case 37: if (a2) *(int *)(uintptr_t)a2 = g_prctl_child_subreaper; return 0; // PR_GET_CHILD_SUBREAPER
    case 38: g_prctl_no_new_privs = 1; return 0; // PR_SET_NO_NEW_PRIVS
    case 39: return g_prctl_no_new_privs; // PR_GET_NO_NEW_PRIVS
    case 41: g_prctl_thp_disable = (int)a2; return 0; // PR_SET_THP_DISABLE
    case 42: return g_prctl_thp_disable; // PR_GET_THP_DISABLE
    case 52: case 53: errno = EINVAL; t_errno = EINVAL; return -1; // speculation ctrl unsupported
    case 0x53564d41: return 0; // PR_SET_VMA (no-op)
    default: errno = EINVAL; t_errno = EINVAL; return -1;
  }
}

int lysis_get_nprocs(void) { return host_cpu_count(); }
int lysis_get_nprocs_conf(void) { return host_cpu_count(); }

static unsigned char g_aux_random[16];
static int g_aux_random_init = 0;

unsigned long lysis_getauxval(unsigned long type) {
  switch (type) {
    case 6: return 4096; // AT_PAGESZ
    case 17: return 100; // AT_CLKTCK
    case 15: return (unsigned long)(uintptr_t)"x86_64"; // AT_PLATFORM
    case 25: // AT_RANDOM
      if (!g_aux_random_init) {
#ifdef __APPLE__
        arc4random_buf(g_aux_random, sizeof g_aux_random);
#else
        if (getrandom(g_aux_random, sizeof g_aux_random, 0) != (ssize_t)sizeof g_aux_random) {
          for (size_t i = 0; i < sizeof g_aux_random; i++) g_aux_random[i] = (unsigned char)(i * 131 + 7);
        }
#endif
        g_aux_random_init = 1;
      }
      return (unsigned long)(uintptr_t)g_aux_random;
    case 16: return 0; // AT_HWCAP (conservative)
    case 26: return 0; // AT_HWCAP2
    default: return 0;
  }
}

int lysis_sched_getaffinity(int pid, size_t sz, void *mask) {
  (void)pid;
  if (!mask || sz == 0) { errno = EINVAL; t_errno = EINVAL; return -1; }
  memset(mask, 0, sz);
  int n = host_cpu_count();
  unsigned char *m = (unsigned char *)mask;
  for (int i = 0; i < n && (size_t)(i / 8) < sz; i++) m[i / 8] |= (unsigned char)(1u << (i % 8));
  return 0;
}

int lysis_sched_setaffinity(int pid, size_t sz, const void *mask) { (void)pid;(void)sz;(void)mask; return 0; }

int lysis_sched_cpucount(size_t sz, const void *set) {
  if (!set) return 0;
  const unsigned char *m = (const unsigned char *)set;
  int c = 0;
  for (size_t i = 0; i < sz; i++) c += __builtin_popcount((unsigned)m[i]);
  return c;
}

int lysis_sysinfo(void *info) {
  if (!info) return -1;
  unsigned char *b = (unsigned char *)info;
  memset(b, 0, 112);
  struct timespec ts;
  if (clock_gettime(CLOCK_MONOTONIC, &ts) == 0) *(uint64_t *)(b + 0) = (uint64_t)ts.tv_sec;
  double loads[3] = {0, 0, 0};
  if (getloadavg(loads, 3) > 0) {
    for (int i = 0; i < 3; i++) *(uint64_t *)(b + 8 + i * 8) = (uint64_t)(loads[i] * 65536.0);
  }
  long host_page = host_page_bytes();
  uint64_t total = (uint64_t)host_phys_pages() * (uint64_t)host_page;
  uint64_t freeb = (uint64_t)host_avphys_pages() * (uint64_t)host_page;
  *(uint64_t *)(b + 32) = total;
  *(uint64_t *)(b + 40) = freeb;
  *(uint16_t *)(b + 80) = 1;
  *(uint32_t *)(b + 104) = 1; // mem_unit = 1 byte
  return 0;
}

int freecon(char *con) { (void)con; return 0; }
ssize_t __readlink_chk(const char *path, char *buf, size_t len, size_t dl) { (void)dl; return readlink(path, buf, len); }

static uint64_t dlsym_impl(const char *name) {
  if (!name) return 0;
  if (!strcmp(name, "lysis_dyn_rss_kib")) return (uint64_t)(uintptr_t)lysis_dyn_rss_kib;
  if (!strcmp(name, "lysis_dyn_peak_rss_kib")) return (uint64_t)(uintptr_t)lysis_dyn_peak_rss_kib;
  if (!strcmp(name, "lysis_host_sum8")) return (uint64_t)(uintptr_t)lysis_host_sum8;
  if (!strcmp(name, "lysis_host_ldiv")) return (uint64_t)(uintptr_t)lysis_host_ldiv;
  if (!strcmp(name, "uname")) return (uint64_t)(uintptr_t)lysis_uname;
  if (!strcmp(name, "sysconf")) return (uint64_t)(uintptr_t)lysis_sysconf;
  if (!strcmp(name, "getpagesize")) return (uint64_t)(uintptr_t)lysis_getpagesize;
  if (!strcmp(name, "getrlimit")) return (uint64_t)(uintptr_t)lysis_getrlimit;
  if (!strcmp(name, "setrlimit")) return (uint64_t)(uintptr_t)lysis_setrlimit;
  if (!strcmp(name, "prlimit")) return (uint64_t)(uintptr_t)lysis_prlimit;
  if (!strcmp(name, "prctl")) return (uint64_t)(uintptr_t)lysis_prctl;
  if (!strcmp(name, "get_nprocs")) return (uint64_t)(uintptr_t)lysis_get_nprocs;
  if (!strcmp(name, "get_nprocs_conf")) return (uint64_t)(uintptr_t)lysis_get_nprocs_conf;
  if (!strcmp(name, "getauxval")) return (uint64_t)(uintptr_t)lysis_getauxval;
  if (!strcmp(name, "sched_getaffinity")) return (uint64_t)(uintptr_t)lysis_sched_getaffinity;
  if (!strcmp(name, "sched_setaffinity")) return (uint64_t)(uintptr_t)lysis_sched_setaffinity;
  if (!strcmp(name, "setvbuf")) return (uint64_t)(uintptr_t)lysis_setvbuf;
  if (!strcmp(name, "setbuf")) return (uint64_t)(uintptr_t)lysis_setbuf;
  if (!strcmp(name, "setlinebuf")) return (uint64_t)(uintptr_t)lysis_setlinebuf;
#ifdef __APPLE__
  if (!strcmp(name, "__fread_chk")) return (uint64_t)(uintptr_t)__fread_chk;
#endif
  if (!strcmp(name, "fgets")) return (uint64_t)(uintptr_t)lysis_fgets;
  if (!strcmp(name, "fgetc")) return (uint64_t)(uintptr_t)lysis_fgetc;
  if (!strcmp(name, "getc")) return (uint64_t)(uintptr_t)lysis_getc;
  if (!strcmp(name, "ungetc")) return (uint64_t)(uintptr_t)lysis_ungetc;
  if (!strcmp(name, "fclose")) return (uint64_t)(uintptr_t)lysis_fclose;
  if (!strcmp(name, "feof")) return (uint64_t)(uintptr_t)lysis_feof;
  if (!strcmp(name, "ferror")) return (uint64_t)(uintptr_t)lysis_ferror;
  if (!strcmp(name, "fileno")) return (uint64_t)(uintptr_t)lysis_fileno;
  if (!strcmp(name, "fseek")) return (uint64_t)(uintptr_t)lysis_fseek;
  if (!strcmp(name, "ftell")) return (uint64_t)(uintptr_t)lysis_ftell;
#ifdef __APPLE__
  if (!strcmp(name, "secure_getenv")) return (uint64_t)(uintptr_t)secure_getenv;
#endif
#ifdef __APPLE__
  if (!strcmp(name, "__h_errno_location")) return (uint64_t)(uintptr_t)__h_errno_location;
#endif
  if (!strcmp(name, "fread")) return (uint64_t)(uintptr_t)lysis_fread;
#ifdef __APPLE__
  if (!strcmp(name, "mempcpy")) return (uint64_t)(uintptr_t)mempcpy;
#endif
  if (!strcmp(name, "stpcpy")) return (uint64_t)(uintptr_t)lysis_stpcpy;
  if (!strcmp(name, "strnlen")) return (uint64_t)(uintptr_t)lysis_strnlen;
  if (!strcmp(name, "fstat")) return (uint64_t)(uintptr_t)lysis_fstat;
  if (!strcmp(name, "stat")) return (uint64_t)(uintptr_t)lysis_stat;
  if (!strcmp(name, "lstat")) return (uint64_t)(uintptr_t)lysis_lstat;
  if (!strcmp(name, "fstatat")) return (uint64_t)(uintptr_t)lysis_fstatat;
#ifdef __APPLE__
  if (!strcmp(name, "fread_unlocked")) return (uint64_t)(uintptr_t)fread_unlocked;
#endif
#ifdef __APPLE__
  if (!strcmp(name, "__fread_unlocked_chk")) return (uint64_t)(uintptr_t)__fread_unlocked_chk;
#endif
#ifdef __APPLE__
  if (!strcmp(name, "__explicit_bzero_chk")) return (uint64_t)(uintptr_t)__explicit_bzero_chk;
#endif
#ifdef __APPLE__
  if (!strcmp(name, "explicit_bzero")) return (uint64_t)(uintptr_t)explicit_bzero;
#endif
#ifdef __APPLE__
  if (!strcmp(name, "__fpurge")) return (uint64_t)(uintptr_t)__fpurge;
#endif
#ifdef __APPLE__
  if (!strcmp(name, "posix_fadvise")) return (uint64_t)(uintptr_t)posix_fadvise;
#endif
  if (!strcmp(name, "sysinfo")) return (uint64_t)(uintptr_t)lysis_sysinfo;
#ifdef __APPLE__
  if (!strcmp(name, "dcngettext")) return (uint64_t)(uintptr_t)dcngettext;
#endif
  if (!strcmp(name, "__sched_cpucount")) return (uint64_t)(uintptr_t)lysis_sched_cpucount;
#ifdef __APPLE__
  if (!strcmp(name, "getrandom")) return (uint64_t)(uintptr_t)getrandom;
#endif
#ifdef __APPLE__
  if (!strcmp(name, "euidaccess")) return (uint64_t)(uintptr_t)euidaccess;
#endif
#ifdef __APPLE__
  if (!strcmp(name, "inotify_init")) return (uint64_t)(uintptr_t)inotify_init;
#endif
#ifdef __APPLE__
  if (!strcmp(name, "inotify_init1")) return (uint64_t)(uintptr_t)inotify_init1;
#endif
#ifdef __APPLE__
  if (!strcmp(name, "inotify_add_watch")) return (uint64_t)(uintptr_t)inotify_add_watch;
#endif
#ifdef __APPLE__
  if (!strcmp(name, "inotify_rm_watch")) return (uint64_t)(uintptr_t)inotify_rm_watch;
#endif
#ifdef __APPLE__
  if (!strcmp(name, "copy_file_range")) return (uint64_t)(uintptr_t)copy_file_range;
#endif
#ifdef __APPLE__
  if (!strcmp(name, "getcon")) return (uint64_t)(uintptr_t)getcon;
#endif
#ifdef __APPLE__
  if (!strcmp(name, "is_selinux_enabled")) return (uint64_t)(uintptr_t)is_selinux_enabled;
#endif
#ifdef __APPLE__
  if (!strcmp(name, "is_selinux_mls_enabled")) return (uint64_t)(uintptr_t)is_selinux_mls_enabled;
#endif
#ifdef __APPLE__
  if (!strcmp(name, "__libc_current_sigrtmin")) return (uint64_t)(uintptr_t)__libc_current_sigrtmin;
#endif
#ifdef __APPLE__
  if (!strcmp(name, "__libc_current_sigrtmax")) return (uint64_t)(uintptr_t)__libc_current_sigrtmax;
#endif
#ifdef __APPLE__
  if (!strcmp(name, "__uflow")) return (uint64_t)(uintptr_t)__uflow;
#endif
#ifdef __APPLE__
  if (!strcmp(name, "strverscmp")) return (uint64_t)(uintptr_t)strverscmp;
#endif
#ifdef __APPLE__
  if (!strcmp(name, "endmntent")) return (uint64_t)(uintptr_t)endmntent;
#endif
#ifdef __APPLE__
  if (!strcmp(name, "canonicalize_file_name")) return (uint64_t)(uintptr_t)canonicalize_file_name;
#endif
#ifdef __APPLE__
  if (!strcmp(name, "__getdelim")) return (uint64_t)(uintptr_t)__getdelim;
#endif
#ifdef __APPLE__
  if (!strcmp(name, "__ctype_b_loc")) return (uint64_t)(uintptr_t)__ctype_b_loc;
#endif
#ifdef __APPLE__
  if (!strcmp(name, "__ctype_toupper_loc")) return (uint64_t)(uintptr_t)__ctype_toupper_loc;
#endif
#ifdef __APPLE__
  if (!strcmp(name, "__ctype_tolower_loc")) return (uint64_t)(uintptr_t)__ctype_tolower_loc;
#endif
#ifdef __APPLE__
  if (!strcmp(name, "__ctype_get_mb_cur_max")) return (uint64_t)(uintptr_t)__ctype_get_mb_cur_max;
#endif
#ifdef __APPLE__
  if (!strcmp(name, "__fpending")) return (uint64_t)(uintptr_t)__fpending;
#endif
#ifdef __APPLE__
  if (!strcmp(name, "__freading")) return (uint64_t)(uintptr_t)__freading;
#endif
#ifdef __APPLE__
  if (!strcmp(name, "fputs_unlocked")) return (uint64_t)(uintptr_t)fputs_unlocked;
#endif
#ifdef __APPLE__
  if (!strcmp(name, "fputc_unlocked")) return (uint64_t)(uintptr_t)fputc_unlocked;
#endif
#ifdef __APPLE__
  if (!strcmp(name, "fgets_unlocked")) return (uint64_t)(uintptr_t)fgets_unlocked;
#endif
#ifdef __APPLE__
  if (!strcmp(name, "__overflow")) return (uint64_t)(uintptr_t)__overflow;
#endif
#ifdef __APPLE__
  if (!strcmp(name, "__underflow")) return (uint64_t)(uintptr_t)__underflow;
#endif
#ifdef __APPLE__
  if (!strcmp(name, "textdomain")) return (uint64_t)(uintptr_t)textdomain;
#endif
#ifdef __APPLE__
  if (!strcmp(name, "bindtextdomain")) return (uint64_t)(uintptr_t)bindtextdomain;
#endif
#ifdef __APPLE__
  if (!strcmp(name, "dcgettext")) return (uint64_t)(uintptr_t)dcgettext;
#endif
#ifdef __APPLE__
  if (!strcmp(name, "dgettext")) return (uint64_t)(uintptr_t)dgettext;
#endif
#ifdef __APPLE__
  if (!strcmp(name, "gettext")) return (uint64_t)(uintptr_t)gettext;
#endif
#ifdef __APPLE__
  if (!strcmp(name, "__isoc23_strtol")) return (uint64_t)(uintptr_t)__isoc23_strtol;
#endif
#ifdef __APPLE__
  if (!strcmp(name, "__isoc23_strtoul")) return (uint64_t)(uintptr_t)__isoc23_strtoul;
#endif
#ifdef __APPLE__
  if (!strcmp(name, "__isoc23_strtoll")) return (uint64_t)(uintptr_t)__isoc23_strtoll;
#endif
#ifdef __APPLE__
  if (!strcmp(name, "__isoc23_strtoull")) return (uint64_t)(uintptr_t)__isoc23_strtoull;
#endif
#ifdef __APPLE__
  if (!strcmp(name, "__isoc23_strtoumax")) return (uint64_t)(uintptr_t)__isoc23_strtoumax;
#endif
#ifdef __APPLE__
  if (!strcmp(name, "__isoc23_strtoimax")) return (uint64_t)(uintptr_t)__isoc23_strtoimax;
#endif
#ifdef __APPLE__
  if (!strcmp(name, "__mempcpy_chk")) return (uint64_t)(uintptr_t)__mempcpy_chk;
#endif
#ifdef __APPLE__
  if (!strcmp(name, "rawmemchr")) return (uint64_t)(uintptr_t)rawmemchr;
#endif
#ifdef __APPLE__
  if (!strcmp(name, "__mbstowcs_chk")) return (uint64_t)(uintptr_t)__mbstowcs_chk;
#endif
#ifdef __APPLE__
  if (!strcmp(name, "mbrtoc32")) return (uint64_t)(uintptr_t)mbrtoc32;
#endif
#ifdef __APPLE__
  if (!strcmp(name, "mbrtowc")) return (uint64_t)(uintptr_t)mbrtowc;
#endif
#ifdef __APPLE__
  if (!strcmp(name, "__assert_fail")) return (uint64_t)(uintptr_t)__assert_fail;
#endif
#ifdef __APPLE__
  if (!strcmp(name, "error")) return (uint64_t)(uintptr_t)error;
#endif
  if (!strcmp(name, "freecon")) return (uint64_t)(uintptr_t)freecon;
  if (!strcmp(name, "__readlink_chk")) return (uint64_t)(uintptr_t)__readlink_chk;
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

static const char *g_idx_names[1000];
static int g_idx_next = 128;

static int dyn_trace_on(void) {
  static int v = -1;
  if (v < 0) v = getenv("LYSIS_DYN_TRACE") ? 1 : 0;
  return v;
}

// SDL2 window focus: the guest runs with an unfocused/background host window, which makes
// SDL_GetWindowFlags report no INPUT_FOCUS/MOUSE_FOCUS and causes apps (e.g. QuakeSpasm's
// VID_HasMouseOrInputFocus) to sleep 16 ms per frame. Report the window as shown and focused.
static uint32_t (*real_sdl_getwindowflags)(void *);
static uint32_t lysis_dyn_sdl_getwindowflags_c(void *win) {
  if (!real_sdl_getwindowflags)
    real_sdl_getwindowflags = (uint32_t (*)(void *))(uintptr_t)dlsym_impl("SDL_GetWindowFlags");
  uint32_t f = real_sdl_getwindowflags ? real_sdl_getwindowflags(win) : 0;
  return f | 0x4u | 0x200u | 0x400u; // SDL_WINDOW_SHOWN | INPUT_FOCUS | MOUSE_FOCUS
}

uint64_t lysis_dyn_dlsym(const char *name) {
  if (!name) return 0;
  if (!strcmp(name, "SDL_GetWindowFlags")) return (uint64_t)(uintptr_t)lysis_dyn_sdl_getwindowflags_c;
  if (dyn_trace_on()) fprintf(stderr, "[dyn sym] %s\n", name);
  uint64_t r = dlsym_impl(name);
  if (r && g_idx_next < 1000) g_idx_names[g_idx_next++] = name;
  return r;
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
  // Older glibc (and third-party binaries) import compat libc entry points.
  SP_XSTAT = 41,
  SP_LXSTAT = 42,
  SP_SSCANF = 43,
  SP_FSCANF = 44,
  SP_SINCOS = 45,
  SP_H_ERRNO_LOC = 46,
  SP_FOPEN = 47,
  SP_VSNPRINTF = 48,
  SP_VSPRINTF = 49,
  SP_VFPRINTF = 50,
  SP_STAT = 51,
  SP_LSTAT = 52,
  SP_OPENDIR = 53,
  SP_READDIR = 54,
  SP_CLOSEDIR = 55,
  // Vulkan entry points with more than 6 integer/pointer args: the glue reads the
  // overflow args from the saved guest RSP (SysV stack layout).
  SP_VK_WIDE_BASE = 56,
  SP_FREAD = 61,
  SP_FSEEK = 62,
  SP_FTELL = 64,
  SP_VPRINTF = 65,
  SP_SDL_SET_EVENT_FILTER = 66,
  SP_SDL_GET_EVENT_FILTER = 67,
  SP_SETJMP = 68,
  SP_LONGJMP = 69,
  SP_SDL_GL_GET_PROC_ADDRESS = 70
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
  if (!strcmp(n, "fflush") || !strcmp(n, "fflush_unlocked")) return SP_FFLUSH;
  if (!strcmp(n, "fputs")) return SP_FPUTS;
  if (!strcmp(n, "fputc") || !strcmp(n, "putc")) return SP_FPUTC;
  if (!strcmp(n, "fwrite") || !strcmp(n, "fwrite_unlocked")) return SP_FWRITE;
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
  if (!strcmp(n, "__xstat") || !strcmp(n, "__fxstat") || !strcmp(n, "__xstat64")) return SP_XSTAT;
  if (!strcmp(n, "__lxstat") || !strcmp(n, "__lxstat64")) return SP_LXSTAT;
  if (!strcmp(n, "stat") || !strcmp(n, "stat64")) return SP_STAT;
  if (!strcmp(n, "lstat") || !strcmp(n, "lstat64")) return SP_LSTAT;
  if (!strcmp(n, "opendir")) return SP_OPENDIR;
  if (!strcmp(n, "readdir")) return SP_READDIR;
  if (!strcmp(n, "closedir")) return SP_CLOSEDIR;
  if (!strcmp(n, "__isoc99_sscanf") || !strcmp(n, "sscanf")) return SP_SSCANF;
  if (!strcmp(n, "__isoc99_fscanf") || !strcmp(n, "fscanf")) return SP_FSCANF;
  if (!strcmp(n, "sincos")) return SP_SINCOS;
  if (!strcmp(n, "__h_errno_location")) return SP_H_ERRNO_LOC;
  if (!strcmp(n, "fopen") || !strcmp(n, "fopen64")) return SP_FOPEN;
  if (!strcmp(n, "fread")) return SP_FREAD;
  if (!strcmp(n, "fseek")) return SP_FSEEK;
  if (!strcmp(n, "ftell")) return SP_FTELL;
  if (!strcmp(n, "vsnprintf")) return SP_VSNPRINTF;
  if (!strcmp(n, "vsprintf")) return SP_VSPRINTF;
  if (!strcmp(n, "vfprintf")) return SP_VFPRINTF;
  if (!strcmp(n, "vprintf")) return SP_VPRINTF;
  if (!strcmp(n, "SDL_SetEventFilter")) return SP_SDL_SET_EVENT_FILTER;
  if (!strcmp(n, "SDL_GetEventFilter")) return SP_SDL_GET_EVENT_FILTER;
  if (!strcmp(n, "setjmp") || !strcmp(n, "_setjmp") || !strcmp(n, "__sigsetjmp")) return SP_SETJMP;
  if (!strcmp(n, "longjmp") || !strcmp(n, "_longjmp") || !strcmp(n, "siglongjmp")) return SP_LONGJMP;
  if (!strcmp(n, "SDL_GL_GetProcAddress")) return SP_SDL_GL_GET_PROC_ADDRESS;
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

typedef struct {
  uint64_t gp_off, fp_off, overflow, regsave;
} GuestVa;

static uint64_t va_gp(GuestVa *v) {
  if (v->gp_off <= 40 && v->regsave) {
    uint64_t r = *(uint64_t *)(uintptr_t)(v->regsave + v->gp_off);
    v->gp_off += 8;
    return r;
  }
  uint64_t r = *(uint64_t *)(uintptr_t)v->overflow;
  v->overflow += 8;
  return r;
}

static uint64_t va_fp(GuestVa *v) {
  if (v->fp_off <= 160 && v->regsave) {
    uint64_t r = *(uint64_t *)(uintptr_t)(v->regsave + v->fp_off);
    v->fp_off += 16;
    return r;
  }
  uint64_t r = *(uint64_t *)(uintptr_t)v->overflow;
  v->overflow += 8;
  return r;
}

static void va_load(GuestVa *v, uint64_t ap) {
  v->gp_off = *(uint32_t *)(uintptr_t)ap;
  v->fp_off = *(uint32_t *)(uintptr_t)(ap + 4);
  v->overflow = *(uint64_t *)(uintptr_t)(ap + 8);
  v->regsave = *(uint64_t *)(uintptr_t)(ap + 16);
}

static void va_store(GuestVa *v, uint64_t ap) {
  *(uint32_t *)(uintptr_t)ap = (uint32_t)v->gp_off;
  *(uint32_t *)(uintptr_t)(ap + 4) = (uint32_t)v->fp_off;
  *(uint64_t *)(uintptr_t)(ap + 8) = v->overflow;
}

static int fmt_va_core(GuestVa *va, const char *fmt, char *out, size_t cap) {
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
      int wv = (int)(int64_t)va_gp(va);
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
        int pv = (int)(int64_t)va_gp(va);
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
      uint64_t raw = va_gp(va);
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
      uint64_t raw = va_gp(va);
      uint64_t v = is_long ? raw : (uint64_t)(uint32_t)raw;
      spec[si] = 'l';
      spec[si + 1] = 'l';
      spec[si + 2] = conv;
      spec[si + 3] = 0;
      n = snprintf(buf, sizeof buf, spec, (unsigned long long)v);
      break;
    }
    case 'c': {
      int v = (int)va_gp(va);
      spec[si] = conv;
      spec[si + 1] = 0;
      n = snprintf(buf, sizeof buf, spec, v);
      break;
    }
    case 's': {
      const char *s = (const char *)(uintptr_t)va_gp(va);
      if (!s) s = "(null)";
      spec[si] = conv;
      spec[si + 1] = 0;
      n = snprintf(buf, sizeof buf, spec, s);
      break;
    }
    case 'p': {
      void *v = (void *)(uintptr_t)va_gp(va);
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
      u.u = va_fp(va);
      spec[si] = conv;
      spec[si + 1] = 0;
      n = snprintf(buf, sizeof buf, spec, u.d);
      break;
    }
    case 'n': {
      (void)va_gp(va);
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
  { FILE *sf = guest_stream(stream); if (sf) fwrite(g_fmtbuf, 1, m, sf); }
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

uint64_t lysis_dyn_thread_count(void) {
  uint64_t n = 0;
  for (int i = 0; i < MAX_T; i++)
    if (g_th[i].used) n++;
  return n;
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

LYSIS_ARM64_BASELINE uint64_t lysis_dyn_mutex_lock_c(uint64_t *w) {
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

LYSIS_ARM64_BASELINE uint64_t lysis_dyn_mutex_unlock_c(uint64_t *w) {
  volatile int *l = (volatile int *)(uintptr_t)w[7];
  if (!l) return 22;
  __atomic_store_n(l, 0, __ATOMIC_RELEASE);
  return 0;
}

LYSIS_ARM64_BASELINE uint64_t lysis_dyn_mutex_trylock_c(uint64_t *w) {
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
  if (s == 2 || s == (uint64_t)(uintptr_t)g_fake_stderr) return stderr;
  if (s == 1 || s == (uint64_t)(uintptr_t)g_fake_stdout) return stdout;
  if (s == 0 || s == (uint64_t)(uintptr_t)g_fake_stdin) return stdin;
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
#ifdef __APPLE__
  switch (c) {
  case 0: return 0;   // CLOCK_REALTIME
  case 1: return 6;   // CLOCK_MONOTONIC -> macOS CLOCK_MONOTONIC
  case 2: return 12;  // CLOCK_PROCESS_CPUTIME_ID
  case 3: return 16;  // CLOCK_THREAD_CPUTIME_ID
  case 4: return 4;   // CLOCK_MONOTONIC_RAW
  default: return c;
  }
#else
  return c;
#endif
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

// -- Compat libc entry points used by older/third-party Linux binaries -------------
typedef struct {
  uint64_t st_dev, st_ino, st_nlink;
  uint32_t st_mode, st_uid, st_gid, pad0;
  uint64_t st_rdev, st_size, st_blksize, st_blocks;
  int64_t atime_sec, atime_nsec, mtime_sec, mtime_nsec, ctime_sec, ctime_nsec;
  int64_t unused[3];
} LinuxStat64C;

static void fill_linux_stat(uint64_t dst, const struct stat *st) {
  LinuxStat64C out;
  memset(&out, 0, sizeof out);
  out.st_dev = (uint64_t)st->st_dev;
  out.st_ino = (uint64_t)st->st_ino;
  out.st_nlink = (uint64_t)st->st_nlink;
  out.st_mode = (uint32_t)st->st_mode;
  out.st_uid = (uint32_t)st->st_uid;
  out.st_gid = (uint32_t)st->st_gid;
  out.st_rdev = (uint64_t)st->st_rdev;
  out.st_size = (uint64_t)st->st_size;
  out.st_blksize = (uint64_t)st->st_blksize;
  out.st_blocks = (uint64_t)st->st_blocks;
  out.atime_sec = (int64_t)st->st_atime;
#ifdef __APPLE__
  out.atime_nsec = (int64_t)st->st_atimespec.tv_nsec;
  out.mtime_sec = (int64_t)st->st_mtime;
  out.mtime_nsec = (int64_t)st->st_mtimespec.tv_nsec;
  out.ctime_sec = (int64_t)st->st_ctime;
  out.ctime_nsec = (int64_t)st->st_ctimespec.tv_nsec;
#else
  out.atime_nsec = (int64_t)st->st_atim.tv_nsec;
  out.mtime_sec = (int64_t)st->st_mtime;
  out.mtime_nsec = (int64_t)st->st_mtim.tv_nsec;
  out.ctime_sec = (int64_t)st->st_ctime;
  out.ctime_nsec = (int64_t)st->st_ctim.tv_nsec;
#endif
  memcpy((void *)(uintptr_t)dst, &out, sizeof out);
}

static __thread int t_herrno;

uint64_t lysis_dyn_h_errno_loc_c(uint64_t *w) {
  (void)w;
  return (uint64_t)(uintptr_t)&t_herrno;
}

static uint64_t xstat_common(uint64_t *w, int follow) {
  const char *path = (const char *)(uintptr_t)w[6];
  uint64_t buf = w[2];
  struct stat st;
  int r = follow ? stat(path, &st) : lstat(path, &st);
  if (dyn_trace_on()) fprintf(stderr, "[xstat] %s -> %d size=%lld mode=%o\n", path ? path : "(null)", r, (long long)st.st_size, (unsigned)st.st_mode);
  if (r != 0) {
    t_errno = errno;
    return (uint64_t)(int64_t)-1;
  }
  if (buf) fill_linux_stat(buf, &st);
  return 0;
}

uint64_t lysis_dyn_xstat_c(uint64_t *w) { return xstat_common(w, 1); }
uint64_t lysis_dyn_lxstat_c(uint64_t *w) { return xstat_common(w, 0); }

static uint64_t stat_common(uint64_t *w, int follow) {
  const char *path = (const char *)(uintptr_t)w[7];
  uint64_t buf = w[6];
  struct stat st;
  int r = follow ? stat(path, &st) : lstat(path, &st);
  if (dyn_trace_on()) fprintf(stderr, "[stat] %s -> %d size=%lld mode=%o\n", path ? path : "(null)", r, (long long)st.st_size, (unsigned)st.st_mode);
  if (r != 0) {
    t_errno = errno;
    return (uint64_t)(int64_t)-1;
  }
  if (buf) fill_linux_stat(buf, &st);
  return 0;
}

uint64_t lysis_dyn_stat_c(uint64_t *w) { return stat_common(w, 1); }
uint64_t lysis_dyn_lstat_c(uint64_t *w) { return stat_common(w, 0); }

uint64_t lysis_dyn_sincos_c(uint64_t *w) {
  union {
    uint64_t u;
    double d;
  } x;
  x.u = w[24];
  uint64_t sp = w[7], cp = w[6];
  if (sp) *(double *)(uintptr_t)sp = sin(x.d);
  if (cp) *(double *)(uintptr_t)cp = cos(x.d);
  return 0;
}

static int scan_is_ws(char c) {
  return c == ' ' || c == '\t' || c == '\n' || c == '\r' || c == '\v' || c == '\f';
}

// Mini scanf built from the guest register file (variadic args cannot be forwarded to
// Apple's va_list). Supports %d/i/u/o/x/X, %f/e/g/a, %s, %c, %[..], %p, %n, %% and
// suppression/width/length modifiers.
static int scan_core(const char *in, const char *fmt, uint64_t *w, int int_i, int fp_i, size_t *consumed) {
  const char *s = in;
  int assigned = 0;
  while (*fmt) {
    unsigned char fc = (unsigned char)*fmt;
    if (scan_is_ws((char)fc)) {
      while (scan_is_ws(*fmt)) fmt++;
      while (scan_is_ws(*s)) s++;
      continue;
    }
    if (fc != '%') {
      if (*s != (char)fc) break;
      s++;
      fmt++;
      continue;
    }
    fmt++;
    if (*fmt == '%') {
      if (*s != '%') break;
      s++;
      fmt++;
      continue;
    }
    int suppress = 0, width = 0, len = 0;
    if (*fmt == '*') { suppress = 1; fmt++; }
    while (*fmt >= '0' && *fmt <= '9') { width = width * 10 + (*fmt - '0'); fmt++; }
    if (*fmt == 'h') { len = 1; fmt++; if (*fmt == 'h') { len = 2; fmt++; } }
    else if (*fmt == 'l') { len = 3; fmt++; if (*fmt == 'l') { len = 4; fmt++; } }
    else if (*fmt == 'L') { len = 5; fmt++; }
    char conv = *fmt ? *fmt++ : 0;
    char set[256];
    int negate = 0;
    if (conv == '[') {
      memset(set, 0, sizeof set);
      if (*fmt == '^') { negate = 1; fmt++; }
      if (*fmt == ']') { set[(unsigned char)']'] = 1; fmt++; }
      while (*fmt && *fmt != ']') {
        if (fmt[1] == '-' && fmt[2] && fmt[2] != ']') {
          int a = (unsigned char)fmt[0], b = (unsigned char)fmt[2];
          if (a <= b) for (int c = a; c <= b; c++) set[c] = 1;
          fmt += 3;
        } else {
          set[(unsigned char)*fmt] = 1;
          fmt++;
        }
      }
      if (*fmt == ']') fmt++;
    }
    if (conv == 'n') {
      if (!suppress) {
        uint64_t p = get_int_arg(w, int_i++);
        if (p) {
          int64_t d = (int64_t)(s - in);
          if (len == 1) *(int16_t *)(uintptr_t)p = (int16_t)d;
          else if (len == 2) *(int8_t *)(uintptr_t)p = (int8_t)d;
          else if (len == 3 || len == 4) *(int64_t *)(uintptr_t)p = d;
          else *(int32_t *)(uintptr_t)p = (int32_t)d;
        }
      }
      continue;
    }
    if (conv != 'c' && conv != '[')
      while (scan_is_ws(*s)) s++;
    if (!*s) break;
    int maxn = width > 0 ? width : 1024;
    if (conv == 'c' || conv == '[') {
      int n = 0;
      if (conv == 'c') {
        if (width == 0) width = 1;
        while (n < width && *s) { n++; s++; }
      } else {
        while (n < maxn && *s && ((set[(unsigned char)*s] != 0) != negate)) { n++; s++; }
      }
      if (n == 0) break;
      if (!suppress) {
        char *dst = (char *)(uintptr_t)get_int_arg(w, int_i++);
        if (dst) memcpy(dst, s - n, (size_t)n);
        assigned++;
        if (conv == '[') dst[n] = 0;
      }
      continue;
    }
    if (conv == 's') {
      int n = 0;
      while (n < maxn && *s && !scan_is_ws(*s)) { n++; s++; }
      if (n == 0) break;
      if (!suppress) {
        char *dst = (char *)(uintptr_t)get_int_arg(w, int_i++);
        if (dst) {
          memcpy(dst, s - n, (size_t)n);
          dst[n] = 0;
        }
        assigned++;
      }
      continue;
    }
    char tmp[1032];
    int n = 0;
    while (n < maxn && *s) { tmp[n++] = *s; s++; }
    tmp[n] = 0;
    char *end = tmp;
    if (conv == 'd' || conv == 'i' || conv == 'u' || conv == 'o' || conv == 'x' || conv == 'X' || conv == 'p') {
      int base = 10;
      if (conv == 'i') base = 0;
      else if (conv == 'o') base = 8;
      else if (conv == 'x' || conv == 'X' || conv == 'p') base = 16;
      errno = 0;
      unsigned long long v = strtoull(tmp, &end, base);
      if (end == tmp) break;
      s -= (tmp + n) - end;
      if (!suppress) {
        uint64_t p = get_int_arg(w, int_i++);
        if (p) {
          if (len == 1) *(int16_t *)(uintptr_t)p = (int16_t)v;
          else if (len == 2) *(int8_t *)(uintptr_t)p = (int8_t)v;
          else if (len == 3 || len == 4) *(int64_t *)(uintptr_t)p = (int64_t)v;
          else *(int32_t *)(uintptr_t)p = (int32_t)v;
        }
        assigned++;
      }
    } else if (conv == 'f' || conv == 'F' || conv == 'e' || conv == 'E' || conv == 'g' || conv == 'G' || conv == 'a' || conv == 'A') {
      errno = 0;
      double d = strtod(tmp, &end);
      if (end == tmp) break;
      s -= (tmp + n) - end;
      if (!suppress) {
        uint64_t p = get_fp_arg(w, fp_i++);
        if (p) {
          if (len == 0) *(float *)(uintptr_t)p = (float)d;
          else *(double *)(uintptr_t)p = d;
        }
        assigned++;
      }
    } else {
      break;
    }
  }
  if (consumed) *consumed = (size_t)(s - in);
  return assigned;
}

uint64_t lysis_dyn_sscanf_c(uint64_t *w) {
  const char *str = (const char *)(uintptr_t)w[7];
  const char *fmt = (const char *)(uintptr_t)w[6];
  if (!str || !fmt) return (uint64_t)(int64_t)-1;
  size_t consumed = 0;
  int r = scan_core(str, fmt, w, 2, 0, &consumed);
  return (uint64_t)(int64_t)r;
}

uint64_t lysis_dyn_fscanf_c(uint64_t *w) {
  FILE *f = guest_stream(w[7]);
  const char *fmt = (const char *)(uintptr_t)w[6];
  if (!f || !fmt) return (uint64_t)(int64_t)-1;
  long pos = ftell(f);
  static char buf[65536];
  size_t n = fread(buf, 1, sizeof buf - 1, f);
  buf[n] = 0;
  size_t consumed = 0;
  int r = scan_core(buf, fmt, w, 2, 0, &consumed);
  if (pos >= 0) fseek(f, pos + (long)consumed, SEEK_SET);
  return (uint64_t)(int64_t)r;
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

static uint64_t vsnprintf_common(uint64_t *w, int which) {
  uint64_t buf = 0, cap = 0, fmt = 0, ap = 0, stream = 0;
  if (which == 0) { // vsnprintf(buf, cap, fmt, ap)
    buf = w[7]; cap = w[6]; fmt = w[2]; ap = w[1];
  } else if (which == 1) { // vsprintf(buf, fmt, ap)
    buf = w[7]; cap = (uint64_t)1 << 40; fmt = w[6]; ap = w[2];
  } else { // vfprintf(stream, fmt, ap)
    stream = w[7]; fmt = w[6]; ap = w[2];
  }
  if (!fmt || !ap) return 0;
  GuestVa va;
  va_load(&va, ap);
  int n = fmt_va_core(&va, (const char *)fmt, g_fmtbuf, sizeof g_fmtbuf);
  va_store(&va, ap);
  size_t m = (size_t)n < sizeof g_fmtbuf ? (size_t)n : sizeof g_fmtbuf - 1;
  if (which == 2) {
    FILE *f = guest_stream(stream);
    if (f) fwrite(g_fmtbuf, 1, m, f);
  } else if (buf && cap > 0) {
    size_t c = m < (size_t)cap - 1 ? m : (size_t)cap - 1;
    memcpy((void *)(uintptr_t)buf, g_fmtbuf, c);
    ((char *)(uintptr_t)buf)[c] = 0;
  }
  return (uint64_t)n;
}

uint64_t lysis_dyn_vprintf_c(uint64_t *w) {
  const char *fmt = (const char *)(uintptr_t)w[7];
  uint64_t ap = w[6];
  if (!fmt || !ap) return 0;
  GuestVa va;
  va_load(&va, ap);
  int n = fmt_va_core(&va, fmt, g_fmtbuf, sizeof g_fmtbuf);
  va_store(&va, ap);
  size_t m = (size_t)n < sizeof g_fmtbuf ? (size_t)n : sizeof g_fmtbuf - 1;
  fwrite(g_fmtbuf, 1, m, stdout);
  return (uint64_t)n;
}

uint64_t lysis_dyn_vsnprintf_c(uint64_t *w) { return vsnprintf_common(w, 0); }
uint64_t lysis_dyn_vsprintf_c(uint64_t *w) { return vsnprintf_common(w, 1); }
uint64_t lysis_dyn_vfprintf_c(uint64_t *w) { return vsnprintf_common(w, 2); }


// Linux x86-64 dirent layout differs from macOS (d_name at 19 vs 21); translate.
typedef struct {
  uint64_t d_ino;
  int64_t d_off;
  uint16_t d_reclen;
  uint8_t d_type;
  char d_name[256];
} LinuxDirent64C;

uint64_t lysis_dyn_opendir_c(uint64_t *w) {
  const char *path = (const char *)(uintptr_t)w[7];
  DIR *d = opendir(path);
  if (dyn_trace_on()) fprintf(stderr, "[opendir] %s -> %p\n", path ? path : "(null)", (void *)d);
  return (uint64_t)(uintptr_t)d;
}

uint64_t lysis_dyn_readdir_c(uint64_t *w) {
  DIR *d = (DIR *)(uintptr_t)w[7];
  if (!d) return 0;
  struct dirent *e = readdir(d);
  if (dyn_trace_on()) fprintf(stderr, "[readdir] d=%p e=%p name=%s\n", (void *)d, (void *)e, e ? e->d_name : "-");
  if (!e) return 0;
  static LinuxDirent64C out;
  memset(&out, 0, sizeof out);
  out.d_ino = (uint64_t)e->d_ino;
  out.d_off = 0;
  out.d_reclen = sizeof out;
  out.d_type = (uint8_t)e->d_type;
  {
    size_t nl = strlen(e->d_name);
    if (nl > sizeof out.d_name - 1) nl = sizeof out.d_name - 1;
    memcpy(out.d_name, e->d_name, nl);
    out.d_name[nl] = 0;
  }
  if (dyn_trace_on()) fprintf(stderr, "[readdir] %s\n", out.d_name);
  return (uint64_t)(uintptr_t)&out;
}

uint64_t lysis_dyn_fread_c(uint64_t *w) {
  void *ptr = (void *)(uintptr_t)w[7];
  size_t size = (size_t)w[6], nmemb = (size_t)w[2];
  FILE *f = guest_stream(w[1]);
  size_t r = (f && ptr) ? fread(ptr, size, nmemb, f) : 0;
  if (dyn_trace_on()) fprintf(stderr, "[fread] size=%zu nmemb=%zu -> %zu\n", size, nmemb, r);
  return (uint64_t)r;
}

uint64_t lysis_dyn_fseek_c(uint64_t *w) {
  FILE *f = guest_stream(w[7]);
  long off = (long)w[6];
  int wh = (int)w[2];
  int r = f ? fseek(f, off, wh) : -1;
  if (dyn_trace_on()) fprintf(stderr, "[fseek] off=%ld wh=%d -> %d\n", off, wh, r);
  return (uint64_t)(int64_t)r;
}

uint64_t lysis_dyn_ftell_c(uint64_t *w) {
  FILE *f = guest_stream(w[7]);
  long r = f ? ftell(f) : -1;
  if (dyn_trace_on()) fprintf(stderr, "[ftell] -> %ld\n", r);
  return (uint64_t)(int64_t)r;
}

uint64_t lysis_dyn_fopen_c(uint64_t *w) {
  const char *path = (const char *)(uintptr_t)w[7];
  const char *mode = (const char *)(uintptr_t)w[6];
  FILE *f = fopen(path, mode ? mode : "rb");
  if (dyn_trace_on()) fprintf(stderr, "[fopen] %s %s -> %p\n", path ? path : "(null)", mode ? mode : "?", (void *)f);
  return (uint64_t)(uintptr_t)f;
}

uint64_t lysis_dyn_closedir_c(uint64_t *w) {
  DIR *d = (DIR *)(uintptr_t)w[7];
  return (uint64_t)(d ? closedir(d) : 0);
}

// Host SDL cannot call guest x86-64 callbacks natively; the SDL2 event filter is a no-op.
uint64_t lysis_dyn_sdl_set_event_filter_c(uint64_t *w) {
  (void)w;
  return 0;
}

uint64_t lysis_dyn_sdl_get_event_filter_c(uint64_t *w) {
  if (w[7]) *(uint64_t *)(uintptr_t)w[7] = 0;
  if (w[6]) *(uint64_t *)(uintptr_t)w[6] = 0;
  return 0;
}


// Guest SysV jmp_buf: save the 16 GPRs, guest RSP after the return address, and the
// return RIP. longjmp rewrites the current stub's return slot so the stub's `ret`
// transfers to the saved RIP with the saved RSP.
#define JMP_MAGIC 0x4C59534A4D500001ull
typedef struct {
  uint64_t magic;
  uint64_t rsp;
  uint64_t rip;
  uint64_t gpr[16];
} GuestJmp;

uint64_t lysis_dyn_setjmp_c(uint64_t *w) {
  uint64_t env = w[7];
  uint64_t rsp = w[4];
  if (!env) return 0;
  GuestJmp j;
  j.magic = JMP_MAGIC;
  j.rsp = rsp + 8;
  j.rip = *(uint64_t *)(uintptr_t)rsp;
  for (int i = 0; i < 16; i++) j.gpr[i] = w[i];
  memcpy((void *)(uintptr_t)env, &j, sizeof j);
  if (dyn_trace_on()) fprintf(stderr, "[setjmp] env=%llx rip=%llx rsp=%llx\n", (unsigned long long)env, (unsigned long long)j.rip, (unsigned long long)j.rsp);
  return 0;
}

uint64_t lysis_dyn_longjmp_c(uint64_t *w) {
  uint64_t env = w[7];
  int val = (int)w[6];
  if (!env) return 0;
  GuestJmp j;
  memcpy(&j, (const void *)(uintptr_t)env, sizeof j);
  if (dyn_trace_on()) fprintf(stderr, "[longjmp] env=%llx magic=%llx rip=%llx rsp=%llx val=%d\n", (unsigned long long)env, (unsigned long long)j.magic, (unsigned long long)j.rip, (unsigned long long)j.rsp, val);
  if (j.magic != JMP_MAGIC) return 0;
  uint64_t cur_rsp = w[4];
  for (int i = 0; i < 16; i++) w[i] = j.gpr[i];
  w[0] = (uint64_t)(val ? val : 1);
  *(uint64_t *)(uintptr_t)cur_rsp = j.rip;
  w[4] = j.rsp - 8;
  return w[0];
}


// SDL_GL_GetProcAddress returns host (ARM64) pointers, which guest x86-64 code cannot call.
// The guest binary force-imports the extension entry points it looks up (glprocs_refs.c), so
// return the address of the already-created guest import stub for that name instead.
uint64_t lysis_dyn_sdl_gl_get_proc_c(uint64_t *w) {
  const char *name = (const char *)(uintptr_t)w[7];
  if (!name) return 0;
  void *h = guest_lib_handle("libGL.so.1");
  if (!h || !dlsym(h, name)) return 0;
  for (int i = 128; i < g_idx_next && i < 1000; i++) {
    if (g_idx_names[i] && !strcmp(g_idx_names[i], name)) {
      uint64_t ctx = g_ctx;
      if (!ctx) return 0;
      uint64_t stub_base = *(uint64_t *)(uintptr_t)(ctx + 40);
      uint64_t sa = stub_base + (uint64_t)i * 16;
      if (dyn_trace_on()) {
        uint32_t imm = 0;
        memcpy(&imm, (void *)(uintptr_t)(sa + 1), 4);
        fprintf(stderr, "[glproc] %s idx=%d stub=%llx imm=%x expect=%x\n", name, i, (unsigned long long)sa, imm, 0x4C590000u + (uint32_t)i);
      }
      return sa;
    }
  }
  return 0;
}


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
  case SP_STDOUT: return (uint64_t)(uintptr_t)g_fake_stdout;
  case SP_STDERR: return (uint64_t)(uintptr_t)g_fake_stderr;
  case SP_STDIN: return (uint64_t)(uintptr_t)g_fake_stdin;
  case SP_XSTAT: return (uint64_t)(uintptr_t)lysis_dyn_xstat_c;
  case SP_LXSTAT: return (uint64_t)(uintptr_t)lysis_dyn_lxstat_c;
  case SP_SSCANF: return (uint64_t)(uintptr_t)lysis_dyn_sscanf_c;
  case SP_FSCANF: return (uint64_t)(uintptr_t)lysis_dyn_fscanf_c;
  case SP_SINCOS: return (uint64_t)(uintptr_t)lysis_dyn_sincos_c;
  case SP_H_ERRNO_LOC: return (uint64_t)(uintptr_t)lysis_dyn_h_errno_loc_c;
  case SP_STAT: return (uint64_t)(uintptr_t)lysis_dyn_stat_c;
  case SP_LSTAT: return (uint64_t)(uintptr_t)lysis_dyn_lstat_c;
  case SP_OPENDIR: return (uint64_t)(uintptr_t)lysis_dyn_opendir_c;
  case SP_READDIR: return (uint64_t)(uintptr_t)lysis_dyn_readdir_c;
  case SP_CLOSEDIR: return (uint64_t)(uintptr_t)lysis_dyn_closedir_c;
  case SP_FOPEN: return (uint64_t)(uintptr_t)lysis_dyn_fopen_c;
  case SP_FREAD: return (uint64_t)(uintptr_t)lysis_dyn_fread_c;
  case SP_FSEEK: return (uint64_t)(uintptr_t)lysis_dyn_fseek_c;
  case SP_FTELL: return (uint64_t)(uintptr_t)lysis_dyn_ftell_c;
  case SP_VSNPRINTF: return (uint64_t)(uintptr_t)lysis_dyn_vsnprintf_c;
  case SP_VSPRINTF: return (uint64_t)(uintptr_t)lysis_dyn_vsprintf_c;
  case SP_VFPRINTF: return (uint64_t)(uintptr_t)lysis_dyn_vfprintf_c;
  case SP_VPRINTF: return (uint64_t)(uintptr_t)lysis_dyn_vprintf_c;
  case SP_SDL_SET_EVENT_FILTER: return (uint64_t)(uintptr_t)lysis_dyn_sdl_set_event_filter_c;
  case SP_SDL_GET_EVENT_FILTER: return (uint64_t)(uintptr_t)lysis_dyn_sdl_get_event_filter_c;
  case SP_SETJMP: return (uint64_t)(uintptr_t)lysis_dyn_setjmp_c;
  case SP_LONGJMP: return (uint64_t)(uintptr_t)lysis_dyn_longjmp_c;
  case SP_SDL_GL_GET_PROC_ADDRESS: return (uint64_t)(uintptr_t)lysis_dyn_sdl_gl_get_proc_c;
  default: return 0;
  }
}

static char g_progname_buf[] = "lysis";
static char *g_progname_ptr = g_progname_buf;
static char *g_progshort_ptr = g_progname_buf;

// Data symbols the guest expects in libc (glibc pshared/stdout objects). Returns the
// value to store into the guest's GOT/COPY cell.
uint64_t lysis_dyn_data_value(const char *name) {
  if (!name) return 0;
  if (!strcmp(name, "stdout")) return (uint64_t)(uintptr_t)g_fake_stdout;
  if (!strcmp(name, "stderr")) return (uint64_t)(uintptr_t)g_fake_stderr;
  if (!strcmp(name, "stdin")) return (uint64_t)(uintptr_t)g_fake_stdin;
  if (!strcmp(name, "__libc_single_threaded")) return 0;
  if (!strcmp(name, "program_invocation_name")) return (uint64_t)(uintptr_t)&g_progname_ptr;
  if (!strcmp(name, "program_invocation_short_name")) return (uint64_t)(uintptr_t)&g_progshort_ptr;
  if (!strcmp(name, "re_syntax_options")) return (uint64_t)(uintptr_t)&g_resyntax;
  return 0;
}

void lysis_dyn_warn(const char *name) {
  fprintf(stderr, "lysis: unresolved dynamic symbol: %s\n", name ? name : "(null)");
}

// Fast-path lookup used by the translator: for a dyn import index return the cached
// AAPCS64 host thunk pointer when the entry is a plain host call, or 0 for startup/exit
// sentinels and unresolved entries that must go through the interpreter.
static uint64_t dyn_thunk_for_stub(uint64_t stub) {
  if (!g_ctx || stub == 0) return 0;
  for (uint64_t i = 0; i < 1000; i++) {
    uint64_t e = g_ctx + 256 + i * 32;
    if (*(uint64_t *)(uintptr_t)(e + 16) == stub) {
      if (*(uint64_t *)(uintptr_t)(e + 24) != 0) return 0;
      return *(uint64_t *)(uintptr_t)(e + 8);
    }
  }
  return 0;
}

uint64_t lysis_dyn_thunk_for_guest(uint64_t stub) {
  if (!g_ctx) return 0;
  uint64_t t = dyn_thunk_for_stub(stub);
  if (t) return t;
  if (!stub) return 0;
  const uint8_t *p = (const uint8_t *)(uintptr_t)stub;
  if (p[0] == 0xff && p[1] == 0x25) {
    int32_t disp = 0;
    memcpy(&disp, p + 2, 4);
    uint64_t got = stub + 6 + (int64_t)disp;
    uint64_t target = *(uint64_t *)(uintptr_t)got;
    if (target != stub) return dyn_thunk_for_stub(target);
  }
  return 0;
}

uint64_t lysis_dyn_thunk_for_idx(uint64_t idx) {
  if (!g_ctx || idx >= 1000) return 0;
  uint64_t e = g_ctx + 256 + idx * 32;
  uint64_t kind = *(uint64_t *)(uintptr_t)(e + 24);
  if (kind != 0 && kind < 0x100) return 0;
  return *(uint64_t *)(uintptr_t)(e + 8);
}

// Call a JIT-emitted AAPCS64 thunk (X0 = &Cpu.words[0]) directly from C.
uint64_t lysis_dyn_call(uint64_t fn, uint64_t *w, uint64_t len) {
  (void)len;
  if (!fn) return 0;
  if (getenv("LYSIS_DYN_TRACE")) {
    uint64_t ctx = g_ctx;
    for (int i = 0; i < 1000 && ctx; i++) {
      uint64_t e = ctx + 256 + (uint64_t)i * 32;
      if (*(uint64_t *)(uintptr_t)(e + 8) == fn) {
        uint64_t target = *(uint64_t *)(uintptr_t)e;
        Dl_info di;
        if (dladdr((void *)(uintptr_t)target, &di) && di.dli_sname)
          fprintf(stderr, "dyncall[%d] %s\n", i, di.dli_sname);
        else
          fprintf(stderr, "dyncall[%d] target=%llx\n", i, (unsigned long long)target);
        break;
      }
    }
  }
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

static const char *special_name_of(uint64_t code) {
  switch (code) {
  case SP_PRINTF: return "printf";
  case SP_FPRINTF: return "fprintf";
  case SP_SNPRINTF: return "snprintf";
  case SP_SPRINTF: return "sprintf";
  case SP_EXIT: return "exit";
  case SP_PTHREAD_CREATE: return "pthread_create";
  case SP_PTHREAD_JOIN: return "pthread_join";
  case SP_FFLUSH: return "fflush";
  case SP_FPUTS: return "fputs";
  case SP_FPUTC: return "fputc";
  case SP_FWRITE: return "fwrite";
  case SP_VK_CREATE_INSTANCE: return "vkCreateInstance";
  case SP_CLOCK_GETTIME: return "clock_gettime";
  case SP_GL_READ_PIXELS: return "glReadPixels";
  case SP_XSTAT: return "__xstat";
  case SP_LXSTAT: return "__lxstat";
  case SP_SSCANF: return "sscanf";
  case SP_FSCANF: return "fscanf";
  case SP_SINCOS: return "sincos";
  case SP_CXA_ATEXIT: return "__cxa_atexit";
  case SP_CXA_FINALIZE: return "__cxa_finalize";
  case SP_ERRNO_LOC: return "__errno_location";
  default: return "?";
  }
}

#endif
