// Shared freestanding I/O + formatting for lysis Gate-1 benchmarks.
// Built two ways from the same source:
//   x86-64 Linux static ELF: -DLYSIS_FREESTANDING -nostdlib (raw syscalls, _start)
//   native ARM64 (macOS):    normal compile with libc, main()
// Both builds emit byte-identical output so the runner can compare checksums.
#ifndef LYSIS_BENCH_IO_H
#define LYSIS_BENCH_IO_H

typedef unsigned char u8;
typedef unsigned int u32;
typedef unsigned long long u64;
typedef long long i64;

#ifdef LYSIS_FREESTANDING
#if defined(__x86_64__)
static inline i64 bench_sys3(i64 n, i64 a, i64 b, i64 c) {
    i64 r;
    __asm__ volatile("syscall"
                     : "=a"(r)
                     : "a"(n), "D"(a), "S"(b), "d"(c)
                     : "rcx", "r11", "memory");
    return r;
}
static long bench_write(int fd, const void *buf, u64 len) {
    return (long)bench_sys3(1, (i64)fd, (i64)(unsigned long)buf, (i64)len);
}
static void bench_exit(int code) {
    bench_sys3(60, (i64)code, 0, 0);
    for (;;) {
    }
}
#elif defined(__aarch64__)
static inline i64 bench_sys3(i64 n, i64 a, i64 b, i64 c) {
    register i64 x0 __asm__("x0") = n;
    register i64 x1 __asm__("x1") = a;
    register i64 x2 __asm__("x2") = b;
    register i64 x3 __asm__("x3") = c;
    __asm__ volatile("svc #0" : "+r"(x0) : "r"(x1), "r"(x2), "r"(x3) : "memory");
    return x0;
}
static long bench_write(int fd, const void *buf, u64 len) {
    return (long)bench_sys3(64, (i64)fd, (i64)(unsigned long)buf, (i64)len);
}
static void bench_exit(int code) {
    bench_sys3(93, (i64)code, 0, 0);
    for (;;) {
    }
}
#else
#error "unsupported freestanding target"
#endif
#define BENCH_ENTRY                    \
    int bench_main(void);              \
    void _start(void) { bench_exit(bench_main()); }
#else
#include <unistd.h>
static long bench_write(int fd, const void *buf, u64 len) {
    return (long)write(fd, buf, (unsigned long)len);
}
static void bench_exit(int code) {
    _exit(code);
}
#define BENCH_ENTRY int main(void) { return bench_main(); }
#endif

static void out_bytes(const char *s, u64 n) {
    bench_write(1, s, n);
}

static void out_str(const char *s) {
    u64 n = 0;
    while (s[n] != 0) {
        n++;
    }
    out_bytes(s, n);
}

static void out_u64(u64 v) {
    char buf[24];
    int i = 0;
    if (v == 0) {
        buf[i++] = '0';
    } else {
        char tmp[24];
        int j = 0;
        while (v > 0) {
            tmp[j++] = (char)('0' + (v % 10));
            v /= 10;
        }
        while (j > 0) {
            buf[i++] = tmp[--j];
        }
    }
    out_bytes(buf, (u64)i);
}

static void out_hex32(u32 v) {
    static const char digs[] = "0123456789abcdef";
    char buf[8];
    int i = 0;
    while (i < 8) {
        int shift = (7 - i) * 4;
        buf[i] = digs[(v >> shift) & 0xF];
        i++;
    }
    out_bytes(buf, 8);
}

// FNV-1a 64-bit checksum over any benchmark output buffer.
static u64 fnv1a64(const u8 *p, u64 n) {
    u64 h = 1469598103934665603ULL;
    u64 i = 0;
    while (i < n) {
        h ^= (u64)p[i];
        h *= 1099511628211ULL;
        i++;
    }
    return h;
}

#endif
