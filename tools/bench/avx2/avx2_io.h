// Shared helpers for the Gate-2.3 AVX2 benchmarks: freestanding output + a monotonic
// clock so the kernel time excludes initialization and checksum work.
#ifndef LYSIS_AVX2_IO_H
#define LYSIS_AVX2_IO_H

#include "../../../bench/bench_io.h"

#ifdef LYSIS_FREESTANDING
#ifdef __x86_64__
typedef struct {
  long tv_sec;
  long tv_nsec;
} avx2_ts;
static inline u64 avx2_now_ns(void) {
  avx2_ts ts;
  long rc;
  __asm__ volatile("syscall"
                   : "=a"(rc)
                   : "a"(228L), "D"(1L), "S"(&ts), "d"(0L)
                   : "rcx", "r11", "memory");
  if (rc != 0) return 0;
  return (u64)ts.tv_sec * 1000000000ULL + (u64)ts.tv_nsec;
}
#endif
#else
#include <time.h>
static inline u64 avx2_now_ns(void) {
  struct timespec ts;
  clock_gettime(CLOCK_MONOTONIC, &ts);
  return (u64)ts.tv_sec * 1000000000ULL + (u64)ts.tv_nsec;
}
#endif

#endif
