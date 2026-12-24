// shld_shrd: SHLD/SHRD 16/32/64-bit, immediate and CL counts.
#include "../../../tools/cross/rt.h"
__attribute__((noinline)) static u64 shld64i(u64 a,u64 b,u64*r){u64 fl,out;
 __asm__ volatile("movq %2, %%rax\n shldq %4, %3, %%rax\n movq %%rax, %0\n pushfq\n popq %1" : "=r"(out), "=r"(fl) : "r"(a), "r"(b), "i"(13) : "rax", "cc");
 *r=out; return fl;}
__attribute__((noinline)) static u64 shrd32c(u32 a,u32 b,u8 c,u64*r){u64 fl;
 __asm__ volatile("shrdl %%cl, %k1, %k0\n pushfq\n popq %2" : "+q"(a), "+q"(b), "=r"(fl) : "c"(c) : "cc");*r=a;return fl;}
__attribute__((noinline)) static u64 shld16c(u16 a,u16 b,u8 c,u64*r){u64 fl;
 __asm__ volatile("shldw %%cl, %w1, %w0\n pushfq\n popq %2" : "+q"(a), "+q"(b), "=r"(fl) : "c"(c) : "cc");*r=a;return fl;}
__attribute__((noinline)) static u64 shrd64c(u64 a,u64 b,u8 c,u64*r){u64 fl;
 __asm__ volatile("shrdq %%cl, %1, %0\n pushfq\n popq %2" : "+q"(a), "+q"(b), "=r"(fl) : "c"(c) : "cc");*r=a;return fl;}
__attribute__((noinline)) static u64 shld64c(u64 a,u64 b,u8 c,u64*r){u64 fl;
 __asm__ volatile("shldq %%cl, %1, %0\n pushfq\n popq %2" : "+q"(a), "+q"(b), "=r"(fl) : "c"(c) : "cc");*r=a;return fl;}
int rt_main(void){
 u64 h=1469598103934665603ULL, r, fl;
 u64 v[]={0x0123456789abcdefull,0xfedcba9876543210ull,0x8000000000000000ull,1,0xffffffffffffffffull};
 for(int i=0;i<5;i++) for(int j=0;j<5;j++){
  u8 c64=(u8)((i*11+j*7)%65);
  { u64 m = (c64==0)?0ULL:0xc5ULL;
    fl=shrd64c(v[i],v[j],c64,&r); h=h*1000003ULL^r^((fl&m)<<7);
    fl=shld64c(v[i],v[j],c64,&r); h=h*1000003ULL^r^((fl&m)<<7); }
  u8 c32=(u8)((i*5+j*3)%32);
  { u64 m = (c32==0)?0ULL:0xc5ULL;
    fl=shrd32c((u32)v[i],(u32)v[j],c32,&r); h=h*1000003ULL^r^((fl&m)<<7); }
  u8 c16=(u8)((i*3+j*2)%16);
  { u64 m = (c16==0)?0ULL:0xc5ULL;
    fl=shld16c((u16)v[i],(u16)v[j],c16,&r); h=h*1000003ULL^r^((fl&m)<<7); }
 }
 fl=shld64i(v[0],v[1],&r); h=h*1000003ULL^r;
 rt_hex("shld_shrd",h); return 0;
}
