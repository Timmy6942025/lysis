// Gate 2.3 AVX2 benchmark: saxpy over 16M floats (y = a*x + y), 8-wide AVX2 vs
// 4-wide NEON (two 128-bit halves per 8 floats).
#include "avx2_io.h"
#ifdef __x86_64__
#include <immintrin.h>
#else
#include <arm_neon.h>
#endif

#ifndef SAXPY_N
#define SAXPY_N (1u << 24)
#endif
#ifndef SAXPY_REPS
#define SAXPY_REPS 96
#endif

static float X[SAXPY_N];
static float Y[SAXPY_N];
static const float A = 1.0001f;

static void run_once(float a) {
  u32 i = 0;
#ifdef __x86_64__
  __m256 va = _mm256_set1_ps(a);
  for (; i + 8 <= SAXPY_N; i += 8) {
    __m256 x = _mm256_loadu_ps(&X[i]);
    __m256 y = _mm256_loadu_ps(&Y[i]);
    y = _mm256_add_ps(_mm256_mul_ps(va, x), y);
    _mm256_storeu_ps(&Y[i], y);
  }
#else
  float32x4_t va = vdupq_n_f32(a);
  for (; i + 8 <= SAXPY_N; i += 8) {
    float32x4_t x0 = vld1q_f32(&X[i]);
    float32x4_t x1 = vld1q_f32(&X[i + 4]);
    float32x4_t y0 = vld1q_f32(&Y[i]);
    float32x4_t y1 = vld1q_f32(&Y[i + 4]);
    y0 = vaddq_f32(vmulq_f32(va, x0), y0);
    y1 = vaddq_f32(vmulq_f32(va, x1), y1);
    vst1q_f32(&Y[i], y0);
    vst1q_f32(&Y[i + 4], y1);
  }
#endif
  for (; i < SAXPY_N; i++) Y[i] = a * X[i] + Y[i];
}

static int bench_main(void) {
  u32 seed = 0x1234567u;
  for (u32 i = 0; i < SAXPY_N; i++) {
    seed = seed * 1664525u + 1013904223u;
    X[i] = (float)((seed >> 8) & 0xFFFF) * 0.001f;
    seed = seed * 1664525u + 1013904223u;
    Y[i] = (float)((seed >> 8) & 0xFFFF) * 0.001f;
  }
  u64 t0 = 0;
  volatile int warm = 8;
  for (int r = 0; r < warm + SAXPY_REPS; r++) {
    if (r == warm) t0 = avx2_now_ns();
    run_once(A);
  }
  u64 t1 = avx2_now_ns();
  u64 h = fnv1a64((const u8 *)(const void *)Y, (u64)SAXPY_N * sizeof(float));
  out_str("saxpy n=");
  out_u64(SAXPY_N);
  out_str(" ns=");
  out_u64(t1 - t0);
  out_str(" h=");
  out_u64(h);
  out_str("\n");
  return 0;
}

BENCH_ENTRY
