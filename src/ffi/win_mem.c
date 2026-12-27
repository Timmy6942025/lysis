// Host glue for the Win32/NT subsystem (W1-14).
// Raw guest-memory access, atomics, time and host file I/O. All raw pointer work for the
// Win32 seam lives here so the Blood implementation never needs std.Unsafe.
#include <stdint.h>
#include <stddef.h>
#include <string.h>
#include <time.h>
#include <errno.h>
#include <stdlib.h>
#include <stdio.h>
#ifdef _WIN32
#include <windows.h>
#include <io.h>
#include <direct.h>
#include <fcntl.h>
#include <sys/stat.h>
#else
#include <unistd.h>
#include <fcntl.h>
#include <sched.h>
#include <sys/mman.h>
#include <pthread.h>
#include <sys/stat.h>
#endif
#include "arm64_baseline.h"

uint8_t lysis_wm_load8(uint64_t a) { uint8_t v; memcpy(&v, (const void *)a, 1); return v; }
uint16_t lysis_wm_load16(uint64_t a) { uint16_t v; memcpy(&v, (const void *)a, 2); return v; }
uint32_t lysis_wm_load32(uint64_t a) { uint32_t v; memcpy(&v, (const void *)a, 4); return v; }
uint64_t lysis_wm_load64(uint64_t a) { uint64_t v; memcpy(&v, (const void *)a, 8); return v; }
void lysis_wm_store8(uint64_t a, uint8_t v) { memcpy((void *)a, &v, 1); }
void lysis_wm_store16(uint64_t a, uint16_t v) { memcpy((void *)a, &v, 2); }
void lysis_wm_store32(uint64_t a, uint32_t v) { memcpy((void *)a, &v, 4); }
void lysis_wm_store64(uint64_t a, uint64_t v) { memcpy((void *)a, &v, 8); }
void lysis_wm_copy(uint64_t d, uint64_t s, uint64_t n) { memmove((void *)d, (const void *)s, (size_t)n); }
void lysis_wm_fill(uint64_t d, uint8_t v, uint64_t n) { memset((void *)d, v, (size_t)n); }
int32_t lysis_wm_compare(uint64_t a, uint64_t b, uint64_t n) { return (int32_t)memcmp((const void *)a, (const void *)b, (size_t)n); }

// Atomics on guest addresses (strongly ordered: seq_cst).
LYSIS_ARM64_BASELINE uint32_t lysis_wm_ld32(uint64_t a) { return __atomic_load_n((const uint32_t *)a, __ATOMIC_SEQ_CST); }
LYSIS_ARM64_BASELINE void lysis_wm_st32(uint64_t a, uint32_t v) { __atomic_store_n((uint32_t *)a, v, __ATOMIC_SEQ_CST); }
LYSIS_ARM64_BASELINE uint32_t lysis_wm_cas32(uint64_t a, uint32_t e, uint32_t d) { __atomic_compare_exchange_n((uint32_t *)a, &e, d, 0, __ATOMIC_SEQ_CST, __ATOMIC_SEQ_CST); return e; }
LYSIS_ARM64_BASELINE uint32_t lysis_wm_xchg32(uint64_t a, uint32_t v) { return __atomic_exchange_n((uint32_t *)a, v, __ATOMIC_SEQ_CST); }
LYSIS_ARM64_BASELINE uint32_t lysis_wm_fadd32(uint64_t a, uint32_t v) { return __atomic_fetch_add((uint32_t *)a, v, __ATOMIC_SEQ_CST); }
LYSIS_ARM64_BASELINE uint64_t lysis_wm_ld64(uint64_t a) { return __atomic_load_n((const uint64_t *)a, __ATOMIC_SEQ_CST); }
LYSIS_ARM64_BASELINE void lysis_wm_st64(uint64_t a, uint64_t v) { __atomic_store_n((uint64_t *)a, v, __ATOMIC_SEQ_CST); }
LYSIS_ARM64_BASELINE uint64_t lysis_wm_cas64(uint64_t a, uint64_t e, uint64_t d) { __atomic_compare_exchange_n((uint64_t *)a, &e, d, 0, __ATOMIC_SEQ_CST, __ATOMIC_SEQ_CST); return e; }
LYSIS_ARM64_BASELINE uint64_t lysis_wm_xchg64(uint64_t a, uint64_t v) { return __atomic_exchange_n((uint64_t *)a, v, __ATOMIC_SEQ_CST); }
LYSIS_ARM64_BASELINE uint64_t lysis_wm_fadd64(uint64_t a, uint64_t v) { return __atomic_fetch_add((uint64_t *)a, v, __ATOMIC_SEQ_CST); }
LYSIS_ARM64_BASELINE void lysis_wm_fence(void) { __atomic_thread_fence(__ATOMIC_SEQ_CST); }

uint64_t lysis_wm_now_ns(void) {
#ifdef _WIN32
    LARGE_INTEGER f, c;
    QueryPerformanceFrequency(&f);
    QueryPerformanceCounter(&c);
    if (f.QuadPart == 0) return 0;
    uint64_t sec = (uint64_t)(c.QuadPart / f.QuadPart);
    uint64_t rem = (uint64_t)(c.QuadPart % f.QuadPart);
    return sec * 1000000000ull + (rem * 1000000000ull) / (uint64_t)f.QuadPart;
#else
    struct timespec ts;
    clock_gettime(CLOCK_MONOTONIC, &ts);
    return (uint64_t)ts.tv_sec * 1000000000ull + (uint64_t)ts.tv_nsec;
#endif
}
void lysis_wm_sleep_ns(uint64_t ns) {
#ifdef _WIN32
    uint64_t ms = (ns + 999999ull) / 1000000ull;
    while (ms > 0) {
        DWORD chunk = ms > 0x7fffffffull ? 0x7fffffffu : (DWORD)ms;
        Sleep(chunk);
        ms -= chunk;
    }
#else
    struct timespec ts;
    ts.tv_sec = (time_t)(ns / 1000000000ull);
    ts.tv_nsec = (long)(ns % 1000000000ull);
    nanosleep(&ts, NULL);
#endif
}
void lysis_wm_yield(void) {
#ifdef _WIN32
    SwitchToThread();
#else
    sched_yield();
#endif
}
uint64_t lysis_wm_thread_id(void) {
#ifdef _WIN32
    return (uint64_t)GetCurrentThreadId();
#else
    uint64_t v = 0;
    pthread_t t = pthread_self();
    memcpy(&v, &t, sizeof(t) < sizeof(v) ? sizeof(t) : sizeof(v));
    return v;
#endif
}

// Host file I/O. `flags` uses our own translation: bit0 read, bit1 write, bit2 create,
// bit3 truncate, bit4 append. Windows-style backslash separators are accepted.
static const char *wm_path(uint64_t path, char *buf, size_t cap) {
    const char *in = (const char *)path;
    size_t i = 0;
    while (in[i] && i + 1 < cap) { buf[i] = in[i] == '\\' ? '/' : in[i]; i++; }
    buf[i] = 0;
    return buf;
}
int32_t lysis_wm_open(uint64_t path, int32_t flags) {
    int f = 0;
#ifdef _WIN32
    f |= _O_BINARY;
    if ((flags & 1) && !(flags & 2)) f |= _O_RDONLY;
    if (flags & 2) f |= _O_RDWR;
    if (flags & 4) f |= _O_CREAT;
    if (flags & 8) f |= _O_TRUNC;
    if (flags & 16) f |= _O_APPEND;
    char buf[1024];
    return (int32_t)_open(wm_path(path, buf, sizeof(buf)), f, _S_IREAD | _S_IWRITE);
#else
    if (flags & 1) f |= O_RDONLY;
    if (flags & 2) f |= O_RDWR;
    if (flags & 4) f |= O_CREAT;
    if (flags & 8) f |= O_TRUNC;
    if (flags & 16) f |= O_APPEND;
    char buf[1024];
    return (int32_t)open(wm_path(path, buf, sizeof(buf)), f, 0644);
#endif
}
int64_t lysis_wm_read(int32_t fd, uint64_t buf, uint64_t n) {
#ifdef _WIN32
    unsigned int chunk = n > 0x7fffffffu ? 0x7fffffffu : (unsigned int)n;
    return (int64_t)_read(fd, (void *)buf, chunk);
#else
    return (int64_t)read(fd, (void *)buf, (size_t)n);
#endif
}
int64_t lysis_wm_write(int32_t fd, uint64_t buf, uint64_t n) {
#ifdef _WIN32
    unsigned int chunk = n > 0x7fffffffu ? 0x7fffffffu : (unsigned int)n;
    return (int64_t)_write(fd, (const void *)buf, chunk);
#else
    return (int64_t)write(fd, (const void *)buf, (size_t)n);
#endif
}
int32_t lysis_wm_close(int32_t fd) {
#ifdef _WIN32
    return (int32_t)_close(fd);
#else
    return (int32_t)close(fd);
#endif
}
int64_t lysis_wm_lseek(int32_t fd, int64_t off, int32_t whence) {
#ifdef _WIN32
    return (int64_t)_lseeki64(fd, off, whence);
#else
    return (int64_t)lseek(fd, (off_t)off, whence);
#endif
}
int32_t lysis_wm_open_raw(uint64_t path) {
    char buf[1024];
#ifdef _WIN32
    return (int32_t)_open(wm_path(path, buf, sizeof(buf)), _O_RDONLY | _O_BINARY, 0);
#else
    return (int32_t)open(wm_path(path, buf, sizeof(buf)), O_RDONLY, 0);
#endif
}
int64_t lysis_wm_file_size(int32_t fd) {
#ifdef _WIN32
    int64_t cur = _lseeki64(fd, 0, SEEK_CUR);
    int64_t end = _lseeki64(fd, 0, SEEK_END);
    _lseeki64(fd, cur, SEEK_SET);
    return end;
#else
    off_t cur = lseek(fd, 0, SEEK_CUR);
    off_t end = lseek(fd, 0, SEEK_END);
    lseek(fd, cur, SEEK_SET);
    return (int64_t)end;
#endif
}

int32_t lysis_wm_mkdir(uint64_t path) {
    if (!path) return 0;
    char buf[1024];
    wm_path(path, buf, sizeof(buf));
    for (char *p = buf + 1; *p; p++) {
        if (*p != '/') continue;
        *p = 0;
#ifdef _WIN32
        _mkdir(buf);
#else
        mkdir(buf, 0755);
#endif
        *p = '/';
    }
#ifdef _WIN32
    if (_mkdir(buf) == 0) return 1;
#else
    if (mkdir(buf, 0755) == 0) return 1;
#endif
    return errno == EEXIST ? 1 : 0;
}

uint64_t lysis_wm_getenv(uint64_t name) {
    if (!name) return 0;
    const char *v = getenv((const char *)name);
    if (v) return (uint64_t)(uintptr_t)v;
    if (strcmp((const char *)name, "APPDATA") == 0) {
        static char buf[512];
#if defined(__linux__)
        const char *xdg = getenv("XDG_CONFIG_HOME");
        const char *home = getenv("HOME");
        if (xdg && *xdg) snprintf(buf, sizeof(buf), "%s/lysis", xdg);
        else snprintf(buf, sizeof(buf), "%s/.config/lysis", (home && *home) ? home : "/tmp");
#else
        const char *home = getenv("HOME");
        if (!home) home = "/tmp";
        snprintf(buf, sizeof(buf), "%s/.lysis-appdata", home);
#endif
        return (uint64_t)(uintptr_t)buf;
    }
    return 0;
}

// HostMem compatibility: route through the host abstraction instead of raw mmap/munmap.
extern uint64_t lysis_host_anon_map(uint64_t hint, uint64_t len, int32_t prot);
extern int32_t lysis_host_munmap(uint64_t addr, uint64_t len);
uint64_t lysis_wm_host_mmap(uint64_t addr, uint64_t len, int32_t prot, int32_t flags, int32_t fd, int64_t off) {
    (void)flags; (void)fd; (void)off;
    return lysis_host_anon_map(addr, len, prot);
}
int32_t lysis_wm_host_munmap(uint64_t addr, uint64_t len) {
    return lysis_host_munmap(addr, len);
}
