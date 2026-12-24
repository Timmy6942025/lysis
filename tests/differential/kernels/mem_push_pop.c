// mem_push_pop: PUSH/POP ordering, RSP-relative addressing, stack frame layout.
#include "../../../tools/cross/rt.h"
__attribute__((noinline)) static u64 pushpop(u64 a,u64 b,u64 c){ u64 o1,o2,o3;
 __asm__ volatile("pushq %3\n pushq %4\n pushq %5\n popq %0\n popq %1\n popq %2" : "=r"(o1),"=r"(o2),"=r"(o3) : "r"(a),"r"(b),"r"(c) : "memory"); return o1*3+o2*5+o3*7; }
__attribute__((noinline)) static u64 rsp_rel(u64 a){ u64 r; __asm__ volatile("pushq %1\n movq (%%rsp), %0\n popq %%rax" : "=r"(r) : "r"(a) : "rax", "memory"); return r; }
__attribute__((noinline)) static u64 xchg_stack(u64 a,u64 b){ u64 lo=a,hi=b;
 __asm__ volatile("pushq %1\n pushq %0\n popq %1\n popq %0" : "+r"(lo), "+r"(hi) : : "memory"); return lo*13+hi; }
int rt_main(void){
 u64 h=1469598103934665603ULL;
 for(u64 i=0;i<40;i++){ h=h*1000003ULL^pushpop(i,i*3+1,i*7+2)^rsp_rel(i*0x1111+3)^xchg_stack(i,i^0x5555); }
 rt_hex("mem_push_pop",h); return 0;
}
