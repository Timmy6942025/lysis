// Gate 2.3 AVX2 benchmark: separable 3x3 box blur (u8 rounding-halving average) over a
// 2048x2048 grayscale image, cyclic rows/columns (no scalar edge tail: every pixel is
// produced by the 32-byte vector loop). AVX2 vpavgb vs NEON vrhaddq_u8.
#include "avx2_io.h"
#ifdef __x86_64__
#include <immintrin.h>
#else
#include <arm_neon.h>
#endif

#ifndef BLUR_W
#define BLUR_W 2048
#endif
#ifndef BLUR_H
#define BLUR_H 2048
#endif
#ifndef BLUR_REPS
#define BLUR_REPS 256
#endif
#define BLUR_PAD 64
#define BLUR_N (BLUR_H * BLUR_W)

static u8 SRC_BUF[BLUR_PAD + BLUR_N + BLUR_PAD];
static u8 TMP_BUF[BLUR_PAD + BLUR_N + BLUR_PAD];
static u8 DST_BUF[BLUR_PAD + BLUR_N + BLUR_PAD];

static void run_once(void) {
  u8 *src = SRC_BUF + BLUR_PAD;
  u8 *tmp = TMP_BUF + BLUR_PAD;
  u8 *dst = DST_BUF + BLUR_PAD;
  // Horizontal pass: every row is a multiple of 32 bytes; x-1/x+1 read into the
  // padding (or the neighbouring row), which is deterministic for both builds.
  for (int y = 0; y < BLUR_H; y++) {
    const u8 *row = &src[y * BLUR_W];
    u8 *out = &tmp[y * BLUR_W];
    for (int x = 0; x < BLUR_W; x += 32) {
#ifdef __x86_64__
      __m256i a = _mm256_loadu_si256((const __m256i *)(row + x - 1));
      __m256i b = _mm256_loadu_si256((const __m256i *)(row + x));
      __m256i c = _mm256_loadu_si256((const __m256i *)(row + x + 1));
      __m256i h = _mm256_avg_epu8(_mm256_avg_epu8(a, b), c);
      _mm256_storeu_si256((__m256i *)(out + x), h);
#else
      uint8x16_t a0 = vld1q_u8(row + x - 1), b0 = vld1q_u8(row + x), c0 = vld1q_u8(row + x + 1);
      uint8x16_t a1 = vld1q_u8(row + x + 15), b1 = vld1q_u8(row + x + 16), c1 = vld1q_u8(row + x + 17);
      uint8x16_t h0 = vrhaddq_u8(vrhaddq_u8(a0, b0), c0);
      uint8x16_t h1 = vrhaddq_u8(vrhaddq_u8(a1, b1), c1);
      vst1q_u8(out + x, h0);
      vst1q_u8(out + x + 16, h1);
#endif
    }
  }
  // Vertical pass: cyclic rows.
  for (int y = 0; y < BLUR_H; y++) {
    u8 *out = &dst[y * BLUR_W];
    const u8 *r0 = &tmp[(y > 0 ? y - 1 : BLUR_H - 1) * BLUR_W];
    const u8 *r1 = &tmp[y * BLUR_W];
    const u8 *r2 = &tmp[(y + 1 < BLUR_H ? y + 1 : 0) * BLUR_W];
    for (int x = 0; x < BLUR_W; x += 32) {
#ifdef __x86_64__
      __m256i a = _mm256_loadu_si256((const __m256i *)(r0 + x));
      __m256i b = _mm256_loadu_si256((const __m256i *)(r1 + x));
      __m256i c = _mm256_loadu_si256((const __m256i *)(r2 + x));
      __m256i h = _mm256_avg_epu8(_mm256_avg_epu8(a, b), c);
      _mm256_storeu_si256((__m256i *)(out + x), h);
#else
      uint8x16_t a0 = vld1q_u8(r0 + x), b0 = vld1q_u8(r1 + x), c0 = vld1q_u8(r2 + x);
      uint8x16_t a1 = vld1q_u8(r0 + x + 16), b1 = vld1q_u8(r1 + x + 16), c1 = vld1q_u8(r2 + x + 16);
      uint8x16_t h0 = vrhaddq_u8(vrhaddq_u8(a0, b0), c0);
      uint8x16_t h1 = vrhaddq_u8(vrhaddq_u8(a1, b1), c1);
      vst1q_u8(out + x, h0);
      vst1q_u8(out + x + 16, h1);
#endif
    }
  }
}

static int bench_main(void) {
  u32 seed = 0x1234567u;
  for (int i = BLUR_PAD; i < BLUR_PAD + BLUR_N; i++) {
    seed = seed * 1664525u + 1013904223u;
    SRC_BUF[i] = (u8)(seed >> 24);
  }
  u64 t0 = 0;
  volatile int warm = 128;
  for (int r = 0; r < warm + BLUR_REPS; r++) {
    if (r == warm) t0 = avx2_now_ns();
    run_once();
  }
  u64 t1 = avx2_now_ns();
  u64 h = fnv1a64(DST_BUF + BLUR_PAD, (u64)BLUR_N);
  out_str("blur w=");
  out_u64(BLUR_W);
  out_str(" ns=");
  out_u64(t1 - t0);
  out_str(" h=");
  out_u64(h);
  out_str("\n");
  return 0;
}

BENCH_ENTRY
