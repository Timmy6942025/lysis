#include "../../../tools/cross/rt.h"
// gen_sse_arith: SSE/SSE2 scalar and packed arithmetic sweeps.

#ifdef __x86_64__
#include <immintrin.h>
static u64 h;
static void fold128(__m128i v){ u64 o[2]; _mm_storeu_si128((__m128i*)o, v); h = h*1000003ULL ^ o[0] ^ (o[1]*31); }
__attribute__((target("sse4.2"))) int rt_main(void){
 h = 1469598103934665603ULL;
 __m128i a = _mm_set_epi32(0x7fffffff, -1234567, 42, 0x80000000);
 __m128i b = _mm_set_epi32(3, -7, 100000, 1);
 fold128(_mm_add_epi8(a,b)); fold128(_mm_add_epi16(a,b)); fold128(_mm_add_epi32(a,b)); fold128(_mm_add_epi64(a,b));
 fold128(_mm_sub_epi8(a,b)); fold128(_mm_sub_epi16(a,b)); fold128(_mm_sub_epi32(a,b)); fold128(_mm_sub_epi64(a,b));
 fold128(_mm_adds_epi8(a,b)); fold128(_mm_adds_epu8(a,b)); fold128(_mm_adds_epi16(a,b)); fold128(_mm_adds_epu16(a,b));
 fold128(_mm_subs_epi8(a,b)); fold128(_mm_subs_epu8(a,b)); fold128(_mm_subs_epi16(a,b)); fold128(_mm_subs_epu16(a,b));
 fold128(_mm_mullo_epi16(a,b)); fold128(_mm_mulhi_epi16(a,b)); fold128(_mm_mulhi_epu16(a,b));
 fold128(_mm_madd_epi16(a,b)); fold128(_mm_mul_epu32(a,b));
 fold128(_mm_min_epu8(a,b)); fold128(_mm_max_epi16(a,b)); fold128(_mm_packs_epi16(a,b)); fold128(_mm_packus_epi16(a,b)); fold128(_mm_packs_epi32(a,b)); fold128(_mm_packus_epi32(a,b));
 fold128(_mm_sad_epu8(a,b));
 fold128(_mm_slli_epi16(a, 5)); fold128(_mm_srli_epi32(a, 7)); fold128(_mm_srai_epi32(a, 9));
 fold128(_mm_slli_epi64(a, 11)); fold128(_mm_srai_epi16(a, 3));
 // scalar floats / doubles
 __m128 fa = _mm_set_ps(1.5f, -2.25f, 3.125f, 0.0f), fb = _mm_set_ps(0.5f, 3.0f, -4.0f, 7.0f);
 __m128 fr = _mm_add_ps(fa, fb); fold128(_mm_castps_si128(fr));
 fr = _mm_sub_ps(fa, fb); fold128(_mm_castps_si128(fr));
 fr = _mm_mul_ps(fa, fb); fold128(_mm_castps_si128(fr));
 fr = _mm_div_ps(fa, fb); fold128(_mm_castps_si128(fr));
 fr = _mm_sqrt_ps(_mm_and_ps(fa, _mm_castsi128_ps(_mm_set1_epi32(0x7fffffff)))); fold128(_mm_castps_si128(fr));
 fr = _mm_min_ps(fa, fb); fold128(_mm_castps_si128(fr));
 fr = _mm_max_ps(fa, fb); fold128(_mm_castps_si128(fr));
 fr = _mm_addsub_ps(fa, fb); fold128(_mm_castps_si128(fr));
 fr = _mm_hadd_ps(fa, fb); fold128(_mm_castps_si128(fr));
 __m128d da = _mm_set_pd(1.5, -2.25), db = _mm_set_pd(0.5, 3.0);
 fold128(_mm_castpd_si128(_mm_add_pd(da, db)));
 fold128(_mm_castpd_si128(_mm_sub_pd(da, db)));
 fold128(_mm_castpd_si128(_mm_mul_pd(da, db)));
 fold128(_mm_castpd_si128(_mm_div_pd(da, db)));
 fold128(_mm_castpd_si128(_mm_sqrt_pd(_mm_set_pd(2.0, 9.0))));
 fold128(_mm_castpd_si128(_mm_addsub_pd(da, db)));
 fold128(_mm_castpd_si128(_mm_hadd_pd(da, db)));
 // integer <-> float conversion
 fold128(_mm_cvtsi32_si128(123456)); fold128(_mm_cvtsi64_si128(-1234567890123LL));
 fold128(_mm_cvtepi8_epi32(a)); fold128(_mm_cvtepi16_epi64(a)); fold128(_mm_cvtepu8_epi16(a)); fold128(_mm_cvtepu32_epi64(a));
 fold128(_mm_castps_si128(_mm_cvtepi32_ps(a))); fold128(_mm_castsi128_ps(_mm_cvtsi32_si128(_mm_cvtsd_si32(_mm_set_pd(1.5,-42.75)))));
 fold128(_mm_castsi128_ps(_mm_cvtpd_ps(_mm_set_pd(1.25, -3.75))));
 fold128(_mm_castpd_si128(_mm_cvtps_pd(_mm_set_ps(1,2,3,4))));
 rt_hex("gen_sse_arith", h); return 0;
}
#endif
