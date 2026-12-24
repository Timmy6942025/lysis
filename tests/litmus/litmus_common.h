#ifndef LYSIS_LITMUS_COMMON_H
#define LYSIS_LITMUS_COMMON_H

#include <pthread.h>
#include <stdatomic.h>
#include <stdio.h>
#include <stdlib.h>

#ifndef LITMUS_ITERS
#define LITMUS_ITERS 100000
#endif

static inline int ldx(volatile int *p) {
  int v;
  __asm__ volatile("movl (%1), %0" : "=r"(v) : "r"(p) : "memory");
  return v;
}

static inline void stx(volatile int *p, int v) {
  __asm__ volatile("movl %0, (%1)" ::"r"(v), "r"(p) : "memory");
}

// Monotonic arrival counter barrier: every thread calls bar_wait(&bar, nthreads)
// exactly once per phase; the phase completes when the counter reaches a multiple
// of nthreads. No reset means no cross-phase race for any thread count.
typedef struct {
  _Atomic long arrived;
  long nthreads;
} Barrier;

static inline void bar_init(Barrier *b, long nthreads) {
  atomic_init(&b->arrived, 0);
  b->nthreads = nthreads;
}

static inline void bar_wait(Barrier *b) {
  long n = b->nthreads;
  long ticket = atomic_fetch_add_explicit(&b->arrived, 1, memory_order_acq_rel);
  long target = ((ticket / n) + 1) * n;
  while (atomic_load_explicit(&b->arrived, memory_order_acquire) < target) {
    __asm__ volatile("pause");
  }
}

static inline long get_iters(int argc, char **argv) {
  long n = LITMUS_ITERS;
  if (argc > 1) {
    long v = strtol(argv[1], 0, 10);
    if (v > 0) n = v;
  }
  return n;
}

#endif
