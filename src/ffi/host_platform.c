// Host platform abstraction for JIT memory / W^X / icache / anon mapping / HWCAP.
// macOS arm64: MAP_JIT + pthread_jit_write_protect_np.
// Linux arm64:  RWX anon mapping + __builtin___clear_cache.
// Windows arm64: VirtualAlloc(PAGE_EXECUTE_READWRITE) + FlushInstructionCache.
#define _DARWIN_C_SOURCE 1
#define _XOPEN_SOURCE 700
#include <stdint.h>
#include <signal.h>
#include <ucontext.h>
#include <stdio.h>
#include <stddef.h>
#include <string.h>
#include <stdlib.h>

#ifdef _WIN32
#include <windows.h>
#else
#include <sys/mman.h>
#include <unistd.h>
#ifdef __APPLE__
#include <pthread.h>
#include <libkern/OSCacheControl.h>
#endif
#ifdef __linux__
#include <sys/auxv.h>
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

uint64_t lysis_host_jit_alloc(uint64_t len) {
#ifdef _WIN32
    void *p = VirtualAlloc(NULL, (SIZE_T)len, MEM_COMMIT | MEM_RESERVE, PAGE_EXECUTE_READWRITE);
    return p ? (uint64_t)(uintptr_t)p : LYSIS_MAP_FAILED;
#elif defined(__APPLE__)
    void *p = mmap(NULL, (size_t)len, PROT_READ | PROT_WRITE | PROT_EXEC,
                   MAP_PRIVATE | MAP_ANONYMOUS | MAP_JIT, -1, 0);
    return p == MAP_FAILED ? LYSIS_MAP_FAILED : (uint64_t)(uintptr_t)p;
#else
    void *p = mmap(NULL, (size_t)len, PROT_READ | PROT_WRITE | PROT_EXEC,
                   MAP_PRIVATE | MAP_ANONYMOUS, -1, 0);
    if (p == MAP_FAILED) {
        p = mmap(NULL, (size_t)len, PROT_READ | PROT_WRITE,
                 MAP_PRIVATE | MAP_ANONYMOUS, -1, 0);
        if (p == MAP_FAILED) return LYSIS_MAP_FAILED;
    }
    return (uint64_t)(uintptr_t)p;
#endif
}

uint64_t lysis_host_anon_map(uint64_t hint, uint64_t len, int32_t prot) {
#ifdef _WIN32
    (void)hint;
    DWORD fl = PAGE_READWRITE;
    if (prot & PROT_EXEC) fl = PAGE_EXECUTE_READWRITE;
    void *p = VirtualAlloc((LPVOID)(uintptr_t)hint, (SIZE_T)len,
                           MEM_COMMIT | MEM_RESERVE, fl);
    return p ? (uint64_t)(uintptr_t)p : LYSIS_MAP_FAILED;
#else
    int p = prot & (PROT_READ | PROT_WRITE | PROT_EXEC);
    if (p == 0) p = PROT_READ | PROT_WRITE;
    void *r = mmap((void *)(uintptr_t)hint, (size_t)len, p,
                   MAP_PRIVATE | MAP_ANONYMOUS, -1, 0);
    return r == MAP_FAILED ? LYSIS_MAP_FAILED : (uint64_t)(uintptr_t)r;
#endif
}

void lysis_host_jit_writable(uint64_t addr, uint64_t len) {
#ifdef __APPLE__
    (void)addr; (void)len;
    pthread_jit_write_protect_np(0);
#elif defined(_WIN32)
    (void)addr; (void)len;
#else
    (void)addr; (void)len;
#endif
}

void lysis_host_jit_executable(uint64_t addr, uint64_t len) {
#ifdef __APPLE__
    (void)addr; (void)len;
    pthread_jit_write_protect_np(1);
#elif defined(_WIN32)
    (void)addr;
    FlushInstructionCache(GetCurrentProcess(), (LPCVOID)(uintptr_t)addr, (SIZE_T)len);
#else
    (void)addr; (void)len;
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

int32_t lysis_host_has_lse(void) {
    if (getenv("LYSIS_FORCE_NO_LSE") && *getenv("LYSIS_FORCE_NO_LSE")) return 0;
#if defined(__aarch64__) && defined(__linux__)
    return (getauxval(AT_HWCAP) & (1UL << 8)) != 0;
#elif defined(__APPLE__) && defined(__aarch64__)
    return 1;
#else
    return 0;
#endif
}

int32_t lysis_host_has_aes(void) {
#if defined(__aarch64__) && defined(__linux__)
    return (getauxval(AT_HWCAP) & (1UL << 3)) != 0;
#elif defined(__APPLE__) && defined(__aarch64__)
    return 1;
#else
    return 0;
#endif
}

int32_t lysis_host_has_sha2(void) {
#if defined(__aarch64__) && defined(__linux__)
    return (getauxval(AT_HWCAP) & (1UL << 6)) != 0;
#elif defined(__APPLE__) && defined(__aarch64__)
    return 1;
#else
    return 0;
#endif
}

#if defined(__APPLE__)
static void lysis_crash_handler(int sig, siginfo_t *si, void *vctx) {
    ucontext_t *uc = (ucontext_t *)vctx;
    uint64_t pc = (uint64_t)uc->uc_mcontext->__ss.__pc;
    uint64_t lr = (uint64_t)uc->uc_mcontext->__ss.__lr;
    uint64_t sp = (uint64_t)uc->uc_mcontext->__ss.__sp;
    fprintf(stderr, "[lycrah] sig=%d addr=%p far=%llx pc=%llx lr=%llx sp=%llx\n",
            sig, si ? si->si_addr : 0, (unsigned long long)(uintptr_t)(si ? si->si_addr : 0), (unsigned long long)pc,
            (unsigned long long)lr, (unsigned long long)sp);
    for (int i = 0; i <= 28; i++) {
        fprintf(stderr, "x%d=%llx%s", i, (unsigned long long)uc->uc_mcontext->__ss.__x[i],
                (i % 4 == 3) ? "\n" : " ");
    }
    fflush(stderr);
    _exit(139);
}
#endif

int32_t lysis_host_install_crash_handler(void) {
#if defined(__APPLE__)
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
