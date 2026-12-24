// control_loop: LOOP/JRCXZ/JECXZ loop instructions, nested loops, do-while patterns.
#include "../../../tools/cross/rt.h"
__attribute__((noinline)) static u64 loop_insn(u64 n){ if(!n) return 0; u64 s=0; __asm__ volatile("1: addq %0, %1\n loop 1b" : "+r"(s) : "c"(n) : "cc"); return s + n; }
__attribute__((noinline)) static u64 loopz_insn(u64 n){ if(!n) return 0; u64 i=0; __asm__ volatile("1: incq %0\n loop 1b" : "+r"(i) : "c"(n) : "cc"); return i; }
__attribute__((noinline)) static u64 jrcxz_test(u64 n){ u64 r=0; __asm__ volatile("jrcxz 1f\n incq %0\n 1:" : "+r"(r) : "c"(n) : "cc"); return r; }
int rt_main(void){
 u64 h=1469598103934665603ULL;
 for(u64 n=0;n<40;n++){ h=h*1000003ULL^loop_insn(n)^loopz_insn(n)^jrcxz_test(n); }
 for(u64 i=0;i<50;i++) for(u64 j=0;j<50;j++){ if((i*j)&1) h=h*31+i^j; else h=h*17+j^i; }
 u64 n=1000; while(n>1){ n = (n&1)? 3*n+1 : n>>1; h=h*1000003ULL^n; }
 rt_hex("control_loop",h); return 0;
}
