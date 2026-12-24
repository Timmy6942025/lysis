#include "../../../tools/cross/rt.h"
// gen_avx2: AVX/AVX2 integer+float ops (Rosetta 2 executes them; CPUID masks A).

#ifdef __x86_64__
#include <immintrin.h>
__attribute__((target("avx2"))) static u64 run_avx2(void){
 u64 h = 1469598103934665603ULL;
 __m256i a = _mm256_set_epi32(0x7fffffff, -1234567, 42, 0x80000000, 13, -7, 100000, 1);
 __m256i b = _mm256_set_epi32(3, -11, 100000, 2, 99, 7, -5, 3);
 __m256i r;
 r = _mm256_add_epi32(a,b); u64 o[4]; _mm256_storeu_si256((__m256i*)o, r); for(int i=0;i<4;i++) h=h*1000003ULL^o[i];
 r = _mm256_sub_epi32(a,b); _mm256_storeu_si256((__m256i*)o, r); for(int i=0;i<4;i++) h=h*1000003ULL^o[i];
 r = _mm256_mullo_epi32(a,b); _mm256_storeu_si256((__m256i*)o, r); for(int i=0;i<4;i++) h=h*1000003ULL^o[i];
 r = _mm256_add_epi64(a,b); _mm256_storeu_si256((__m256i*)o, r); for(int i=0;i<4;i++) h=h*1000003ULL^o[i];
 r = _mm256_mul_epu32(a,b); _mm256_storeu_si256((__m256i*)o, r); for(int i=0;i<4;i++) h=h*1000003ULL^o[i];
 r = _mm256_slli_epi32(a, 5); _mm256_storeu_si256((__m256i*)o, r); for(int i=0;i<4;i++) h=h*1000003ULL^o[i];
 r = _mm256_srai_epi32(a, 3); _mm256_storeu_si256((__m256i*)o, r); for(int i=0;i<4;i++) h=h*1000003ULL^o[i];
 r = _mm256_abs_epi32(a); _mm256_storeu_si256((__m256i*)o, r); for(int i=0;i<4;i++) h=h*1000003ULL^o[i];
 r = _mm256_min_epi32(a,b); _mm256_storeu_si256((__m256i*)o, r); for(int i=0;i<4;i++) h=h*1000003ULL^o[i];
 r = _mm256_max_epu8(a,b); _mm256_storeu_si256((__m256i*)o, r); for(int i=0;i<4;i++) h=h*1000003ULL^o[i];
 r = _mm256_shuffle_epi8(a, _mm256_setr_epi8(15,14,13,12,11,10,9,8,7,6,5,4,3,2,1,0, 0,1,2,3,4,5,6,7,8,9,10,11,12,13,14,15));
 _mm256_storeu_si256((__m256i*)o, r); for(int i=0;i<4;i++) h=h*1000003ULL^o[i];
 r = _mm256_permute4x64_epi64(a, 0x39); _mm256_storeu_si256((__m256i*)o, r); for(int i=0;i<4;i++) h=h*1000003ULL^o[i];
 r = _mm256_inserti128_si256(a, _mm256_castsi256_si128(b), 1); _mm256_storeu_si256((__m256i*)o, r); for(int i=0;i<4;i++) h=h*1000003ULL^o[i];
 r = _mm256_blendv_epi8(a, b, _mm256_set1_epi32(0x0f0f0f0f)); _mm256_storeu_si256((__m256i*)o, r); for(int i=0;i<4;i++) h=h*1000003ULL^o[i];
 // floats
 __m256 fa = _mm256_set_ps(1.5f, -2.25f, 3.125f, 0.0f, 7.5f, -0.5f, 4.0f, 2.0f);
 __m256 fb = _mm256_set_ps(0.5f, 3.0f, -4.0f, 7.0f, 1.0f, 2.0f, -1.0f, 0.25f);
 __m256 fr = _mm256_add_ps(_mm256_mul_ps(fa, fb), _mm256_sub_ps(fa, fb));
 _mm256_storeu_si256((__m256i*)o, _mm256_castps_si256(fr)); for(int i=0;i<4;i++) h=h*1000003ULL^o[i];
 fr = _mm256_sqrt_ps(_mm256_max_ps(fa, fb)); _mm256_storeu_si256((__m256i*)o, _mm256_castps_si256(fr)); for(int i=0;i<4;i++) h=h*1000003ULL^o[i];
 __m256d da = _mm256_set_pd(1.5, -2.25, 3.125, 0.5), db = _mm256_set_pd(0.5, 3.0, -4.0, 7.0);
 __m256d dr = _mm256_add_pd(_mm256_mul_pd(da, db), da); _mm256_storeu_si256((__m256i*)o, _mm256_castpd_si256(dr)); for(int i=0;i<4;i++) h=h*1000003ULL^o[i];
 return h;
}
__attribute__((target("avx2,fma"))) static u64 run_fma(void){
 u64 h = 1469598103934665603ULL; u64 o[4];
 __m256 a = _mm256_set_ps(1.5f, -2.25f, 3.125f, 0.0f, 7.5f, -0.5f, 4.0f, 2.0f);
 __m256 b = _mm256_set_ps(0.5f, 3.0f, -4.0f, 7.0f, 1.0f, 2.0f, -1.0f, 0.25f);
 __m256 c = _mm256_set1_ps(0.125f);
 __m256 r = _mm256_fmadd_ps(a, b, c); _mm256_storeu_si256((__m256i*)o, _mm256_castps_si256(r));
 for(int i=0;i<4;i++) h=h*1000003ULL^o[i];
 __m256d da = _mm256_set_pd(1.5, -2.25, 3.125, 0.5), db = _mm256_set_pd(0.5, 3.0, -4.0, 7.0), dc = _mm256_set1_pd(0.25);
 r = _mm256_castpd_ps(_mm256_fmsub_pd(da, db, dc)); _mm256_storeu_si256((__m256i*)o, _mm256_castps_si256(r));
 for(int i=0;i<4;i++) h=h*1000003ULL^o[i];
 return h;
}
int rt_main(void){ u64 a = run_avx2(), b = run_fma(); rt_hex("gen_avx2", a); rt_hex("gen_fma", b); return 0; }
#endif
