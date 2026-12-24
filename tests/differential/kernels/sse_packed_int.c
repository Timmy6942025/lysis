// sse_packed_int: SSE2 packed integer arithmetic (padd/psub/pmul/pmaddw/psadbw/pack*).
#include "../../../tools/cross/rt.h"
#include <immintrin.h>
__attribute__((noinline)) static u64 fold(__m128i v){ u64 o[2]; _mm_storeu_si128((__m128i*)o,v); return o[0]^o[1]*31; }
__attribute__((noinline,target("sse4.1"))) int rt_main(void){
 u64 h=1469598103934665603ULL;
 __m128i a=_mm_set_epi32(0x7fffffff,-1234567,42,0x80000000);
 __m128i b=_mm_set_epi32(3,-7,100000,1);
 __m128i rs[] = {
  _mm_add_epi8(a,b), _mm_add_epi16(a,b), _mm_add_epi32(a,b), _mm_add_epi64(a,b),
  _mm_sub_epi8(a,b), _mm_sub_epi16(a,b), _mm_sub_epi32(a,b), _mm_sub_epi64(a,b),
  _mm_adds_epi8(a,b), _mm_adds_epu8(a,b), _mm_adds_epi16(a,b), _mm_adds_epu16(a,b),
  _mm_subs_epi8(a,b), _mm_subs_epu8(a,b), _mm_subs_epi16(a,b), _mm_subs_epu16(a,b),
  _mm_mullo_epi16(a,b), _mm_mulhi_epi16(a,b), _mm_mulhi_epu16(a,b), _mm_madd_epi16(a,b),
  _mm_mul_epu32(a,b), _mm_sad_epu8(a,b), _mm_packs_epi16(a,b), _mm_packus_epi16(a,b),
  _mm_packs_epi32(a,b), _mm_packus_epi32(a,b), _mm_avg_epu8(a,b), _mm_avg_epu16(a,b),
  _mm_min_epu8(a,b), _mm_max_epi16(a,b), _mm_slli_epi16(a,5), _mm_srli_epi32(a,7),
  _mm_srai_epi32(a,9), _mm_slli_epi64(a,11), _mm_srai_epi16(a,3), _mm_sll_epi64(a,_mm_cvtsi32_si128(5)),
  _mm_srl_epi32(a,_mm_cvtsi32_si128(3)) };
 for(unsigned i=0;i<sizeof(rs)/sizeof(rs[0]);i++) h=h*1000003ULL^fold(rs[i]);
 rt_hex("sse_packed_int",h); return 0;
}
