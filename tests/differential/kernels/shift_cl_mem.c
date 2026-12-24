// shift_cl_mem: memory-operand shifts/rotates by CL and by 1; flags CF (+OF on 1-bit).
#include "../../../tools/cross/rt.h"
__attribute__((noinline)) static u64 shl_mem(u64 a,u8 c,u64*r){u64 fl;__asm__ volatile("shlq %0\n pushfq\n popq %1":"+q"(a),"=r"(fl)::"cc");*r=a;return fl;}
__attribute__((noinline)) static u64 shl_memc(u64 a,u8 c,u64*r){u64 fl;
 __asm__ volatile("movq %0, -16(%%rsp)\n shlq %%cl, -16(%%rsp)\n movq -16(%%rsp), %0\n pushfq\n popq %1"
   : "+q"(a), "=r"(fl) : "c"(c) : "cc"); *r=a; return fl;}
__attribute__((noinline)) static u64 sar_memc(u64 a,u8 c,u64*r){u64 fl;
 __asm__ volatile("movq %0, -16(%%rsp)\n sarq %%cl, -16(%%rsp)\n movq -16(%%rsp), %0\n pushfq\n popq %1"
   : "+q"(a), "=r"(fl) : "c"(c) : "cc"); *r=a; return fl;}
__attribute__((noinline)) static u64 rol_memc(u64 a,u8 c,u64*r){u64 fl;
 __asm__ volatile("movq %0, -16(%%rsp)\n rolq %%cl, -16(%%rsp)\n movq -16(%%rsp), %0\n pushfq\n popq %1"
   : "+q"(a), "=r"(fl) : "c"(c) : "cc"); *r=a; return fl;}
__attribute__((noinline)) static u64 rcr1(u64 a,int cin,u64*r){u64 fl;
 if(cin) __asm__ volatile("stc\n rcrq %0\n pushfq\n popq %1":"+q"(a),"=r"(fl)::"cc");
 else __asm__ volatile("clc\n rcrq %0\n pushfq\n popq %1":"+q"(a),"=r"(fl)::"cc");
 *r=a; return fl;}
__attribute__((noinline)) static u64 rcl1(u64 a,int cin,u64*r){u64 fl;
 if(cin) __asm__ volatile("stc\n rclq %0\n pushfq\n popq %1":"+q"(a),"=r"(fl)::"cc");
 else __asm__ volatile("clc\n rclq %0\n pushfq\n popq %1":"+q"(a),"=r"(fl)::"cc");
 *r=a; return fl;}
int rt_main(void){
 u64 h=1469598103934665603ULL, r, fl;
 u64 v[]={0x8000000000000001ull,0x123456789abcdef0ull,0xffffffffffffffffull,0x7fffffffffffffffull,1};
 for(int i=0;i<5;i++) for(int c=0;c<=65;c++){
  u64 m=(c==1)?0xcc5ULL:0x4c5ULL;
  fl=shl_mem(v[i],c,&r); h=h*1000003ULL^r^((fl&m)<<6);
  fl=shl_memc(v[i],(u8)c,&r); h=h*1000003ULL^r^((fl&m)<<6);
  fl=sar_memc(v[i],(u8)c,&r); h=h*1000003ULL^r^((fl&m)<<6);
  { u64 m2=(c==1)?0x801ULL:0x1ULL; fl=rol_memc(v[i],(u8)c,&r); h=h*1000003ULL^r^((fl&m2)<<6); }
  { u64 m2=(c==0)?0:(c==1?0x801ULL:0x1ULL); (void)m2; }
 }
 for(int i=0;i<5;i++) for(int c=0;c<2;c++){
  fl=rcr1(v[i],c,&r); h=h*1000003ULL^r^((fl&0x801ULL)<<8);
  fl=rcl1(v[i],c,&r); h=h*1000003ULL^r^((fl&0x801ULL)<<8);
 }
 rt_hex("shift_cl_mem",h); return 0;
}
