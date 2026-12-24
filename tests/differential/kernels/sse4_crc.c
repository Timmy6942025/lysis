// sse4_crc: CRC32 (SSE4.2), PTEST, PMIN/PMAX (SSE4.1), BLENDV, ROUNDSD, PINSRB etc.
#include "../../../tools/cross/rt.h"
#include <immintrin.h>
__attribute__((noinline)) static u64 fold(__m128i v){ u64 o[2]; _mm_storeu_si128((__m128i*)o,v); return o[0]^o[1]*31; }
__attribute__((noinline,target("sse4.2"))) int rt_main(void){
 u64 h=1469598103934665603ULL;
 u32 crc=0; const u8 buf[16]={0,1,2,3,4,5,6,7,8,9,10,11,12,13,14,15};
 for(int i=0;i<16;i+=4){ u32 w; __builtin_memcpy(&w,buf+i,4); crc=_mm_crc32_u32(crc,w); }
 for(int i=0;i<8;i+=2){ u16 w; __builtin_memcpy(&w,buf+i,2); crc=_mm_crc32_u16(crc,w); }
 for(int i=0;i<16;i++) crc=_mm_crc32_u8(crc,buf[i]);
 crc=_mm_crc32_u64(crc,0x123456789abcdef0ULL);
 h=h*1000003ULL^crc;
 __m128i a=_mm_set_epi32(5,7,-3,0), b=_mm_set_epi32(3,9,-3,1);
 h=h*1000003ULL^fold(_mm_min_epi8(a,b)^_mm_max_epi32(a,b)^_mm_min_epu16(a,b)^_mm_max_epu16(a,b));
 h=h*1000003ULL^fold(_mm_blendv_epi8(a,b,_mm_set1_epi32(0x80000000)));
 h=h*1000003ULL^fold(_mm_blend_epi16(a,b,0x3c));
 h=h*1000003ULL^fold(_mm_insert_epi8(a,0x7f,3));
 h=h*1000003ULL^fold(_mm_cvtepi8_epi64(a));
 h=h*1000003ULL^(u64)(u32)_mm_extract_epi8(a,5);
 h=h*1000003ULL^fold(_mm_castps_si128(_mm_round_ps(_mm_castsi128_ps(a),_MM_FROUND_TO_NEAREST_INT|_MM_FROUND_NO_EXC)));
 h=h*1000003ULL^fold(_mm_castpd_si128(_mm_round_pd(_mm_set_pd(1.5,-2.5),_MM_FROUND_TO_ZERO|_MM_FROUND_NO_EXC)));
 u64 fl; __asm__ volatile("ptest %2, %0\n pushfq\n popq %1" : "+x"(a), "=r"(fl) : "x"(b) : "cc");
 h=h*1000003ULL^(fl&0xcd5);
 rt_hex("sse4_crc",h); return 0;
}
