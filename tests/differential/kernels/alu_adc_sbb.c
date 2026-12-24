// alu_adc_sbb: ADC/SBB carry/borrow chains + 128-bit arithmetic (compiles to add/adc, sub/sbb).
#include "../../../tools/cross/rt.h"
__attribute__((noinline)) static u64 adc64(u64 a,u64 b,int cin,u64*r){u64 fl;u64 c=(u64)cin;
 __asm__ volatile("btq %4, %3\n adcq %2, %0\n pushfq\n popq %1":"+q"(a),"=r"(fl):"q"(b),"q"(c),"i"(0):"cc");*r=a;return fl;}
__attribute__((noinline)) static u64 sbb64(u64 a,u64 b,int bin,u64*r){u64 fl;u64 c=(u64)bin;
 __asm__ volatile("btq %4, %3\n sbbq %2, %0\n pushfq\n popq %1":"+q"(a),"=r"(fl):"q"(b),"q"(c),"i"(0):"cc");*r=a;return fl;}
__attribute__((noinline)) static u64 adc32(u32 a,u32 b,int cin,u64*r){u64 fl;u64 c=(u64)cin;
 __asm__ volatile("btq %4, %3\n adcl %k2, %k0\n pushfq\n popq %1":"+q"(a),"=r"(fl):"q"(b),"q"(c),"i"(0):"cc");*r=a;return fl;}
__attribute__((noinline)) static u64 sbb32(u32 a,u32 b,int bin,u64*r){u64 fl;u64 c=(u64)bin;
 __asm__ volatile("btq %4, %3\n sbbl %k2, %k0\n pushfq\n popq %1":"+q"(a),"=r"(fl):"q"(b),"q"(c),"i"(0):"cc");*r=a;return fl;}
typedef unsigned __int128 u128;
int rt_main(void){
 u64 h=1469598103934665603ULL, r, fl;
 u64 v[]={0,1,2,0xffffffffffffffffull,0x7fffffffffffffffull,0x8000000000000000ull,0x123456789abcdef0ull,0xfedcba9876543210ull};
 for(int i=0;i<8;i++) for(int j=0;j<8;j++) for(int c=0;c<2;c++){
  fl=adc64(v[i],v[j],c,&r); h=h*1000003ULL^r^((fl&0xcd5ULL)<<10);
  fl=sbb64(v[i],v[j],c,&r); h=h*1000003ULL^r^((fl&0xcd5ULL)<<10);
  fl=adc32((u32)v[i],(u32)v[j],c,&r); h=h*1000003ULL^r^((fl&0xcd5ULL)<<10);
  fl=sbb32((u32)v[i],(u32)v[j],c,&r); h=h*1000003ULL^r^((fl&0xcd5ULL)<<10);
 }
 for(int i=0;i<8;i++) for(int j=0;j<8;j++){
  u128 a=((u128)v[i]<<64)|v[(i+3)&7], b=((u128)v[j]<<64)|v[(j+5)&7];
  u128 s=a+b, d=a-b;
  h=h*1000003ULL^(u64)s^(u64)(s>>64)*31;
  h=h*1000003ULL^(u64)d^(u64)(d>>64)*37;
 }
 rt_hex("alu_adc_sbb",h); return 0;
}
