// avx_float: VEX-encoded AVX float ops (vaddps/vmulps/addsub/hadd/vperm2f128/vbroadcast/fma).
#include "../../../tools/cross/rt.h"
#include <immintrin.h>
__attribute__((noinline,target("avx2"))) static u64 fold256(__m256i v){ u64 o[4]; _mm256_storeu_si256((__m256i*)o,v); return o[0]^o[1]*31^o[2]*131^o[3]*8191; }
__attribute__((noinline,target("avx2"))) int rt_main(void){
 u64 h=1469598103934665603ULL;
 __m256 fa=_mm256_set_ps(1.5f,-2.25f,3.125f,0.0f,7.5f,-0.5f,4.0f,2.0f);
 __m256 fb=_mm256_set_ps(0.5f,3.0f,-4.0f,7.0f,1.0f,2.0f,-1.0f,0.25f);
 __m256i a=_mm256_castps_si256(fa), b=_mm256_castps_si256(fb);
 h=h*1000003ULL^fold256(_mm256_castps_si256(_mm256_add_ps(fa,fb)));
 h=h*1000003ULL^fold256(_mm256_castps_si256(_mm256_sub_ps(fa,fb)));
 h=h*1000003ULL^fold256(_mm256_castps_si256(_mm256_mul_ps(fa,fb)));
 h=h*1000003ULL^fold256(_mm256_castps_si256(_mm256_div_ps(fa,fb)));
 h=h*1000003ULL^fold256(_mm256_castps_si256(_mm256_sqrt_ps(_mm256_and_ps(fa,_mm256_castsi256_ps(_mm256_set1_epi32(0x7fffffff))))));
 h=h*1000003ULL^fold256(_mm256_castps_si256(_mm256_min_ps(fa,fb)));
 h=h*1000003ULL^fold256(_mm256_castps_si256(_mm256_max_ps(fa,fb)));
 h=h*1000003ULL^fold256(_mm256_castps_si256(_mm256_round_ps(fa,_MM_FROUND_TO_NEAREST_INT|_MM_FROUND_NO_EXC)));
 __m256d da=_mm256_set_pd(1.5,-2.25,3.125,0.5), db=_mm256_set_pd(0.5,3.0,-4.0,7.0);
 h=h*1000003ULL^fold256(_mm256_castpd_si256(_mm256_add_pd(da,db)));
 h=h*1000003ULL^fold256(_mm256_castpd_si256(_mm256_mul_pd(da,db)));
 h=h*1000003ULL^fold256(_mm256_castpd_si256(_mm256_div_pd(da,db)));
 h=h*1000003ULL^fold256(_mm256_castpd_si256(_mm256_sqrt_pd(_mm256_set_pd(1.0,4.0,9.0,16.0))));
 h=h*1000003ULL^fold256(_mm256_castpd_si256(_mm256_round_pd(da,_MM_FROUND_TO_ZERO|_MM_FROUND_NO_EXC)));
 // permutes / broadcasts / blends / insert-extract
 h=h*1000003ULL^fold256(_mm256_permute2f128_si256(a,b,0x31));
 h=h*1000003ULL^fold256(_mm256_permutevar8x32_epi32(a,_mm256_setr_epi32(7,6,5,4,3,2,1,0)));
 h=h*1000003ULL^fold256(_mm256_broadcastss_ps(_mm256_castps256_ps128(fa)));
 h=h*1000003ULL^fold256(_mm256_blend_ps(fa,fb,0x55));
 h=h*1000003ULL^fold256(_mm256_blendv_ps(fa,fb,_mm256_castsi256_ps(_mm256_set1_epi32(0x80000000))));
 h=h*1000003ULL^fold256(_mm256_insertf128_si256(a,_mm256_castsi256_si128(b),1));
 h=h*1000003ULL^fold256(_mm256_permute4x64_epi64(a,0x39));
 h=h*1000003ULL^fold256(_mm256_shuffle_ps(fa,fb,_MM_SHUFFLE(1,0,3,2)));
 h=h*1000003ULL^fold256(_mm256_castps_si256(_mm256_hadd_ps(fa,fb)));
 h=h*1000003ULL^fold256(_mm256_castps_si256(_mm256_addsub_ps(fa,fb)));
 rt_hex("avx_float",h); return 0;
}
