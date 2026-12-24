#include "../../../tools/cross/rt.h"
// gen_muldiv: mul/imul/div/idiv across widths and edge values.

static inline u16 mul8(u8 a, u8 b, u64 *fl){u16 ax=a;__asm__ volatile("mulb %b2\n pushfq\n popq %1":"+a"(ax),"=r"(*fl):"q"(b):"cc");return ax;}
static inline i16 imul8(i8 a, i8 b, u64 *fl){i16 ax=a;__asm__ volatile("imulb %b2\n pushfq\n popq %1":"+a"(ax),"=r"(*fl):"q"(b):"cc");return ax;}
static inline void div8x(u8 a, u8 b, u8 *q, u8 *r){u16 ax=(u16)a; __asm__ volatile("divb %b1":"+a"(ax):"q"(b):"cc"); *q=(u8)ax; *r=(u8)(ax>>8);}
static inline void idiv8x(i8 a, i8 b, i8 *q, i8 *r){i16 ax=a; __asm__ volatile("cbtw\n idivb %b1":"+a"(ax):"q"(b):"cc"); *q=(i8)ax; *r=(i8)(ax>>8);}

static inline u16 mul16(u16 a, u16 b, u64 *fl){u16 ax=a;__asm__ volatile("mulw %w2\n pushfq\n popq %1":"+a"(ax),"=r"(*fl):"q"(b):"cc");return ax;}
static inline u32 mul16x(u16 a, u16 b, u64 *fl){u16 ax=a, dx;__asm__ volatile("mulw %w3\n pushfq\n popq %2":"+a"(ax),"+d"(dx),"=r"(*fl):"q"(b):"cc");return ((u32)dx<<16)|ax;}
static inline u32 mul32(u32 a, u32 b, u64 *fl){u32 ax=a;__asm__ volatile("mull %k2\n pushfq\n popq %1":"+a"(ax),"=r"(*fl):"q"(b):"cc");return ax;}
static inline u64 mul32x(u32 a, u32 b, u64 *fl){u32 ax=a, dx;__asm__ volatile("mull %k3\n pushfq\n popq %2":"+a"(ax),"+d"(dx),"=r"(*fl):"q"(b):"cc");return ((u64)dx<<32)|ax;}
static inline u64 mul64(u64 a, u64 b, u64 *fl){u64 ax=a;__asm__ volatile("mulq %2\n pushfq\n popq %1":"+a"(ax),"=r"(*fl):"q"(b):"cc");return ax;}
static inline void mul64x(u64 a, u64 b, u64 *lo, u64 *hi, u64 *fl){u64 ax=a, dx;__asm__ volatile("mulq %3\n pushfq\n popq %2":"+a"(ax),"+d"(dx),"=r"(*fl):"q"(b):"cc");*lo=ax;*hi=dx;}
static inline u64 imul64_2(u64 a, u64 b, u64 *fl){__asm__ volatile("imulq %2, %0\n pushfq\n popq %1":"+q"(a),"=r"(*fl):"q"(b):"cc");return a;}
static inline u64 imul64_3(u64 a, u64 *fl){u64 seven=7;__asm__ volatile("imulq %2, %0\n pushfq\n popq %1":"+r"(a),"=r"(*fl):"r"(seven):"cc");return a;}
static inline u64 imul64_1(u64 a, u64 b, u64 *hi, u64 *fl){__asm__ volatile("imulq %3\n pushfq\n popq %2":"+a"(a),"+d"(*hi),"=r"(*fl):"q"(b):"cc");return a;}
int rt_main(void){
 u64 h = 1469598103934665603ULL, fl, lo, hi; u64 q, r;
 u8 b8[] = {1,2,3,7,13,127,128,255}; u8 a8[] = {0,1,2,5,100,200,254,255};
 for(int i=0;i<8;i++) for(int j=0;j<8;j++){
  u16 p = mul8(a8[i], b8[j], &fl); h = h*1000003ULL ^ p ^ ((fl&0x801ULL)<<9);
  i16 sp = imul8((i8)a8[i], (i8)b8[j], &fl); h = h*1000003ULL ^ (u16)sp ^ ((fl&0x801ULL)<<9);
  u8 qq, rr; div8x(a8[i], b8[j], &qq, &rr); h = h*1000003ULL ^ ((u64)qq<<8) ^ rr;
  i8 sq=0, sr=0; if(!(a8[i]==0x80 && b8[j]==0xff)) idiv8x((i8)a8[i], (i8)b8[j], &sq, &sr); h = h*1000003ULL ^ ((u64)(u8)sq<<8) ^ (u8)sr;
 }
 u16 b16[] = {1,3,7,255,1000,32768,65535,65534}; u16 a16[] = {0,1,2,255,12345,40000,65535,32767};
 for(int i=0;i<8;i++) for(int j=0;j<8;j++){
  u32 p = mul16x(a16[i], b16[j], &fl); h = h*1000003ULL ^ p ^ ((fl&0x801ULL)<<9);
  (void)mul16(a16[i], b16[j], &fl);
 }
 u32 b32[] = {1,3,7,65535,1000000,0x80000000u,0xffffffffu,123456789u};
 u32 a32[] = {0,1,2,255,999999,0x80000000u,0xffffffffu,0x7fffffffu};
 for(int i=0;i<8;i++) for(int j=0;j<8;j++){
  u64 p = mul32x(a32[i], b32[j], &fl); h = h*1000003ULL ^ p ^ ((fl&0x801ULL)<<9);
  u32 q2 = a32[i] / b32[j], r2 = a32[i] % b32[j]; h = h*1000003ULL ^ ((u64)q2<<32) ^ r2;
 }
 u64 b64[] = {1,3,7,65535,1000000007ull,0x8000000000000000ull,0xffffffffffffffffull,0x123456789abcdef1ull};
 u64 a64[] = {0,1,2,255,1000000ull,0x8000000000000000ull,0xffffffffffffffffull,0x7fffffffffffffffull};
 for(int i=0;i<8;i++) for(int j=0;j<8;j++){
  mul64x(a64[i], b64[j], &lo, &hi, &fl); h = h*1000003ULL ^ lo ^ (hi*31) ^ ((fl&0x801ULL)<<9);
  fl = 0; u64 im2 = imul64_2(a64[i], b64[j], &fl); h = h*1000003ULL ^ im2 ^ ((fl&0x801ULL)<<20);
  fl = 0; u64 im3 = imul64_3(a64[i], &fl); h = h*1000003ULL ^ im3 ^ ((fl&0x801ULL)<<20);
  h = h*1000003ULL ^ imul64_1(a64[i], b64[j], &hi, &fl) ^ (hi*17);
  { u64 qq, rr; u64 ax=a64[i], dx=0; __asm__ volatile("divq %2":"+a"(ax),"+d"(dx):"q"(b64[j])); qq=ax; rr=dx; h = h*1000003ULL ^ qq ^ (rr*5); }
  if(!(a64[i]==0x8000000000000000ull && b64[j]==0xffffffffffffffffull)) { i64 qq, rr, ax=(i64)a64[i], dx; __asm__ volatile("cqo\n idivq %2":"+a"(ax),"+d"(dx):"q"((i64)b64[j])); qq=ax; rr=dx; h = h*1000003ULL ^ (u64)qq ^ ((u64)rr*5); }
  (void)q; (void)r;
 }
 rt_hex("gen_muldiv", h); return 0;
}
