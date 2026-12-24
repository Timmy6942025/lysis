// sse_compare_msk: PCMPEQ/PCMPGT/PMIN/PMax, COMISS/UCOMISS, MOVMSKPS/PMOVMSKB.
#include "../../../tools/cross/rt.h"
#include <immintrin.h>
__attribute__((noinline)) static u64 fold(__m128i v){ u64 o[2]; _mm_storeu_si128((__m128i*)o,v); return o[0]^o[1]*31; }
__attribute__((noinline)) static u64 cmpf(float a,float b){ u64 fl; __asm__ volatile("ucomiss %2, %0\n pushfq\n popq %1" : "+x"(a), "=r"(fl) : "x"(b) : "cc"); return fl & 0xcd5; }
__attribute__((noinline)) static u64 cmpd(double a,double b){ u64 fl; __asm__ volatile("ucomisd %2, %0\n pushfq\n popq %1" : "+x"(a), "=r"(fl) : "x"(b) : "cc"); return fl & 0xcd5; }
__attribute__((noinline,target("sse4.2"))) int rt_main(void){
 u64 h=1469598103934665603ULL;
 __m128i a=_mm_set_epi32(5,-3,7,0), b=_mm_set_epi32(3,-3,9,1);
 h=h*1000003ULL^fold(_mm_cmpeq_epi32(a,b));
 h=h*1000003ULL^fold(_mm_cmpgt_epi32(a,b));
 h=h*1000003ULL^fold(_mm_cmplt_epi8(a,b));
 h=h*1000003ULL^fold(_mm_min_epi16(a,b)^_mm_max_epi16(a,b));
 h=h*1000003ULL^fold(_mm_min_epu8(a,b)^_mm_max_epu8(a,b));
 h=h*1000003ULL^fold(_mm_min_epi32(a,b)^_mm_max_epu32(a,b));
 h=h*1000003ULL^fold(_mm_cmpeq_epi64(a,b));
 h=h*1000003ULL^fold(_mm_cmpgt_epi64(a,b));
 __m128 fa=_mm_set_ps(1.0f,-2.0f,3.0f,0.0f), fb=_mm_set_ps(1.0f,2.0f,-3.0f,0.0f);
 h=h*1000003ULL^fold(_mm_castps_si128(_mm_cmpeq_ps(fa,fb)));
 h=h*1000003ULL^fold(_mm_castps_si128(_mm_cmplt_ps(fa,fb)));
 h=h*1000003ULL^fold(_mm_castps_si128(_mm_cmple_ps(fa,fb)));
 h=h*1000003ULL^fold(_mm_castps_si128(_mm_cmpunord_ps(fa,fb)));
 h=h*1000003ULL^fold(_mm_castpd_si128(_mm_cmpeq_pd(_mm_set_pd(1.5,2.0),_mm_set_pd(1.5,-1.0))));
 h=h*1000003ULL^(u64)(_mm_movemask_ps(fa)^_mm_movemask_pd(_mm_castps_pd(fa)))^(u64)(_mm_movemask_epi8(a)<<4);
 float fv[]={-1.5f,0.0f,1.5f}; float nanf=__builtin_nanf("");
 for(int i=0;i<3;i++) for(int j=0;j<3;j++) h=h*1000003ULL^cmpf(fv[i],fv[j])^(cmpd((double)fv[i],(double)fv[j])<<5);
 h=h*1000003ULL^cmpf(fv[0],nanf)^(cmpf(nanf,nanf)<<5);
 rt_hex("sse_compare_msk",h); return 0;
}
