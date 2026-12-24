// alu_mov_ext: MOVZX/MOVSX/MOVSXD, XCHG, BSWAP, sign/zero extension patterns.
#include "../../../tools/cross/rt.h"
__attribute__((noinline)) static u64 movsx8(u64 a){u64 r;__asm__ volatile("movsbq %b1, %0":"=r"(r):"q"(a));return r;}
__attribute__((noinline)) static u64 movsx16(u64 a){u64 r;__asm__ volatile("movswq %w1, %0":"=r"(r):"q"(a));return r;}
__attribute__((noinline)) static u64 movsx32(u64 a){u64 r;__asm__ volatile("movslq %k1, %0":"=r"(r):"q"(a));return r;}
__attribute__((noinline)) static u64 movzx8(u64 a){u64 r;__asm__ volatile("movzbq %b1, %0":"=r"(r):"q"(a));return r;}
__attribute__((noinline)) static u64 movzx16(u64 a){u64 r;__asm__ volatile("movzwq %w1, %0":"=r"(r):"q"(a));return r;}
__attribute__((noinline)) static u64 xchg64(u64 a,u64 b,u64*r){__asm__ volatile("xchgq %1, %0":"+q"(a),"+r"(b));*r=b;return a;}
__attribute__((noinline)) static u64 bswap64(u64 a){__asm__ volatile("bswapq %0":"+r"(a));return a;}
__attribute__((noinline)) static u64 bswap32(u32 a){__asm__ volatile("bswapl %k0":"+r"(a));return a;}
int rt_main(void){
 u64 h=1469598103934665603ULL, r;
 u64 v[]={0,1,0x7f,0x80,0xff,0x1234,0x8000,0xffff,0x12345678,0x80000000ull,0xffffffffull,0x123456789abcdef0ull,0xffffffffffffffffull};
 for(int i=0;i<13;i++){
  h=h*1000003ULL^movsx8(v[i])^movsx16(v[i])*3^movsx32(v[i])*5^movzx8(v[i])*7^movzx16(v[i])*11;
  h=h*1000003ULL^xchg64(v[i],~v[i],&r)^r*13;
  h=h*1000003ULL^bswap64(v[i])^bswap32((u32)v[i])*17;
 }
 rt_hex("alu_mov_ext",h); return 0;
}
