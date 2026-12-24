// flags_inc_dec: INC/DEC preserve CF; flags from NEG; PUSHF/POPF round trip.
#include "../../../tools/cross/rt.h"
__attribute__((noinline)) static u64 inc_keep_cf(u64 a,int cin,u64*r){u64 fl;u64 c=(u64)cin;
 __asm__ volatile("btq %4, %3\n incq %0\n pushfq\n popq %1":"+q"(a),"=r"(fl):"q"(c),"q"(c),"i"(0):"cc");*r=a;return fl;}
__attribute__((noinline)) static u64 dec_keep_cf(u64 a,int cin,u64*r){u64 fl;u64 c=(u64)cin;
 __asm__ volatile("btq %4, %3\n decq %0\n pushfq\n popq %1":"+q"(a),"=r"(fl):"q"(c),"q"(c),"i"(0):"cc");*r=a;return fl;}
__attribute__((noinline)) static u64 incb(u8 a,u64*r){u64 fl;__asm__ volatile("incb %b0\n pushfq\n popq %1":"+q"(a),"=r"(fl)::"cc");*r=a;return fl;}
__attribute__((noinline)) static u64 decw(u16 a,u64*r){u64 fl;__asm__ volatile("decw %w0\n pushfq\n popq %1":"+q"(a),"=r"(fl)::"cc");*r=a;return fl;}
__attribute__((noinline)) static u64 negl(u32 a,u64*r){u64 fl;__asm__ volatile("negl %k0\n pushfq\n popq %1":"+q"(a),"=r"(fl)::"cc");*r=a;return fl;}
int rt_main(void){
 u64 h=1469598103934665603ULL, r, fl;
 u64 v[]={0,1,0x7fffffffffffffffull,0x8000000000000000ull,0xffffffffffffffffull,2,0x7f};
 for(int i=0;i<7;i++) for(int c=0;c<2;c++){
  fl=inc_keep_cf(v[i],c,&r); h=h*1000003ULL^r^((fl&0xcd5ULL)<<8);
  fl=dec_keep_cf(v[i],c,&r); h=h*1000003ULL^r^((fl&0xcd5ULL)<<8);
 }
 for(int i=0;i<7;i++){
  fl=incb((u8)v[i],&r); h=h*1000003ULL^r^((fl&0xcd5ULL)<<8);
  fl=decw((u16)v[i],&r); h=h*1000003ULL^r^((fl&0xcd5ULL)<<8);
  fl=negl((u32)v[i],&r); h=h*1000003ULL^r^((fl&0xcd5ULL)<<8);
 }
 rt_hex("flags_inc_dec",h); return 0;
}
