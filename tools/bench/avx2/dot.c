// Gate 2.3 AVX2 benchmark: dot product (sum of a[i]*b[i]) over 16M floats with 8
// independent lanes (AVX2 8-wide, NEON two 4-wide halves per 8 floats).
#include "avx2_io.h"
#ifdef __x86_64__
#include <immintrin.h>
#else
#include <arm_neon.h>
#endif

#ifndef DOT_N
#define DOT_N (1u << 24)
#endif
#ifndef DOT_REPS
#define DOT_REPS 96
#endif

static float A[DOT_N];
static float B[DOT_N];

static float run_once(void) {
  u32 i = 0;
  static volatile float acc[8] = {0, 0, 0, 0, 0, 0, 0, 0};
#ifdef __x86_64__
  __m256 v0 = _mm256_setzero_ps();
  __m256 v1 = _mm256_setzero_ps();
  __m256 v2 = _mm256_setzero_ps();
  __m256 v3 = _mm256_setzero_ps();
  for (; i + 32 <= DOT_N; i += 32) {
    v0 = _mm256_add_ps(v0, _mm256_mul_ps(_mm256_loadu_ps(&A[i]), _mm256_loadu_ps(&B[i])));
    v1 = _mm256_add_ps(v1, _mm256_mul_ps(_mm256_loadu_ps(&A[i + 8]), _mm256_loadu_ps(&B[i + 8])));
    v2 = _mm256_add_ps(v2, _mm256_mul_ps(_mm256_loadu_ps(&A[i + 16]), _mm256_loadu_ps(&B[i + 16])));
    v3 = _mm256_add_ps(v3, _mm256_mul_ps(_mm256_loadu_ps(&A[i + 24]), _mm256_loadu_ps(&B[i + 24])));
  }
  v0 = _mm256_add_ps(v0, v1);
  v2 = _mm256_add_ps(v2, v3);
  v0 = _mm256_add_ps(v0, v2);
  _mm256_storeu_ps((float *)(void *)acc, v0);
#else
  float32x4_t l0 = vdupq_n_f32(0), h0 = vdupq_n_f32(0);
  float32x4_t l1 = vdupq_n_f32(0), h1 = vdupq_n_f32(0);
  float32x4_t l2 = vdupq_n_f32(0), h2 = vdupq_n_f32(0);
  float32x4_t l3 = vdupq_n_f32(0), h3 = vdupq_n_f32(0);
  for (; i + 32 <= DOT_N; i += 32) {
    l0 = vaddq_f32(l0, vmulq_f32(vld1q_f32(&A[i]), vld1q_f32(&B[i])));
    h0 = vaddq_f32(h0, vmulq_f32(vld1q_f32(&A[i + 4]), vld1q_f32(&B[i + 4])));
    l1 = vaddq_f32(l1, vmulq_f32(vld1q_f32(&A[i + 8]), vld1q_f32(&B[i + 8])));
    h1 = vaddq_f32(h1, vmulq_f32(vld1q_f32(&A[i + 12]), vld1q_f32(&B[i + 12])));
    l2 = vaddq_f32(l2, vmulq_f32(vld1q_f32(&A[i + 16]), vld1q_f32(&B[i + 16])));
    h2 = vaddq_f32(h2, vmulq_f32(vld1q_f32(&A[i + 20]), vld1q_f32(&B[i + 20])));
    l3 = vaddq_f32(l3, vmulq_f32(vld1q_f32(&A[i + 24]), vld1q_f32(&B[i + 24])));
    h3 = vaddq_f32(h3, vmulq_f32(vld1q_f32(&A[i + 28]), vld1q_f32(&B[i + 28])));
  }
  l0 = vaddq_f32(l0, l1);
  h0 = vaddq_f32(h0, h1);
  l2 = vaddq_f32(l2, l3);
  h2 = vaddq_f32(h2, h3);
  l0 = vaddq_f32(l0, l2);
  h0 = vaddq_f32(h0, h2);
  vst1q_f32((float *)(void *)&acc[0], l0);
  vst1q_f32((float *)(void *)&acc[4], h0);
#endif
  float s01 = acc[0] + acc[1];
  float s23 = acc[2] + acc[3];
  float s45 = acc[4] + acc[5];
  float s67 = acc[6] + acc[7];
  float s = (s01 + s23) + (s45 + s67);
  for (; i < DOT_N; i++) s += A[i] * B[i];
  return s;
}

static int bench_main(void) {
  u32 seed = 0x1234567u;
  for (u32 i = 0; i < DOT_N; i++) {
    seed = seed * 1664525u + 1013904223u;
    A[i] = (float)((seed >> 8) & 0xFFFF) * 0.001f;
    seed = seed * 1664525u + 1013904223u;
    B[i] = (float)((seed >> 8) & 0xFFFF) * 0.001f;
  }
  u64 t0 = 0;
  float total = 0.0f;
  volatile int warm = 8;
  for (int r = 0; r < warm + DOT_REPS; r++) {
    if (r == warm) t0 = avx2_now_ns();
    float v = run_once();
    if (r >= warm) total += v;
  }
  u64 t1 = avx2_now_ns();
  u32 bits = 0;
  const u8 *p = (const u8 *)(const void *)&total;
  for (int i = 0; i < 4; i++) bits |= ((u32)p[i]) << (8 * i);
  out_str("dot n=");
  out_u64(DOT_N);
  out_str(" ns=");
  out_u64(t1 - t0);
  out_str(" h=");
  out_u64(bits);
  out_str("\n");
  return 0;
}

BENCH_ENTRY
