// sse_convert: CVT(SI/PS/PD), rounding, integer sign/zero extension with SSE4.1.
#include "../../../tools/cross/rt.h"
#include <immintrin.h>
__attribute__((noinline)) static u64 fold(__m128i v){ u64 o[2]; _mm_storeu_si128((__m128i*)o,v); return o[0]^o[1]*31; }
__attribute__((noinline,target("sse4.1"))) int rt_main(void){
 u64 h=1469598103934665603ULL;
 __m128i a=_mm_set_epi32(0x7fffffff,-1234567,42,0x80000000);
 h=h*1000003ULL^fold(_mm_cvtsi32_si128(123456));
 h=h*1000003ULL^fold(_mm_cvtsi64_si128(-1234567890123LL));
 h=h*1000003ULL^fold(_mm_cvtepi8_epi16(a));
 h=h*1000003ULL^fold(_mm_cvtepi8_epi32(a));
 h=h*1000003ULL^fold(_mm_cvtepi8_epi64(a));
 h=h*1000003ULL^fold(_mm_cvtepi16_epi32(a));
 h=h*1000003ULL^fold(_mm_cvtepi16_epi64(a));
 h=h*1000003ULL^fold(_mm_cvtepi32_epi64(a));
 h=h*1000003ULL^fold(_mm_cvtepu8_epi16(a));
 h=h*1000003ULL^fold(_mm_cvtepu8_epi32(a));
 h=h*1000003ULL^fold(_mm_cvtepu8_epi64(a));
 h=h*1000003ULL^fold(_mm_cvtepu16_epi32(a));
 h=h*1000003ULL^fold(_mm_cvtepu16_epi64(a));
 h=h*1000003ULL^fold(_mm_cvtepu32_epi64(a));
 h=h*1000003ULL^fold(_mm_castps_si128(_mm_cvtepi32_ps(a)));
 __m128 fa=_mm_set_ps(1.5f,-2.25f,3.0f,-0.5f);
 h=h*1000003ULL^fold(_mm_castps_si128(_mm_cvtpd_ps(_mm_set_pd(1.25,-3.75))));
 h=h*1000003ULL^fold(_mm_castps_si128(_mm_cvtsd_ss(_mm_setzero_ps(),_mm_set_sd(2.5))));
 h=h*1000003ULL^fold(_mm_castps_si128(_mm_cvtss_sd(_mm_setzero_pd(),_mm_set_ss(1.5f))));
 h=h*1000003ULL^fold(_mm_castpd_si128(_mm_cvtps_pd(fa)));
 h=h*1000003ULL^fold(_mm_madd_epi16(a,a));
 h=h*1000003ULL^(u64)(_mm_cvtss_si32(fa)*7)^(u64)(_mm_cvtsd_si32(_mm_set_sd(-42.75))*11)^(u64)(_mm_cvttss_si32(_mm_set_ss(-2.9f))*13);
 h=h*1000003ULL^(u64)_mm_cvtsi128_si64(a);
 rt_hex("sse_convert",h); return 0;
}
