// rt.h — tiny freestanding runtime for lysis x86-64 test kernels.
// No libc headers, no libc calls: raw syscalls only.
// Compiles for: x86-64 macOS Mach-O (Rosetta), x86-64 Linux ELF, arm64 macOS native,
// arm64 Linux (aarch64) native.  Entry symbol is `_start` (asm `__start` on Mach-O).
//
// Include this header in every kernel.  A kernel implements `int rt_main(void)`
// (return value becomes the process exit code).  Output is buffered and flushed
// on exit.
#ifndef LYSIS_RT_H
#define LYSIS_RT_H

typedef unsigned char u8;
typedef signed char i8;
typedef unsigned short u16;
typedef signed short i16;
typedef unsigned int u32;
typedef signed int i32;
typedef unsigned long long u64;
typedef signed long long i64;
typedef u64 usize;

#define RT_NULL ((void *)0)

#if defined(__APPLE__) && defined(__x86_64__)
static inline long rt_sys3(long n, long a, long b, long c) {
  long r;
  __asm__ volatile("syscall" : "=a"(r) : "a"(n), "D"(a), "S"(b), "d"(c) : "rcx", "r11", "memory");
  return r;
}
static inline long rt_sys1(long n, long a) {
  long r;
  __asm__ volatile("syscall" : "=a"(r) : "a"(n), "D"(a) : "rcx", "r11", "memory");
  return r;
}
#define RT_SYS_WRITE 0x2000004L
#define RT_SYS_EXIT 0x2000001L
#elif defined(__APPLE__) && (defined(__aarch64__) || defined(__arm64__))
static inline long rt_sys3(long n, long a, long b, long c) {
  register long x16 __asm__("x16") = n;
  register long x0 __asm__("x0") = a;
  register long x1 __asm__("x1") = b;
  register long x2 __asm__("x2") = c;
  __asm__ volatile("svc #0x80" : "+r"(x0) : "r"(x16), "r"(x1), "r"(x2) : "memory");
  return x0;
}
static inline long rt_sys1(long n, long a) {
  register long x16 __asm__("x16") = n;
  register long x0 __asm__("x0") = a;
  __asm__ volatile("svc #0x80" : "+r"(x0) : "r"(x16) : "memory");
  return x0;
}
#define RT_SYS_WRITE 4L
#define RT_SYS_EXIT 1L
#elif defined(__linux__) && defined(__x86_64__)
static inline long rt_sys3(long n, long a, long b, long c) {
  long r;
  __asm__ volatile("syscall" : "=a"(r) : "a"(n), "D"(a), "S"(b), "d"(c) : "rcx", "r11", "memory");
  return r;
}
static inline long rt_sys1(long n, long a) {
  long r;
  __asm__ volatile("syscall" : "=a"(r) : "a"(n), "D"(a) : "rcx", "r11", "memory");
  return r;
}
#define RT_SYS_WRITE 1L
#define RT_SYS_EXIT 60L
#elif defined(__linux__) && defined(__aarch64__)
static inline long rt_sys3(long n, long a, long b, long c) {
  register long x8 __asm__("x8") = n;
  register long x0 __asm__("x0") = a;
  register long x1 __asm__("x1") = b;
  register long x2 __asm__("x2") = c;
  __asm__ volatile("svc #0" : "+r"(x0) : "r"(x8), "r"(x1), "r"(x2) : "memory");
  return x0;
}
static inline long rt_sys1(long n, long a) {
  register long x8 __asm__("x8") = n;
  register long x0 __asm__("x0") = a;
  __asm__ volatile("svc #0" : "+r"(x0) : "r"(x8) : "memory");
  return x0;
}
#define RT_SYS_WRITE 64L
#define RT_SYS_EXIT 93L
#else
#error "rt.h: unsupported target"
#endif

static char rt_buf[8192];
static usize rt_buf_len;

static void rt_flush(void) {
  usize off = 0;
  while (off < rt_buf_len) {
    long w = rt_sys3(RT_SYS_WRITE, 1, (long)(rt_buf + off), (long)(rt_buf_len - off));
    if (w <= 0) break;
    off += (usize)w;
  }
  rt_buf_len = 0;
}

static void rt_exit(int code) {
  rt_flush();
  rt_sys1(RT_SYS_EXIT, code);
  for (;;) {}
}

static void rt_putc(char c) {
  if (rt_buf_len == sizeof(rt_buf)) rt_flush();
  rt_buf[rt_buf_len++] = c;
}

static void rt_puts(const char *s) {
  while (*s) rt_putc(*s++);
}

static void rt_put_u64(u64 v) {
  char tmp[24];
  int n = 0;
  if (v == 0) { rt_putc('0'); return; }
  while (v) { tmp[n++] = (char)('0' + (v % 10)); v /= 10; }
  while (n) rt_putc(tmp[--n]);
}

static void rt_put_i64(i64 v) {
  if (v < 0) { rt_putc('-'); rt_put_u64((u64)(-(v + 1)) + 1); }
  else rt_put_u64((u64)v);
}

// Lowercase hex, zero-padded to `digits` (1..16).
static void rt_put_hex(u64 v, int digits) {
  static const char hx[] = "0123456789abcdef";
  for (int i = digits - 1; i >= 0; i--) rt_putc(hx[(v >> (4 * i)) & 0xf]);
}

// One result line: `name=000000000000002a\n` (16 hex digits).
static void rt_hex(const char *name, u64 v) {
  rt_puts(name);
  rt_putc('=');
  rt_put_hex(v, 16);
  rt_putc('\n');
}

// Decimal line: `name=1234\n`.
static void rt_dec(const char *name, u64 v) {
  rt_puts(name);
  rt_putc('=');
  rt_put_u64(v);
  rt_putc('\n');
}

static void rt_dec_i(const char *name, i64 v) {
  rt_puts(name);
  rt_putc('=');
  rt_put_i64(v);
  rt_putc('\n');
}

// Raw hex value, no name: `00000000deadbeef\n`.
static void rt_hexln(u64 v) { rt_put_hex(v, 16); rt_putc('\n'); }

#ifdef __x86_64__
// EFLAGS capture (RFLAGS masked to CF PF AF ZF SF DF OF).
#define RT_FLAG_MASK 0x0cd5ULL
static inline u64 rt_rflags(void) {
  u64 f;
  __asm__ volatile("pushfq; pop %0" : "=r"(f));
  return f;
}
static inline void rt_set_rflags(u64 f) {
  __asm__ volatile("push %0; popfq" : : "r"(f) : "cc");
}
// Prints the flag bits of the current RFLAGS without disturbing them.
static void rt_flags(const char *name) {
  rt_puts(name);
  rt_putc('=');
  rt_put_hex(rt_rflags() & RT_FLAG_MASK, 4);
  rt_putc('\n');
}
// Captures flags after a comparator expression: pass the RFLAGS value.
static void rt_flags_v(const char *name, u64 rflags) {
  rt_puts(name);
  rt_putc('=');
  rt_put_hex(rflags & RT_FLAG_MASK, 4);
  rt_putc('\n');
}
#endif

#ifdef RT_FREESTANDING
// -nostdlib builds: satisfy compiler-emitted mem* calls.
__attribute__((weak)) void *memcpy(void *d, const void *s, usize n) {
  u8 *dd = (u8 *)d; const u8 *ss = (const u8 *)s;
  for (usize i = 0; i < n; i++) dd[i] = ss[i];
  return d;
}
__attribute__((weak)) void *memset(void *d, int c, usize n) {
  u8 *dd = (u8 *)d;
  for (usize i = 0; i < n; i++) dd[i] = (u8)c;
  return d;
}
__attribute__((weak)) int memcmp(const void *a, const void *b, usize n) {
  const u8 *x = (const u8 *)a, *y = (const u8 *)b;
  for (usize i = 0; i < n; i++) if (x[i] != y[i]) return (int)x[i] - (int)y[i];
  return 0;
}
#endif

#if defined(__linux__) && defined(__x86_64__) && defined(__PIE__)
// Static PIE (-pie -nostdlib): there is no crt to self-relocate, so apply the
// DT_RELA R_X86_64_RELATIVE entries before any data pointer is dereferenced.
// Assigning base+addend is idempotent, so a loader that already applied them is fine.
// The program headers are read directly from the ELF header (the GOT itself is
// one of the relocations, so _DYNAMIC cannot be used before relocating).
extern const char __ehdr_start[];
static void rt_pie_relocate(void) {
  unsigned long base_addr;
  __asm__ volatile("leaq __ehdr_start(%%rip), %0" : "=r"(base_addr));
  const unsigned char *base = (const unsigned char *)base_addr;
  unsigned long phoff = *(const unsigned long *)(base + 32);
  unsigned short phentsize = *(const unsigned short *)(base + 54);
  unsigned short phnum = *(const unsigned short *)(base + 56);
  unsigned long rela = 0, relasz = 0, relaent = 24;
  for (unsigned short i = 0; i < phnum; i++) {
    const unsigned char *ph = base + phoff + (unsigned long)i * phentsize;
    if (*(const unsigned int *)ph != 2) continue; /* PT_DYNAMIC */
    unsigned long dyn_vaddr = *(const unsigned long *)(ph + 16);
    unsigned long dyn_sz = *(const unsigned long *)(ph + 32);
    const unsigned long *dyn = (const unsigned long *)(base + dyn_vaddr);
    for (unsigned long off = 0; off + 16 <= dyn_sz; off += 16) {
      unsigned long tag = dyn[off / 8];
      unsigned long val = dyn[off / 8 + 1];
      if (tag == 0) break;
      if (tag == 7) rela = val;
      else if (tag == 8) relasz = val;
      else if (tag == 9) relaent = val;
    }
    break;
  }
  if (!rela || relasz < 24) return;
  if (relaent < 24) relaent = 24;
  for (unsigned long off = 0; off + 24 <= relasz; off += relaent) {
    const unsigned long *e = (const unsigned long *)(base + rela + off);
    unsigned long r_offset = e[0];
    unsigned long rtype = e[1] & 0xffffffffUL;
    unsigned long r_addend = e[2];
    if (rtype == 8 || rtype == 1)
      *(volatile unsigned long *)(base + r_offset) = (unsigned long)base + r_addend;
  }
}
#endif

#if !defined(RT_NO_START)
int rt_main(void);
#if defined(__x86_64__)
// The Linux kernel enters _start with the ABI stack alignment unknown (rsp%16==0);
// and the SysV ABI wants rsp%16==8 at function entry. Realign before calling C.
__attribute__((force_align_arg_pointer)) void _start(void) {
#if defined(__linux__) && defined(__PIE__)
  rt_pie_relocate();
#endif
  rt_exit(rt_main());
}
#else
void _start(void) { rt_exit(rt_main()); }
#endif
#endif

#endif // LYSIS_RT_H
