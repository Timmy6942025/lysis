#include "../../../tools/cross/rt.h"
// gen_cmov: all 16 CMOVcc conditions over 16 flag patterns.
static u64 pat(int i){ u64 f=0x2; if(i&1)f|=0x1; if(i&2)f|=0x4; if(i&4)f|=0x40; if(i&8)f|=0x80; if(i&16)f|=0x800; if(i&32)f|=0x10; return f; }
__attribute__((noinline)) static u64 c_o(u64 fl){u64 r=0x1111111111111111ULL, s=0x2222222222222222ULL;
 __asm__ volatile("pushq %2\n popfq\n cmovo %1, %0\n"
  : "+r"(r) : "r"(s), "r"(fl) : "cc"); return r;}
__attribute__((noinline)) static u64 c_no(u64 fl){u64 r=0x1111111111111111ULL, s=0x2222222222222222ULL;
 __asm__ volatile("pushq %2\n popfq\n cmovno %1, %0\n"
  : "+r"(r) : "r"(s), "r"(fl) : "cc"); return r;}
__attribute__((noinline)) static u64 c_b(u64 fl){u64 r=0x1111111111111111ULL, s=0x2222222222222222ULL;
 __asm__ volatile("pushq %2\n popfq\n cmovb %1, %0\n"
  : "+r"(r) : "r"(s), "r"(fl) : "cc"); return r;}
__attribute__((noinline)) static u64 c_ae(u64 fl){u64 r=0x1111111111111111ULL, s=0x2222222222222222ULL;
 __asm__ volatile("pushq %2\n popfq\n cmovae %1, %0\n"
  : "+r"(r) : "r"(s), "r"(fl) : "cc"); return r;}
__attribute__((noinline)) static u64 c_e(u64 fl){u64 r=0x1111111111111111ULL, s=0x2222222222222222ULL;
 __asm__ volatile("pushq %2\n popfq\n cmove %1, %0\n"
  : "+r"(r) : "r"(s), "r"(fl) : "cc"); return r;}
__attribute__((noinline)) static u64 c_ne(u64 fl){u64 r=0x1111111111111111ULL, s=0x2222222222222222ULL;
 __asm__ volatile("pushq %2\n popfq\n cmovne %1, %0\n"
  : "+r"(r) : "r"(s), "r"(fl) : "cc"); return r;}
__attribute__((noinline)) static u64 c_be(u64 fl){u64 r=0x1111111111111111ULL, s=0x2222222222222222ULL;
 __asm__ volatile("pushq %2\n popfq\n cmovbe %1, %0\n"
  : "+r"(r) : "r"(s), "r"(fl) : "cc"); return r;}
__attribute__((noinline)) static u64 c_a(u64 fl){u64 r=0x1111111111111111ULL, s=0x2222222222222222ULL;
 __asm__ volatile("pushq %2\n popfq\n cmova %1, %0\n"
  : "+r"(r) : "r"(s), "r"(fl) : "cc"); return r;}
__attribute__((noinline)) static u64 c_s(u64 fl){u64 r=0x1111111111111111ULL, s=0x2222222222222222ULL;
 __asm__ volatile("pushq %2\n popfq\n cmovs %1, %0\n"
  : "+r"(r) : "r"(s), "r"(fl) : "cc"); return r;}
__attribute__((noinline)) static u64 c_ns(u64 fl){u64 r=0x1111111111111111ULL, s=0x2222222222222222ULL;
 __asm__ volatile("pushq %2\n popfq\n cmovns %1, %0\n"
  : "+r"(r) : "r"(s), "r"(fl) : "cc"); return r;}
__attribute__((noinline)) static u64 c_p(u64 fl){u64 r=0x1111111111111111ULL, s=0x2222222222222222ULL;
 __asm__ volatile("pushq %2\n popfq\n cmovp %1, %0\n"
  : "+r"(r) : "r"(s), "r"(fl) : "cc"); return r;}
__attribute__((noinline)) static u64 c_np(u64 fl){u64 r=0x1111111111111111ULL, s=0x2222222222222222ULL;
 __asm__ volatile("pushq %2\n popfq\n cmovnp %1, %0\n"
  : "+r"(r) : "r"(s), "r"(fl) : "cc"); return r;}
__attribute__((noinline)) static u64 c_l(u64 fl){u64 r=0x1111111111111111ULL, s=0x2222222222222222ULL;
 __asm__ volatile("pushq %2\n popfq\n cmovl %1, %0\n"
  : "+r"(r) : "r"(s), "r"(fl) : "cc"); return r;}
__attribute__((noinline)) static u64 c_ge(u64 fl){u64 r=0x1111111111111111ULL, s=0x2222222222222222ULL;
 __asm__ volatile("pushq %2\n popfq\n cmovge %1, %0\n"
  : "+r"(r) : "r"(s), "r"(fl) : "cc"); return r;}
__attribute__((noinline)) static u64 c_le(u64 fl){u64 r=0x1111111111111111ULL, s=0x2222222222222222ULL;
 __asm__ volatile("pushq %2\n popfq\n cmovle %1, %0\n"
  : "+r"(r) : "r"(s), "r"(fl) : "cc"); return r;}
__attribute__((noinline)) static u64 c_g(u64 fl){u64 r=0x1111111111111111ULL, s=0x2222222222222222ULL;
 __asm__ volatile("pushq %2\n popfq\n cmovg %1, %0\n"
  : "+r"(r) : "r"(s), "r"(fl) : "cc"); return r;}
int rt_main(void){ u64 h = 1469598103934665603ULL;
 { u64 m=0; for(int i=0;i<16;i++) m = m*3 + c_o(pat(i)); h = h*131 ^ m; }
 { u64 m=0; for(int i=0;i<16;i++) m = m*3 + c_no(pat(i)); h = h*131 ^ m; }
 { u64 m=0; for(int i=0;i<16;i++) m = m*3 + c_b(pat(i)); h = h*131 ^ m; }
 { u64 m=0; for(int i=0;i<16;i++) m = m*3 + c_ae(pat(i)); h = h*131 ^ m; }
 { u64 m=0; for(int i=0;i<16;i++) m = m*3 + c_e(pat(i)); h = h*131 ^ m; }
 { u64 m=0; for(int i=0;i<16;i++) m = m*3 + c_ne(pat(i)); h = h*131 ^ m; }
 { u64 m=0; for(int i=0;i<16;i++) m = m*3 + c_be(pat(i)); h = h*131 ^ m; }
 { u64 m=0; for(int i=0;i<16;i++) m = m*3 + c_a(pat(i)); h = h*131 ^ m; }
 { u64 m=0; for(int i=0;i<16;i++) m = m*3 + c_s(pat(i)); h = h*131 ^ m; }
 { u64 m=0; for(int i=0;i<16;i++) m = m*3 + c_ns(pat(i)); h = h*131 ^ m; }
 { u64 m=0; for(int i=0;i<16;i++) m = m*3 + c_p(pat(i)); h = h*131 ^ m; }
 { u64 m=0; for(int i=0;i<16;i++) m = m*3 + c_np(pat(i)); h = h*131 ^ m; }
 { u64 m=0; for(int i=0;i<16;i++) m = m*3 + c_l(pat(i)); h = h*131 ^ m; }
 { u64 m=0; for(int i=0;i<16;i++) m = m*3 + c_ge(pat(i)); h = h*131 ^ m; }
 { u64 m=0; for(int i=0;i<16;i++) m = m*3 + c_le(pat(i)); h = h*131 ^ m; }
 { u64 m=0; for(int i=0;i<16;i++) m = m*3 + c_g(pat(i)); h = h*131 ^ m; }
 rt_hex("gen_cmov", h); return 0; }
