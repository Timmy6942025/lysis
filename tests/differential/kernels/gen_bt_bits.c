#include "../../../tools/cross/rt.h"
// gen_bt_bits: bt/bts/btr/btc, bsf/bsr/bsfq/bsrq, popcnt, lzcnt/tzcnt (bmi1).

static inline u64 bt64(u64 a, u64 i, int *cf){ u64 f; __asm__ volatile("btq %2, %1\n pushfq\n popq %0" : "=r"(f) : "r"(a), "r"(i) : "cc"); *cf = (int)(f&1); return f; }
static inline u64 bts64(u64 a, u64 i, u64 *out, int *cf){ u64 f; __asm__ volatile("btsq %3, %0\n pushfq\n popq %1" : "+r"(a), "=r"(f) : "r"(i), "r"(i) : "cc"); *out=a; *cf=(int)(f&1); return f; }
static inline u64 btr64(u64 a, u64 i, u64 *out, int *cf){ u64 f; __asm__ volatile("btrq %2, %0\n pushfq\n popq %1" : "+r"(a), "=r"(f) : "r"(i) : "cc"); *out=a; *cf=(int)(f&1); return f; }
static inline u64 btc64(u64 a, u64 i, u64 *out, int *cf){ u64 f; __asm__ volatile("btcq %2, %0\n pushfq\n popq %1" : "+r"(a), "=r"(f) : "r"(i) : "cc"); *out=a; *cf=(int)(f&1); return f; }
static inline u64 bsf64(u64 a, u64 *zf){ u64 f, r; __asm__ volatile("bsfq %2, %0\n pushfq\n popq %1" : "=r"(r), "=r"(f) : "r"(a) : "cc"); *zf = f&0x40; return r; }
static inline u64 bsr64(u64 a, u64 *zf){ u64 f, r; __asm__ volatile("bsrq %2, %0\n pushfq\n popq %1" : "=r"(r), "=r"(f) : "r"(a) : "cc"); *zf = f&0x40; return r; }
__attribute__((target("popcnt"))) static inline u64 pc64(u64 a){ u64 r; __asm__ volatile("popcntq %1, %0" : "=r"(r) : "r"(a)); return r; }
__attribute__((target("lzcnt"))) static inline u64 lz64(u64 a){ u64 r; __asm__ volatile("lzcntq %1, %0" : "=r"(r) : "r"(a)); return r; }
__attribute__((target("bmi"))) static inline u64 tz64(u64 a){ u64 r; __asm__ volatile("tzcntq %1, %0" : "=r"(r) : "r"(a)); return r; }
int rt_main(void){
 u64 h = 1469598103934665603ULL, o, f; int cf;
 u64 v[] = {0,1,2,3,0x8000000000000000ULL,0x123456789abcdef0ULL,0xffffffffffffffffULL,0x5555555555555555ULL};
 for(int i=0;i<8;i++) for(u64 b=0;b<64;b+=7){
  bt64(v[i], b, &cf); h = h*131 + cf;
  bts64(v[i], b, &o, &cf); h = h*1000003ULL ^ o ^ cf;
  btr64(v[i], b, &o, &cf); h = h*1000003ULL ^ o ^ cf;
  btc64(v[i], b, &o, &cf); h = h*1000003ULL ^ o ^ cf;
 }
 for(int i=0;i<8;i++){ u64 z1, z2; u64 a=bsf64(v[i], &z1); u64 b=bsr64(v[i], &z2); h = h*1000003ULL ^ a*7 ^ b*13 ^ z1 ^ z2; h = h*1000003ULL ^ pc64(v[i]) ^ lz64(v[i]) ^ tz64(v[i]); }
 // memory forms: bt against a word array
 u64 arr[4] = {0xdeadbeefcafebabeULL, 0x0123456789abcdefULL, 0, 0xffffffffffffffffULL};
 for(u64 i=0;i<256;i+=3){ u64 cfm; __asm__ volatile("btq %2, %1\n pushfq\n popq %0" : "=r"(f) : "m"(arr), "r"(i) : "cc"); cfm=f&1; h=h*131+cfm; }
 rt_hex("gen_bt_bits", h); return 0;
}
