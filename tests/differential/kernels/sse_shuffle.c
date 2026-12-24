// sse_shuffle: PSHUFD/PSHUFB/PSHUFLW/PSHUFHW/PUNPCK/SHUFPS/UNPCKPD.
#include "../../../tools/cross/rt.h"
#include <immintrin.h>
__attribute__((noinline)) static u64 fold(__m128i v){ u64 o[2]; _mm_storeu_si128((__m128i*)o,v); return o[0]^o[1]*31; }
__attribute__((noinline,target("sse4.1"))) int rt_main(void){
 u64 h=1469598103934665603ULL;
 __m128i a=_mm_set_epi32(0x0f0e0d0c,0x0b0a0908,0x07060504,0x03020100);
 __m128i b=_mm_set_epi32(0x1f1e1d1c,0x1b1a1918,0x17161514,0x13121110);
 __m128i m=_mm_set_epi8(15,14,13,12,11,10,9,8,7,6,5,4,3,2,1,0);
 h=h*1000003ULL^fold(_mm_shuffle_epi32(a,0x1b));
 h=h*1000003ULL^fold(_mm_shufflelo_epi16(a,0xb1));
 h=h*1000003ULL^fold(_mm_shufflehi_epi16(a,0x93));
 h=h*1000003ULL^fold(_mm_shuffle_epi8(a,m));
 h=h*1000003ULL^fold(_mm_shuffle_epi8(a,_mm_set1_epi8(0x9)));
 h=h*1000003ULL^fold(_mm_unpacklo_epi8(a,b));
 h=h*1000003ULL^fold(_mm_unpackhi_epi16(a,b));
 h=h*1000003ULL^fold(_mm_unpacklo_epi32(a,b));
 h=h*1000003ULL^fold(_mm_unpackhi_epi64(a,b));
 __m128 fa=_mm_castsi128_ps(a), fb=_mm_castsi128_ps(b);
 h=h*1000003ULL^fold(_mm_castps_si128(_mm_shuffle_ps(fa,fb,0x4e)));
 h=h*1000003ULL^fold(_mm_castps_si128(_mm_movehl_ps(fa,fb)));
 h=h*1000003ULL^fold(_mm_castpd_si128(_mm_shuffle_pd(_mm_castps_pd(fa),_mm_castps_pd(fb),3)));
 h=h*1000003ULL^fold(_mm_alignr_epi8(a,b,7));
 h=h*1000003ULL^fold(_mm_blend_epi16(a,b,0x33));
 h=h*1000003ULL^fold(_mm_insert_epi16(a,0xdead,5));
 rt_hex("sse_shuffle",h); return 0;
}
