// alu_lea: LEA addressing modes (base, index*scale, disp) as 64/32-bit arithmetic.
#include "../../../tools/cross/rt.h"
__attribute__((noinline)) static u64 lea1(u64 b,u64 idx,u64*r){__asm__ volatile("leaq (%1,%2,1), %0":"=r"(b):"r"(b),"r"(idx));*r=b;return 0;}
__attribute__((noinline)) static u64 lea2(u64 b,u64 idx,u64*r){__asm__ volatile("leaq 16(%1,%2,2), %0":"=r"(b):"r"(b),"r"(idx));*r=b;return 0;}
__attribute__((noinline)) static u64 lea4(u64 b,u64 idx,u64*r){__asm__ volatile("leaq -8(%1,%2,4), %0":"=r"(b):"r"(b),"r"(idx));*r=b;return 0;}
__attribute__((noinline)) static u64 lea8(u64 b,u64 idx,u64*r){__asm__ volatile("leaq 127(%1,%2,8), %0":"=r"(b):"r"(b),"r"(idx));*r=b;return 0;}
__attribute__((noinline)) static u64 lea32(u32 b,u32 idx,u64*r){u64 out;__asm__ volatile("leal 4(%1,%2,4), %k0":"=r"(out):"r"((u64)b),"r"((u64)idx));*r=out;return 0;}
__attribute__((noinline)) static u64 lea_noindex(u64 b,u64*r){__asm__ volatile("leaq 0x1234(%1), %0":"=r"(b):"r"(b));*r=b;return 0;}
int rt_main(void){
 u64 h=1469598103934665603ULL, r;
 u64 bv[]={0,1,0xffffffffffffffffull,0x7fffffffffffffffull,0x8000000000000000ull,0x123456789abcdef0ull};
 u64 iv[]={0,1,2,3,0x10,0xffffffffffffffffull,0x8000000000000000ull};
 for(int i=0;i<6;i++) for(int j=0;j<7;j++){
  lea1(bv[i],iv[j],&r); h=h*1000003ULL^r;
  lea2(bv[i],iv[j],&r); h=h*1000003ULL^r;
  lea4(bv[i],iv[j],&r); h=h*1000003ULL^r;
  lea8(bv[i],iv[j],&r); h=h*1000003ULL^r;
  lea32((u32)bv[i],(u32)iv[j],&r); h=h*1000003ULL^(r&0xffffffffULL);
  lea_noindex(bv[i],&r); h=h*1000003ULL^r;
 }
 rt_hex("alu_lea",h); return 0;
}
