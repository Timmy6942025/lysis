// Gate 2.3 AVX2 benchmark: 8x8 float matrix multiply, C = A * B, 8-wide over columns.
#include "avx2_io.h"
#ifdef __x86_64__
#include <immintrin.h>
#else
#include <arm_neon.h>
#endif

#ifndef MM_REPS
#define MM_REPS 2000000
#endif

static float A[64];
static float B[64];
static float C[64];

static void run_once(void) {
  for (int i = 0; i < 8; i++) {
    float a0 = A[i * 8 + 0], a1 = A[i * 8 + 1], a2 = A[i * 8 + 2], a3 = A[i * 8 + 3];
    float a4 = A[i * 8 + 4], a5 = A[i * 8 + 5], a6 = A[i * 8 + 6], a7 = A[i * 8 + 7];
#ifdef __x86_64__
    __m256 acc = _mm256_setzero_ps();
    acc = _mm256_add_ps(acc, _mm256_mul_ps(_mm256_set1_ps(a0), _mm256_loadu_ps(&B[0])));
    acc = _mm256_add_ps(acc, _mm256_mul_ps(_mm256_set1_ps(a1), _mm256_loadu_ps(&B[8])));
    acc = _mm256_add_ps(acc, _mm256_mul_ps(_mm256_set1_ps(a2), _mm256_loadu_ps(&B[16])));
    acc = _mm256_add_ps(acc, _mm256_mul_ps(_mm256_set1_ps(a3), _mm256_loadu_ps(&B[24])));
    acc = _mm256_add_ps(acc, _mm256_mul_ps(_mm256_set1_ps(a4), _mm256_loadu_ps(&B[32])));
    acc = _mm256_add_ps(acc, _mm256_mul_ps(_mm256_set1_ps(a5), _mm256_loadu_ps(&B[40])));
    acc = _mm256_add_ps(acc, _mm256_mul_ps(_mm256_set1_ps(a6), _mm256_loadu_ps(&B[48])));
    acc = _mm256_add_ps(acc, _mm256_mul_ps(_mm256_set1_ps(a7), _mm256_loadu_ps(&B[56])));
    _mm256_storeu_ps(&C[i * 8], acc);
#else
    float32x4_t lo = vdupq_n_f32(0), hi = vdupq_n_f32(0);
    lo = vaddq_f32(lo, vmulq_f32(vdupq_n_f32(a0), vld1q_f32(&B[0])));
    hi = vaddq_f32(hi, vmulq_f32(vdupq_n_f32(a0), vld1q_f32(&B[4])));
    lo = vaddq_f32(lo, vmulq_f32(vdupq_n_f32(a1), vld1q_f32(&B[8])));
    hi = vaddq_f32(hi, vmulq_f32(vdupq_n_f32(a1), vld1q_f32(&B[12])));
    lo = vaddq_f32(lo, vmulq_f32(vdupq_n_f32(a2), vld1q_f32(&B[16])));
    hi = vaddq_f32(hi, vmulq_f32(vdupq_n_f32(a2), vld1q_f32(&B[20])));
    lo = vaddq_f32(lo, vmulq_f32(vdupq_n_f32(a3), vld1q_f32(&B[24])));
    hi = vaddq_f32(hi, vmulq_f32(vdupq_n_f32(a3), vld1q_f32(&B[28])));
    lo = vaddq_f32(lo, vmulq_f32(vdupq_n_f32(a4), vld1q_f32(&B[32])));
    hi = vaddq_f32(hi, vmulq_f32(vdupq_n_f32(a4), vld1q_f32(&B[36])));
    lo = vaddq_f32(lo, vmulq_f32(vdupq_n_f32(a5), vld1q_f32(&B[40])));
    hi = vaddq_f32(hi, vmulq_f32(vdupq_n_f32(a5), vld1q_f32(&B[44])));
    lo = vaddq_f32(lo, vmulq_f32(vdupq_n_f32(a6), vld1q_f32(&B[48])));
    hi = vaddq_f32(hi, vmulq_f32(vdupq_n_f32(a6), vld1q_f32(&B[52])));
    lo = vaddq_f32(lo, vmulq_f32(vdupq_n_f32(a7), vld1q_f32(&B[56])));
    hi = vaddq_f32(hi, vmulq_f32(vdupq_n_f32(a7), vld1q_f32(&B[60])));
    vst1q_f32(&C[i * 8], lo);
    vst1q_f32(&C[i * 8 + 4], hi);
#endif
  }
}

static int bench_main(void) {
  u32 seed = 0x1234567u;
  for (int i = 0; i < 64; i++) {
    seed = seed * 1664525u + 1013904223u;
    A[i] = (float)((int)(seed >> 16) & 0xFF) * 0.01f;
    seed = seed * 1664525u + 1013904223u;
    B[i] = (float)((int)(seed >> 16) & 0xFF) * 0.01f;
    C[i] = 0.0f;
  }
  u64 t0 = 0;
  volatile int warm = 1024;
  for (int r = 0; r < warm + MM_REPS; r++) {
    if (r == warm) t0 = avx2_now_ns();
    run_once();
  }
  u64 t1 = avx2_now_ns();
  u64 h = fnv1a64((const u8 *)(const void *)C, 64 * sizeof(float));
  out_str("matmul8 ns=");
  out_u64(t1 - t0);
  out_str(" h=");
  out_u64(h);
  out_str("\n");
  return 0;
}

BENCH_ENTRY
