// Host platform abstraction for JIT memory / W^X / icache / anon mapping / HWCAP.
// macOS arm64: MAP_JIT + pthread_jit_write_protect_np.
// Linux arm64:  RWX anon mapping + __builtin___clear_cache.
// Windows arm64: VirtualAlloc(PAGE_EXECUTE_READWRITE) + FlushInstructionCache.
#if defined(__linux__)
#define _GNU_SOURCE 1
#elif defined(__APPLE__)
#define _DARWIN_C_SOURCE 1
#define _XOPEN_SOURCE 700
#endif
#include <stdint.h>
#include <errno.h>
#ifndef _WIN32
#include <signal.h>
#include <ucontext.h>
#endif
#include <stdio.h>
#include <stddef.h>
#include <string.h>
#include <stdlib.h>
#ifndef _WIN32
#include <fcntl.h>
#include <dlfcn.h>
#endif

#include "arm64_baseline.h"

#ifdef _WIN32
#include <windows.h>
#include <tlhelp32.h>
#else
#include <sys/mman.h>
#include <sys/stat.h>
#include <unistd.h>
#include <time.h>
#ifdef __APPLE__
#include <pthread.h>
#include <libkern/OSCacheControl.h>
#include <libproc.h>
#endif
#ifdef __linux__
#include <sys/auxv.h>
#include <fcntl.h>
#include <dirent.h>
#include <sys/random.h>
#include <sys/syscall.h>
#include <sys/sysmacros.h>
#include <linux/futex.h>
#endif
#endif

#ifndef PROT_READ
#define PROT_READ 1
#endif
#ifndef PROT_WRITE
#define PROT_WRITE 2
#endif
#ifndef PROT_EXEC
#define PROT_EXEC 4
#endif

#define LYSIS_MAP_FAILED ((uint64_t)-1)

#define LYSIS_UNALIGN_ARENA_MAX 64
#define LYSIS_UNALIGN_ARENA_BYTES (64u * 1024u)

typedef struct {
    uint32_t state; // 0 empty, 1 claiming, 2 ready
    uint64_t base;
    uint64_t len;
    uint64_t next;  // atomic byte offset
} LysisUnalignArena;

static LysisUnalignArena g_unalign_arenas[LYSIS_UNALIGN_ARENA_MAX];

LYSIS_ARM64_BASELINE static void lysis_unalign_register_arena(uint64_t base, uint64_t len) {
    for (int i = 0; i < LYSIS_UNALIGN_ARENA_MAX; i++) {
        uint32_t expected = 0;
        if (__atomic_compare_exchange_n(&g_unalign_arenas[i].state, &expected, 1, 0, __ATOMIC_ACQ_REL, __ATOMIC_ACQUIRE)) {
            g_unalign_arenas[i].base = base;
            g_unalign_arenas[i].len = len;
            __atomic_store_n(&g_unalign_arenas[i].next, 0, __ATOMIC_RELAXED);
            __atomic_store_n(&g_unalign_arenas[i].state, 2, __ATOMIC_RELEASE);
            return;
        }
    }
}

uint64_t lysis_host_jit_alloc(uint64_t len) {
    uint64_t total = len + LYSIS_UNALIGN_ARENA_BYTES;
#ifdef _WIN32
    void *p = VirtualAlloc(NULL, (SIZE_T)total, MEM_COMMIT | MEM_RESERVE, PAGE_READWRITE);
    if (!p) return LYSIS_MAP_FAILED;
    DWORD oldp = 0;
    if (!VirtualProtect(p, (SIZE_T)len, PAGE_EXECUTE_READ, &oldp)) {
        VirtualFree(p, 0, MEM_RELEASE);
        return LYSIS_MAP_FAILED;
    }
    VirtualProtect((uint8_t *)p + len, (SIZE_T)LYSIS_UNALIGN_ARENA_BYTES, PAGE_READWRITE, &oldp);
    FlushInstructionCache(GetCurrentProcess(), p, (SIZE_T)len);
    lysis_unalign_register_arena((uint64_t)(uintptr_t)p + len, LYSIS_UNALIGN_ARENA_BYTES);
    return (uint64_t)(uintptr_t)p;
#elif defined(__APPLE__)
    void *p = mmap(NULL, (size_t)total, PROT_READ | PROT_WRITE | PROT_EXEC,
                   MAP_PRIVATE | MAP_ANONYMOUS | MAP_JIT, -1, 0);
    if (p == MAP_FAILED) return LYSIS_MAP_FAILED;
    lysis_unalign_register_arena((uint64_t)(uintptr_t)p + len, LYSIS_UNALIGN_ARENA_BYTES);
    return (uint64_t)(uintptr_t)p;
#else
    void *p = mmap(NULL, (size_t)total, PROT_READ | PROT_WRITE | PROT_EXEC,
                   MAP_PRIVATE | MAP_ANONYMOUS, -1, 0);
    if (p == MAP_FAILED) {
        p = mmap(NULL, (size_t)total, PROT_READ | PROT_WRITE,
                 MAP_PRIVATE | MAP_ANONYMOUS, -1, 0);
        if (p == MAP_FAILED) return LYSIS_MAP_FAILED;
    }
    lysis_unalign_register_arena((uint64_t)(uintptr_t)p + len, LYSIS_UNALIGN_ARENA_BYTES);
    return (uint64_t)(uintptr_t)p;
#endif
}

uint64_t lysis_host_anon_map(uint64_t hint, uint64_t len, int32_t prot) {
#ifdef _WIN32
    DWORD fl = PAGE_READWRITE;
    if ((prot & PROT_READ) && !(prot & PROT_WRITE)) fl = PAGE_READONLY;
    if (prot & PROT_EXEC) fl = (prot & PROT_WRITE) ? PAGE_EXECUTE_READWRITE : PAGE_EXECUTE_READ;
    void *p = hint ? VirtualAlloc((LPVOID)(uintptr_t)hint, (SIZE_T)len,
                                  MEM_COMMIT | MEM_RESERVE, fl) : NULL;
    if (!p) p = VirtualAlloc(NULL, (SIZE_T)len, MEM_COMMIT | MEM_RESERVE, fl);
    return p ? (uint64_t)(uintptr_t)p : LYSIS_MAP_FAILED;
#else
    int p = prot & (PROT_READ | PROT_WRITE | PROT_EXEC);
    if (p == 0) p = PROT_READ | PROT_WRITE;
    void *r = mmap((void *)(uintptr_t)hint, (size_t)len, p,
                   MAP_PRIVATE | MAP_ANONYMOUS, -1, 0);
    return r == MAP_FAILED ? LYSIS_MAP_FAILED : (uint64_t)(uintptr_t)r;
#endif
}

uint64_t lysis_host_map_fixed(uint64_t addr, uint64_t len, int32_t prot) {
#ifdef _WIN32
    DWORD fl = PAGE_READWRITE;
    if ((prot & PROT_READ) && !(prot & PROT_WRITE)) fl = PAGE_READONLY;
    if (prot & PROT_EXEC) fl = (prot & PROT_WRITE) ? PAGE_EXECUTE_READWRITE : PAGE_EXECUTE_READ;
    void *p = VirtualAlloc((LPVOID)(uintptr_t)addr, (SIZE_T)len,
                           MEM_COMMIT | MEM_RESERVE, fl);
    if (!p || (uint64_t)(uintptr_t)p != addr) {
        if (p) VirtualFree(p, 0, MEM_RELEASE);
        return LYSIS_MAP_FAILED;
    }
    return addr;
#else
    int p = prot & (PROT_READ | PROT_WRITE | PROT_EXEC);
    if (p == 0) p = PROT_READ | PROT_WRITE;
    void *r = mmap((void *)(uintptr_t)addr, (size_t)len, p,
                   MAP_PRIVATE | MAP_ANONYMOUS | MAP_FIXED, -1, 0);
    return r == MAP_FAILED ? LYSIS_MAP_FAILED : (uint64_t)(uintptr_t)r;
#endif
}

int32_t lysis_host_munmap(uint64_t addr, uint64_t len) {
#ifdef _WIN32
    return VirtualFree((LPVOID)(uintptr_t)addr, 0, MEM_RELEASE) ? 0 : -1;
#else
    return munmap((void *)(uintptr_t)addr, (size_t)len);
#endif
}

uint64_t lysis_host_page_size(void) {
#ifdef _WIN32
    SYSTEM_INFO si;
    GetSystemInfo(&si);
    return si.dwPageSize ? (uint64_t)si.dwPageSize : 4096;
#else
    long ps = sysconf(_SC_PAGESIZE);
    return ps > 0 ? (uint64_t)ps : 16384;
#endif
}

int32_t lysis_host_os(void) {
#ifdef __APPLE__
    return 1;
#elif defined(__linux__)
    return 2;
#elif defined(_WIN32)
    return 3;
#else
    return 0;
#endif
}

void lysis_host_jit_writable(uint64_t addr, uint64_t len) {
#ifdef __APPLE__
    (void)addr; (void)len;
    pthread_jit_write_protect_np(0);
#elif defined(_WIN32)
    DWORD oldp = 0;
    VirtualProtect((LPVOID)(uintptr_t)addr, (SIZE_T)len, PAGE_READWRITE, &oldp);
#else
    if (mprotect((void *)(uintptr_t)addr, (size_t)len, PROT_READ | PROT_WRITE) != 0) {
        /* best effort */
    }
#endif
}

void lysis_host_jit_executable(uint64_t addr, uint64_t len) {
#ifdef __APPLE__
    (void)addr; (void)len;
    pthread_jit_write_protect_np(1);
#elif defined(_WIN32)
    DWORD oldp = 0;
    VirtualProtect((LPVOID)(uintptr_t)addr, (SIZE_T)len, PAGE_EXECUTE_READ, &oldp);
    FlushInstructionCache(GetCurrentProcess(), (LPCVOID)(uintptr_t)addr, (SIZE_T)len);
#else
    __builtin___clear_cache((char *)(uintptr_t)addr, (char *)(uintptr_t)(addr + len));
    if (mprotect((void *)(uintptr_t)addr, (size_t)len, PROT_READ | PROT_EXEC) != 0) {
        /* best effort */
    }
#endif
}

void lysis_host_icache_flush(uint64_t addr, uint64_t len) {
#ifdef __APPLE__
    sys_icache_invalidate((void *)(uintptr_t)addr, (size_t)len);
#elif defined(_WIN32)
    FlushInstructionCache(GetCurrentProcess(), (LPCVOID)(uintptr_t)addr, (SIZE_T)len);
#else
    __builtin___clear_cache((char *)(uintptr_t)addr, (char *)(uintptr_t)(addr + len));
#endif
}

void lysis_host_jit_copy(uint64_t addr, const uint8_t *src, uint64_t len) {
    lysis_host_jit_writable(addr, len);
    memcpy((void *)(uintptr_t)addr, src, (size_t)len);
    lysis_host_jit_executable(addr, len);
    lysis_host_icache_flush(addr, len);
}

void lysis_host_jit_patch_u32(uint64_t addr, uint32_t word) {
    lysis_host_jit_writable(addr, 4);
    *(volatile uint32_t *)(uintptr_t)addr = word;
    lysis_host_jit_executable(addr, 4);
    lysis_host_icache_flush(addr, 4);
}

uint64_t lysis_host_dlopen(const char *path, int32_t mode) {
#ifdef _WIN32
    (void)mode;
    return path ? (uint64_t)(uintptr_t)LoadLibraryA(path) : 0;
#else
    return (uint64_t)(uintptr_t)dlopen(path, mode);
#endif
}

uint64_t lysis_host_dlsym(uint64_t handle, const char *name) {
#ifdef _WIN32
    return (uint64_t)(uintptr_t)GetProcAddress((HMODULE)(uintptr_t)handle, name);
#else
    return (uint64_t)(uintptr_t)dlsym((void *)(uintptr_t)handle, name);
#endif
}

int64_t lysis_host_read_file(const uint8_t *path, uint64_t path_len, uint8_t *dst, uint64_t cap) {
#ifdef _WIN32
    (void)path; (void)path_len; (void)dst; (void)cap;
    return -1;
#else
    if (path_len == 0 || path_len >= 4096) return -1;
    char p[4096];
    memcpy(p, path, (size_t)path_len);
    p[path_len] = 0;
    int fd = open(p, O_RDONLY);
    if (fd < 0) return -1;
    uint64_t total = 0;
    while (total < cap) {
        ssize_t n = read(fd, dst + total, (size_t)(cap - total));
        if (n < 0) { close(fd); return -1; }
        if (n == 0) break;
        total += (uint64_t)n;
    }
    if (total == cap) {
        uint8_t extra;
        ssize_t n = read(fd, &extra, 1);
        if (n > 0) { close(fd); return -2; }
    }
    close(fd);
    return (int64_t)total;
#endif
}

int32_t lysis_host_random(uint64_t dst, uint64_t len) {
#if defined(__APPLE__)
    arc4random_buf((void *)(uintptr_t)dst, (size_t)len);
    return 1;
#elif defined(_WIN32)
    typedef LONG (WINAPI *bcrypt_gen_fn)(void *, unsigned char *, ULONG, ULONG);
    HMODULE hm = LoadLibraryA("bcrypt.dll");
    if (hm) {
        bcrypt_gen_fn gen = (bcrypt_gen_fn)(uintptr_t)GetProcAddress(hm, "BCryptGenRandom");
        if (gen && gen(NULL, (unsigned char *)(uintptr_t)dst, (ULONG)len, 2u) == 0) return 1;
        FreeLibrary(hm);
    }
    return 0;
#else
    return getentropy((void *)(uintptr_t)dst, (size_t)len) == 0 ? 1 : 0;
#endif
}

void lysis_host_read_bytes(uint64_t src, uint8_t *dst, uint64_t len) {
    memcpy(dst, (const void *)(uintptr_t)src, (size_t)len);
}

void lysis_host_copy(uint64_t dst, uint64_t src, uint64_t len) {
    memcpy((void *)(uintptr_t)dst, (const void *)(uintptr_t)src, (size_t)len);
}

void lysis_host_zero(uint64_t dst, uint64_t len) {
    memset((void *)(uintptr_t)dst, 0, (size_t)len);
}

void lysis_host_write_from_slice(uint64_t dst, const uint8_t *src, uint64_t src_len, uint64_t src_off, uint64_t len) {
    if (src_off > src_len || len > src_len - src_off) return;
    memcpy((void *)(uintptr_t)dst, src + src_off, (size_t)len);
}

int32_t lysis_host_has_lse(void) {
    if (getenv("LYSIS_FORCE_NO_LSE") && *getenv("LYSIS_FORCE_NO_LSE")) return 0;
#if defined(__aarch64__) && defined(__linux__)
    return (getauxval(AT_HWCAP) & (1UL << 8)) != 0;
#elif defined(__APPLE__) && defined(__aarch64__)
    return 1;
#elif defined(_WIN32)
#ifdef PF_ARM_V81_ATOMS_INSTRUCTION_AVAILABLE
    return IsProcessorFeaturePresent(PF_ARM_V81_ATOMS_INSTRUCTION_AVAILABLE) ? 1 : 0;
#else
    return 0;
#endif
#else
    return 0;
#endif
}

int32_t lysis_host_has_aes(void) {
#if defined(__aarch64__) && defined(__linux__)
    return (getauxval(AT_HWCAP) & (1UL << 3)) != 0;
#elif defined(__APPLE__) && defined(__aarch64__)
    return 1;
#elif defined(_WIN32)
#ifdef PF_ARM_V8_CRYPTO_INSTRUCTIONS_AVAILABLE
    return IsProcessorFeaturePresent(PF_ARM_V8_CRYPTO_INSTRUCTIONS_AVAILABLE) ? 1 : 0;
#else
    return 0;
#endif
#else
    return 0;
#endif
}

int32_t lysis_host_has_sha2(void) {
#if defined(__aarch64__) && defined(__linux__)
    return (getauxval(AT_HWCAP) & (1UL << 6)) != 0;
#elif defined(__APPLE__) && defined(__aarch64__)
    return 1;
#elif defined(_WIN32)
#ifdef PF_ARM_V8_CRYPTO_INSTRUCTIONS_AVAILABLE
    return IsProcessorFeaturePresent(PF_ARM_V8_CRYPTO_INSTRUCTIONS_AVAILABLE) ? 1 : 0;
#else
    return 0;
#endif
#else
    return 0;
#endif
}

// Host-neutral guest stat bridge: fills the 144-byte x86-64 Linux stat layout.
static void lysis_host_fill_guest_stat(uint8_t *dst, const struct stat *st) {
#ifdef _WIN32
    (void)dst; (void)st;
    return;
#else
    memset(dst, 0, 144);
    uint64_t dev = ((uint64_t)major(st->st_dev) << 8) | ((uint64_t)minor(st->st_dev) & 0xFFu) |
                   (((uint64_t)minor(st->st_dev) & ~0xFFu) << 12);
    uint64_t rdev = ((uint64_t)major(st->st_rdev) << 8) | ((uint64_t)minor(st->st_rdev) & 0xFFu) |
                    (((uint64_t)minor(st->st_rdev) & ~0xFFu) << 12);
    uint64_t ino = (uint64_t)st->st_ino;
    uint64_t nlink = (uint64_t)st->st_nlink;
    uint32_t mode = (uint32_t)st->st_mode;
    uint32_t uid = (uint32_t)st->st_uid;
    uint32_t gid = (uint32_t)st->st_gid;
    uint64_t size = (uint64_t)st->st_size;
    uint64_t blksize = (uint64_t)st->st_blksize;
    uint64_t blocks = (uint64_t)st->st_blocks;
#if defined(__APPLE__)
    int64_t atime = (int64_t)st->st_atimespec.tv_sec, ansec = (int64_t)st->st_atimespec.tv_nsec;
    int64_t mtime = (int64_t)st->st_mtimespec.tv_sec, mnsec = (int64_t)st->st_mtimespec.tv_nsec;
    int64_t ctime = (int64_t)st->st_ctimespec.tv_sec, cnsec = (int64_t)st->st_ctimespec.tv_nsec;
#else
    int64_t atime = (int64_t)st->st_atim.tv_sec, ansec = (int64_t)st->st_atim.tv_nsec;
    int64_t mtime = (int64_t)st->st_mtim.tv_sec, mnsec = (int64_t)st->st_mtim.tv_nsec;
    int64_t ctime = (int64_t)st->st_ctim.tv_sec, cnsec = (int64_t)st->st_ctim.tv_nsec;
#endif
    memcpy(dst + 0, &dev, 8);
    memcpy(dst + 8, &ino, 8);
    memcpy(dst + 16, &nlink, 8);
    memcpy(dst + 24, &mode, 4);
    memcpy(dst + 28, &uid, 4);
    memcpy(dst + 32, &gid, 4);
    memcpy(dst + 40, &rdev, 8);
    memcpy(dst + 48, &size, 8);
    memcpy(dst + 56, &blksize, 8);
    memcpy(dst + 64, &blocks, 8);
    memcpy(dst + 72, &atime, 8);
    memcpy(dst + 80, &ansec, 8);
    memcpy(dst + 88, &mtime, 8);
    memcpy(dst + 96, &mnsec, 8);
    memcpy(dst + 104, &ctime, 8);
    memcpy(dst + 112, &cnsec, 8);
#endif
}

int32_t lysis_host_fstat_guest(int32_t fd, uint64_t dst) {
#ifdef _WIN32
    (void)fd; (void)dst;
    return -1;
#else
    struct stat st;
    if (fstat(fd, &st) != 0) return -1;
    lysis_host_fill_guest_stat((uint8_t *)(uintptr_t)dst, &st);
    return 0;
#endif
}

int32_t lysis_host_fstatat_guest(int32_t dirfd, const char *path, uint64_t dst, int32_t flags) {
#ifdef _WIN32
    (void)dirfd; (void)path; (void)dst; (void)flags;
    return -1;
#else
    struct stat st;
    if (fstatat(dirfd, path, &st, flags) != 0) return -1;
    lysis_host_fill_guest_stat((uint8_t *)(uintptr_t)dst, &st);
    return 0;
#endif
}

int32_t lysis_host_futex_wait(uint64_t addr, uint32_t val, uint64_t timeout_us) {
#if defined(__linux__)
    struct timespec ts;
    struct timespec *tp = NULL;
    if (timeout_us != 0) {
        ts.tv_sec = (time_t)(timeout_us / 1000000ull);
        ts.tv_nsec = (long)((timeout_us % 1000000ull) * 1000ull);
        tp = &ts;
    }
    long r = syscall(SYS_futex, (volatile uint32_t *)(uintptr_t)addr, FUTEX_WAIT_PRIVATE, val, tp, NULL, 0);
    return r == 0 ? 0 : -errno;
#else
    (void)addr; (void)val; (void)timeout_us;
    return -38; // ENOSYS
#endif
}

int32_t lysis_host_futex_wake(uint64_t addr, uint32_t n) {
#if defined(__linux__)
    long r = syscall(SYS_futex, (volatile uint32_t *)(uintptr_t)addr, FUTEX_WAKE_PRIVATE, n, NULL, NULL, 0);
    return r < 0 ? -errno : (int32_t)r;
#else
    (void)addr; (void)n;
    return -38;
#endif
}

// ---------------------------------------------------------------------------
// Unaligned LDAR/STLR fault handling (TSO loads/stores)
// ---------------------------------------------------------------------------
// The JIT emits plain LDAR/STLR for every guest load/store. On hosts where an
// unaligned LDAR/STLR faults (SIGBUS), the handler decodes the instruction at PC,
// allocates a 12-byte LDR/STR + DMB ISH stub within +/-128 MiB, patches PC to
// `b stub`, and returns so the CPU re-executes PC into the stub. A fixed
// PC -> stub table stores the original instruction word so re-translated code at
// the same PC is re-patched. When the table or stub arena is full, the access is
// emulated directly in the handler. The handler is async-signal-safe: no heap, no
// locks, only atomic counters and raw syscalls.

#define LYSIS_UNALIGN_TABLE_CAP 8192u
#define LYSIS_UNALIGN_TABLE_MASK (LYSIS_UNALIGN_TABLE_CAP - 1u)
#define LYSIS_UNALIGN_STUB_BYTES 12u
#define LYSIS_BRANCH_MARGIN 0x07FF0000LL

typedef struct {
    uint64_t key;   // (pc & ~3) | state: 0 empty, 1 claiming, 2 ready
    uint64_t stub;
    uint32_t orig;
    uint32_t pad;
} LysisUnalignEntry;

static LysisUnalignEntry g_unalign_table[LYSIS_UNALIGN_TABLE_CAP];
static uint64_t g_unalign_faults;
static uint64_t g_unalign_stubs;
static uint64_t g_unalign_direct;

LYSIS_ARM64_BASELINE uint64_t lysis_host_unaligned_faults(void) {
    return __atomic_load_n(&g_unalign_faults, __ATOMIC_RELAXED);
}

LYSIS_ARM64_BASELINE uint64_t lysis_host_unaligned_stubs(void) {
    return __atomic_load_n(&g_unalign_stubs, __ATOMIC_RELAXED);
}

LYSIS_ARM64_BASELINE uint64_t lysis_host_unaligned_direct(void) {
    return __atomic_load_n(&g_unalign_direct, __ATOMIC_RELAXED);
}

LYSIS_ARM64_BASELINE void lysis_host_unaligned_reset_stats(void) {
    __atomic_store_n(&g_unalign_faults, 0, __ATOMIC_RELAXED);
    __atomic_store_n(&g_unalign_stubs, 0, __ATOMIC_RELAXED);
    __atomic_store_n(&g_unalign_direct, 0, __ATOMIC_RELAXED);
}

#if defined(__APPLE__) || (defined(__linux__) && defined(__aarch64__))

#if defined(__APPLE__)
static uint64_t *lysis_uc_x(ucontext_t *uc, int i) {
    if (i >= 0 && i <= 28) return (uint64_t *)&uc->uc_mcontext->__ss.__x[i];
    if (i == 29) return (uint64_t *)&uc->uc_mcontext->__ss.__fp;
    if (i == 30) return (uint64_t *)&uc->uc_mcontext->__ss.__lr;
    return 0;
}
static uint64_t lysis_uc_sp(ucontext_t *uc) { return (uint64_t)uc->uc_mcontext->__ss.__sp; }
static uint64_t lysis_uc_pc(ucontext_t *uc) { return (uint64_t)uc->uc_mcontext->__ss.__pc; }
static void lysis_uc_set_pc(ucontext_t *uc, uint64_t pc) { uc->uc_mcontext->__ss.__pc = (uint64_t)pc; }
#else
static uint64_t *lysis_uc_x(ucontext_t *uc, int i) {
    if (i >= 0 && i <= 30) return (uint64_t *)&uc->uc_mcontext.regs[i];
    return 0;
}
static uint64_t lysis_uc_sp(ucontext_t *uc) { return (uint64_t)uc->uc_mcontext.sp; }
static uint64_t lysis_uc_pc(ucontext_t *uc) { return (uint64_t)uc->uc_mcontext.pc; }
static void lysis_uc_set_pc(ucontext_t *uc, uint64_t pc) { uc->uc_mcontext.pc = pc; }
#endif

static inline uint32_t lysis_unalign_hash(uint64_t pc) {
    uint64_t h = (pc >> 2) * 0x9E3779B97F4A7C15ULL;
    return (uint32_t)(h >> (64 - 13));
}

static inline int lysis_unalign_decode(uint32_t w, int *is_store, int *size, int *rn, int *rt) {
    if ((w & 0x3FDFFC00u) == 0x08DFFC00u) {
        *is_store = 0;
    } else if ((w & 0x3F9FFC00u) == 0x089FFC00u) {
        *is_store = 1;
    } else {
        return 0;
    }
    *size = 1 << (w >> 30);
    *rn = (int)((w >> 5) & 31u);
    *rt = (int)(w & 31u);
    return 1;
}

static inline uint32_t lysis_unalign_ldr(int rt, int rn, int size) {
    uint32_t base = size == 8 ? 0xF9400000u : size == 4 ? 0xB9400000u : size == 2 ? 0x79400000u : 0x39400000u;
    return base | ((uint32_t)rn << 5) | (uint32_t)rt;
}

static inline uint32_t lysis_unalign_str(int rt, int rn, int size) {
    uint32_t base = size == 8 ? 0xF9000000u : size == 4 ? 0xB9000000u : size == 2 ? 0x79000000u : 0x39000000u;
    return base | ((uint32_t)rn << 5) | (uint32_t)rt;
}

static inline uint32_t lysis_unalign_b(uint64_t from, uint64_t to) {
    int64_t delta = (int64_t)to - (int64_t)from;
    return 0x14000000u | (((uint32_t)(delta >> 2)) & 0x03FFFFFFu);
}

static inline int lysis_unalign_branch_ok(uint64_t from, uint64_t to) {
    int64_t d = (int64_t)to - (int64_t)from;
    return d >= -LYSIS_BRANCH_MARGIN && d <= LYSIS_BRANCH_MARGIN;
}

static uint64_t lysis_unalign_mmap(uint64_t hint, uint64_t len) {
    int flags = MAP_PRIVATE | MAP_ANONYMOUS;
#ifdef __APPLE__
    flags |= MAP_JIT;
#endif
    void *p = mmap((void *)(uintptr_t)hint, (size_t)len, PROT_READ | PROT_WRITE | PROT_EXEC, flags, -1, 0);
    return p == MAP_FAILED ? 0 : (uint64_t)(uintptr_t)p;
}

static uint64_t lysis_unalign_map_near(uint64_t pc, uint64_t len) {
    static const int64_t offs[14] = {
        0x100000, -0x100000, 0x200000, -0x200000, 0x400000, -0x400000,
        0x800000, -0x800000, 0x1000000, -0x1000000, 0x2000000, -0x2000000,
        0x4000000, -0x4000000
    };
    uint64_t base_hint = pc & ~0xFFFFFULL;
    for (int k = 0; k < 14; k++) {
        int64_t h = (int64_t)base_hint + offs[k];
        if (h <= 0) continue;
        uint64_t a = lysis_unalign_mmap((uint64_t)h, len);
        if (a != 0) {
            if (lysis_unalign_branch_ok(pc, a) && lysis_unalign_branch_ok(pc, a + len - LYSIS_UNALIGN_STUB_BYTES)) return a;
            munmap((void *)(uintptr_t)a, (size_t)len);
        }
    }
    uint64_t a = lysis_unalign_mmap(0, len);
    if (a != 0) {
        if (lysis_unalign_branch_ok(pc, a) && lysis_unalign_branch_ok(pc, a + len - LYSIS_UNALIGN_STUB_BYTES)) return a;
        munmap((void *)(uintptr_t)a, (size_t)len);
    }
    return 0;
}

LYSIS_ARM64_BASELINE static uint64_t lysis_unalign_alloc_stub(uint64_t pc) {
    for (int i = 0; i < LYSIS_UNALIGN_ARENA_MAX; i++) {
        if (__atomic_load_n(&g_unalign_arenas[i].state, __ATOMIC_ACQUIRE) != 2) continue;
        uint64_t base = g_unalign_arenas[i].base;
        uint64_t len = g_unalign_arenas[i].len;
        if (!lysis_unalign_branch_ok(pc, base) || !lysis_unalign_branch_ok(pc, base + len - LYSIS_UNALIGN_STUB_BYTES)) continue;
        uint64_t off = __atomic_load_n(&g_unalign_arenas[i].next, __ATOMIC_RELAXED);
        for (;;) {
            if (off + LYSIS_UNALIGN_STUB_BYTES > len) break;
            uint64_t expected = off;
            if (__atomic_compare_exchange_n(&g_unalign_arenas[i].next, &expected, off + LYSIS_UNALIGN_STUB_BYTES, 0, __ATOMIC_RELAXED, __ATOMIC_RELAXED)) {
                uint64_t stub = base + off;
                if (lysis_unalign_branch_ok(pc, stub) && lysis_unalign_branch_ok(stub + 8, pc + 4)) return stub;
                break;
            }
            off = expected;
        }
    }
    for (int i = 0; i < LYSIS_UNALIGN_ARENA_MAX; i++) {
        uint32_t expected = 0;
        if (__atomic_compare_exchange_n(&g_unalign_arenas[i].state, &expected, 1, 0, __ATOMIC_ACQ_REL, __ATOMIC_ACQUIRE)) {
            uint64_t len = LYSIS_UNALIGN_ARENA_BYTES;
            uint64_t base = lysis_unalign_map_near(pc, len);
            if (base != 0) {
                g_unalign_arenas[i].base = base;
                g_unalign_arenas[i].len = len;
                __atomic_store_n(&g_unalign_arenas[i].next, LYSIS_UNALIGN_STUB_BYTES, __ATOMIC_RELAXED);
                __atomic_store_n(&g_unalign_arenas[i].state, 2, __ATOMIC_RELEASE);
                return base;
            }
            __atomic_store_n(&g_unalign_arenas[i].state, 0, __ATOMIC_RELEASE);
            return 0;
        }
    }
    return 0;
}

LYSIS_ARM64_BASELINE static void lysis_unalign_write_stub(uint64_t stub, uint64_t pc, int is_store, int size, int rn, int rt) {
    uint32_t back = lysis_unalign_b(stub + 8, pc + 4);
    uint32_t w0, w1, w2;
    if (is_store) {
        w0 = 0xD5033BBFu; // dmb ish
        w1 = lysis_unalign_str(rt, rn, size);
        w2 = back;
    } else {
        w0 = lysis_unalign_ldr(rt, rn, size);
        w1 = 0xD5033BBFu; // dmb ish
        w2 = back;
    }
    lysis_host_jit_writable(stub, LYSIS_UNALIGN_STUB_BYTES);
    uint32_t *p = (uint32_t *)(uintptr_t)stub;
    __atomic_store_n(&p[0], w0, __ATOMIC_RELAXED);
    __atomic_store_n(&p[1], w1, __ATOMIC_RELAXED);
    __atomic_store_n(&p[2], w2, __ATOMIC_RELAXED);
    lysis_host_jit_executable(stub, LYSIS_UNALIGN_STUB_BYTES);
    lysis_host_icache_flush(stub, LYSIS_UNALIGN_STUB_BYTES);
}

LYSIS_ARM64_BASELINE static uint64_t lysis_unalign_lookup_or_install(uint64_t pc, uint32_t w, int is_store, int size, int rn, int rt) {
    uint32_t start = lysis_unalign_hash(pc) & LYSIS_UNALIGN_TABLE_MASK;
    uint32_t i = start;
    for (uint32_t n = 0; n < LYSIS_UNALIGN_TABLE_CAP; n++) {
        uint64_t key = __atomic_load_n(&g_unalign_table[i].key, __ATOMIC_ACQUIRE);
        if (key == 0) break;
        if ((key & ~3ULL) == pc) {
            uint32_t state = (uint32_t)(key & 3ULL);
            if (state == 2) {
                uint32_t orig = g_unalign_table[i].orig;
                uint64_t st = g_unalign_table[i].stub;
                if (orig == w) return st;
                uint64_t expected = key;
                if (!__atomic_compare_exchange_n(&g_unalign_table[i].key, &expected, pc | 1ULL, 0, __ATOMIC_ACQ_REL, __ATOMIC_ACQUIRE)) {
                    return 0;
                }
                uint64_t new_stub = lysis_unalign_alloc_stub(pc);
                if (new_stub != 0) {
                    lysis_unalign_write_stub(new_stub, pc, is_store, size, rn, rt);
                    g_unalign_table[i].orig = w;
                    g_unalign_table[i].stub = new_stub;
                    __atomic_store_n(&g_unalign_table[i].key, pc | 2ULL, __ATOMIC_RELEASE);
                    return new_stub;
                }
                __atomic_store_n(&g_unalign_table[i].key, 0, __ATOMIC_RELEASE);
                return 0;
            }
            return 0;
        }
        i = (i + 1) & LYSIS_UNALIGN_TABLE_MASK;
    }
    i = start;
    for (uint32_t n = 0; n < LYSIS_UNALIGN_TABLE_CAP; n++) {
        uint64_t key = __atomic_load_n(&g_unalign_table[i].key, __ATOMIC_ACQUIRE);
        if (key == 0) {
            uint64_t expected = 0;
            if (__atomic_compare_exchange_n(&g_unalign_table[i].key, &expected, pc | 1ULL, 0, __ATOMIC_ACQ_REL, __ATOMIC_ACQUIRE)) {
                uint64_t new_stub = lysis_unalign_alloc_stub(pc);
                if (new_stub != 0) {
                    lysis_unalign_write_stub(new_stub, pc, is_store, size, rn, rt);
                    g_unalign_table[i].orig = w;
                    g_unalign_table[i].stub = new_stub;
                    __atomic_store_n(&g_unalign_table[i].key, pc | 2ULL, __ATOMIC_RELEASE);
                    return new_stub;
                }
                __atomic_store_n(&g_unalign_table[i].key, 0, __ATOMIC_RELEASE);
                return 0;
            }
            key = __atomic_load_n(&g_unalign_table[i].key, __ATOMIC_ACQUIRE);
        }
        if ((key & ~3ULL) == pc) {
            if ((key & 3ULL) == 2 && g_unalign_table[i].orig == w) return g_unalign_table[i].stub;
            return 0;
        }
        i = (i + 1) & LYSIS_UNALIGN_TABLE_MASK;
    }
    return 0;
}

LYSIS_ARM64_BASELINE static int lysis_unalign_patch_pc(uint64_t pc, uint32_t expected, uint64_t stub) {
    if (!lysis_unalign_branch_ok(pc, stub)) return 0;
    uint32_t cur = __atomic_load_n((uint32_t *)(uintptr_t)pc, __ATOMIC_ACQUIRE);
    if (cur != expected) {
        return (cur >> 26) == 0x05u;
    }
    uint32_t b = lysis_unalign_b(pc, stub);
    lysis_host_jit_writable(pc, 4);
    __atomic_store_n((uint32_t *)(uintptr_t)pc, b, __ATOMIC_RELEASE);
    lysis_host_jit_executable(pc, 4);
    lysis_host_icache_flush(pc, 4);
    return 1;
}

LYSIS_ARM64_BASELINE static int lysis_unalign_handle(ucontext_t *uc, uint64_t pc) {
    if ((pc & 3) != 0) return 0;
    uint32_t w = __atomic_load_n((uint32_t *)(uintptr_t)pc, __ATOMIC_ACQUIRE);
    int is_store = 0, size = 0, rn = 0, rt = 0;
    if (!lysis_unalign_decode(w, &is_store, &size, &rn, &rt)) return 0;
    uint64_t addr;
    if (rn == 31) {
        addr = lysis_uc_sp(uc);
    } else {
        uint64_t *rp = lysis_uc_x(uc, rn);
        if (!rp) return 0;
        addr = *rp;
    }
    if ((addr & (uint64_t)(size - 1)) == 0) return 0;
    __atomic_fetch_add(&g_unalign_faults, 1, __ATOMIC_RELAXED);
    if (size < 2) return 0;
    uint64_t stub = lysis_unalign_lookup_or_install(pc, w, is_store, size, rn, rt);
    if (stub != 0 && lysis_unalign_patch_pc(pc, w, stub)) {
        __atomic_fetch_add(&g_unalign_stubs, 1, __ATOMIC_RELAXED);
        return 1;
    }
    __atomic_fetch_add(&g_unalign_direct, 1, __ATOMIC_RELAXED);
    if (is_store) {
        uint64_t val = 0;
        if (rt != 31) {
            uint64_t *rp = lysis_uc_x(uc, rt);
            if (!rp) return 0;
            val = *rp;
        }
        if (size == 8) {
            uint64_t v = val;
            memcpy((void *)(uintptr_t)addr, &v, 8);
        } else if (size == 4) {
            uint32_t v = (uint32_t)val;
            memcpy((void *)(uintptr_t)addr, &v, 4);
        } else if (size == 2) {
            uint16_t v = (uint16_t)val;
            memcpy((void *)(uintptr_t)addr, &v, 2);
        } else {
            uint8_t v = (uint8_t)val;
            memcpy((void *)(uintptr_t)addr, &v, 1);
        }
        __asm__ volatile("dmb ish" ::: "memory");
    } else {
        uint64_t val = 0;
        if (size == 8) {
            uint64_t v;
            memcpy(&v, (void *)(uintptr_t)addr, 8);
            val = v;
        } else if (size == 4) {
            uint32_t v;
            memcpy(&v, (void *)(uintptr_t)addr, 4);
            val = v;
        } else if (size == 2) {
            uint16_t v;
            memcpy(&v, (void *)(uintptr_t)addr, 2);
            val = v;
        } else {
            uint8_t v;
            memcpy(&v, (void *)(uintptr_t)addr, 1);
            val = v;
        }
        __asm__ volatile("dmb ish" ::: "memory");
        if (rt != 31) {
            uint64_t *rp = lysis_uc_x(uc, rt);
            if (!rp) return 0;
            *rp = val;
        }
    }
    lysis_uc_set_pc(uc, pc + 4);
    return 1;
}

LYSIS_ARM64_BASELINE static uint64_t lysis_unalign_stub_orig_pc(uint64_t stub) {
    for (uint32_t i = 0; i < LYSIS_UNALIGN_TABLE_CAP; i++) {
        uint64_t key = __atomic_load_n(&g_unalign_table[i].key, __ATOMIC_ACQUIRE);
        if ((key & 3ULL) == 2 && g_unalign_table[i].stub == stub) return key & ~3ULL;
    }
    return 0;
}

#endif

#ifndef _WIN32
static void lysis_crash_handler(int sig, siginfo_t *si, void *vctx) {
    ucontext_t *uc = (ucontext_t *)vctx;
#if defined(__APPLE__) || (defined(__linux__) && defined(__aarch64__))
    uint64_t pc = lysis_uc_pc(uc);
    if (sig == SIGBUS) {
        if (lysis_unalign_handle(uc, pc)) return;
    }
    uint64_t lr = 0;
    uint64_t sp = lysis_uc_sp(uc);
    uint64_t *lrp = lysis_uc_x(uc, 30);
    if (lrp) lr = *lrp;
    fprintf(stderr, "[lycrah] sig=%d addr=%p far=%llx pc=%llx lr=%llx sp=%llx\n",
            sig, si ? si->si_addr : 0, (unsigned long long)(uintptr_t)(si ? si->si_addr : 0), (unsigned long long)pc,
            (unsigned long long)lr, (unsigned long long)sp);
    uint64_t orig = lysis_unalign_stub_orig_pc(pc);
    if (orig != 0) {
        fprintf(stderr, "[lycrah] stub_orig_pc=%llx\n", (unsigned long long)orig);
    }
    for (int i = 0; i <= 28; i++) {
        uint64_t *xp = lysis_uc_x(uc, i);
        fprintf(stderr, "x%d=%llx%s", i, (unsigned long long)(xp ? *xp : 0),
                (i % 4 == 3) ? "\n" : " ");
    }
    fflush(stderr);
    _exit(139);
#else
    (void)uc; (void)si; (void)sig;
    _exit(139);
#endif
}
#endif


// Number of OS threads in this process (>= 1). Used by the run loops to flip TSO mode
// when host threads that can touch guest memory appear (MoltenVK/DXVK/SDL2/etc.).
int32_t lysis_host_thread_count(void) {
#if defined(__APPLE__)
    struct proc_taskinfo pti;
    int r = proc_pidinfo(getpid(), PROC_PIDTASKINFO, 0, &pti, sizeof pti);
    if (r <= 0) return 1;
    return pti.pti_threadnum > 0 ? (int32_t)pti.pti_threadnum : 1;
#elif defined(_WIN32)
    DWORD me = GetCurrentProcessId();
    HANDLE snap = CreateToolhelp32Snapshot(TH32CS_SNAPTHREAD, 0);
    if (snap == INVALID_HANDLE_VALUE) return 1;
    THREADENTRY32 te;
    te.dwSize = sizeof(te);
    int count = 0;
    if (Thread32First(snap, &te)) {
        do {
            if (te.th32OwnerProcessID == me) count++;
        } while (Thread32Next(snap, &te));
    }
    CloseHandle(snap);
    return count > 0 ? (int32_t)count : 1;
#elif defined(__linux__)
    int fd = open("/proc/self/status", O_RDONLY);
    if (fd >= 0) {
        char buf[1024];
        ssize_t n = read(fd, buf, sizeof buf - 1);
        close(fd);
        if (n > 0) {
            buf[n] = 0;
            const char *p = strstr(buf, "Threads:");
            if (p) {
                p += 8;
                while (*p == ' ' || *p == '\t') p++;
                int v = 0;
                while (*p >= '0' && *p <= '9') {
                    v = v * 10 + (*p - '0');
                    p++;
                }
                if (v > 0) return (int32_t)v;
            }
        }
    }
    DIR *d = opendir("/proc/self/task");
    if (d) {
        int count = 0;
        struct dirent *de;
        while ((de = readdir(d)) != NULL) {
            if (de->d_name[0] != '.') count++;
        }
        closedir(d);
        if (count > 0) return (int32_t)count;
    }
    return 1;
#else
    return 1;
#endif
}

int32_t lysis_host_install_crash_handler(void) {
#if defined(__APPLE__) || (defined(__linux__) && defined(__aarch64__))
    struct sigaction sa;
    memset(&sa, 0, sizeof sa);
    sa.sa_sigaction = lysis_crash_handler;
    sa.sa_flags = SA_SIGINFO | SA_NODEFER;
    sigaction(SIGSEGV, &sa, 0);
    sigaction(SIGBUS, &sa, 0);
    sigaction(SIGILL, &sa, 0);
#endif
    return 0;
}
