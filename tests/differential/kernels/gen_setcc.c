#include "../../../tools/cross/rt.h"
// gen_setcc: all 16 SETcc conditions over 16 flag patterns.
static u64 pat(int i){ u64 f=0x2; if(i&1)f|=0x1; if(i&2)f|=0x4; if(i&4)f|=0x40; if(i&8)f|=0x80; if(i&16)f|=0x800; if(i&32)f|=0x10; return f; }
__attribute__((noinline)) static u64 s_o(u64 fl){u64 r;
 __asm__ volatile("xor %%eax, %%eax\n pushq %1\n popfq\n seto %%al\n"
  : "=a"(r) : "r"(fl) : "cc"); return r & 0xff;}
__attribute__((noinline)) static u64 s_no(u64 fl){u64 r;
 __asm__ volatile("xor %%eax, %%eax\n pushq %1\n popfq\n setno %%al\n"
  : "=a"(r) : "r"(fl) : "cc"); return r & 0xff;}
__attribute__((noinline)) static u64 s_b(u64 fl){u64 r;
 __asm__ volatile("xor %%eax, %%eax\n pushq %1\n popfq\n setb %%al\n"
  : "=a"(r) : "r"(fl) : "cc"); return r & 0xff;}
__attribute__((noinline)) static u64 s_ae(u64 fl){u64 r;
 __asm__ volatile("xor %%eax, %%eax\n pushq %1\n popfq\n setae %%al\n"
  : "=a"(r) : "r"(fl) : "cc"); return r & 0xff;}
__attribute__((noinline)) static u64 s_e(u64 fl){u64 r;
 __asm__ volatile("xor %%eax, %%eax\n pushq %1\n popfq\n sete %%al\n"
  : "=a"(r) : "r"(fl) : "cc"); return r & 0xff;}
__attribute__((noinline)) static u64 s_ne(u64 fl){u64 r;
 __asm__ volatile("xor %%eax, %%eax\n pushq %1\n popfq\n setne %%al\n"
  : "=a"(r) : "r"(fl) : "cc"); return r & 0xff;}
__attribute__((noinline)) static u64 s_be(u64 fl){u64 r;
 __asm__ volatile("xor %%eax, %%eax\n pushq %1\n popfq\n setbe %%al\n"
  : "=a"(r) : "r"(fl) : "cc"); return r & 0xff;}
__attribute__((noinline)) static u64 s_a(u64 fl){u64 r;
 __asm__ volatile("xor %%eax, %%eax\n pushq %1\n popfq\n seta %%al\n"
  : "=a"(r) : "r"(fl) : "cc"); return r & 0xff;}
__attribute__((noinline)) static u64 s_s(u64 fl){u64 r;
 __asm__ volatile("xor %%eax, %%eax\n pushq %1\n popfq\n sets %%al\n"
  : "=a"(r) : "r"(fl) : "cc"); return r & 0xff;}
__attribute__((noinline)) static u64 s_ns(u64 fl){u64 r;
 __asm__ volatile("xor %%eax, %%eax\n pushq %1\n popfq\n setns %%al\n"
  : "=a"(r) : "r"(fl) : "cc"); return r & 0xff;}
__attribute__((noinline)) static u64 s_p(u64 fl){u64 r;
 __asm__ volatile("xor %%eax, %%eax\n pushq %1\n popfq\n setp %%al\n"
  : "=a"(r) : "r"(fl) : "cc"); return r & 0xff;}
__attribute__((noinline)) static u64 s_np(u64 fl){u64 r;
 __asm__ volatile("xor %%eax, %%eax\n pushq %1\n popfq\n setnp %%al\n"
  : "=a"(r) : "r"(fl) : "cc"); return r & 0xff;}
__attribute__((noinline)) static u64 s_l(u64 fl){u64 r;
 __asm__ volatile("xor %%eax, %%eax\n pushq %1\n popfq\n setl %%al\n"
  : "=a"(r) : "r"(fl) : "cc"); return r & 0xff;}
__attribute__((noinline)) static u64 s_ge(u64 fl){u64 r;
 __asm__ volatile("xor %%eax, %%eax\n pushq %1\n popfq\n setge %%al\n"
  : "=a"(r) : "r"(fl) : "cc"); return r & 0xff;}
__attribute__((noinline)) static u64 s_le(u64 fl){u64 r;
 __asm__ volatile("xor %%eax, %%eax\n pushq %1\n popfq\n setle %%al\n"
  : "=a"(r) : "r"(fl) : "cc"); return r & 0xff;}
__attribute__((noinline)) static u64 s_g(u64 fl){u64 r;
 __asm__ volatile("xor %%eax, %%eax\n pushq %1\n popfq\n setg %%al\n"
  : "=a"(r) : "r"(fl) : "cc"); return r & 0xff;}
int rt_main(void){ u64 h = 1469598103934665603ULL; u64 m;
 { u64 m2=0; for(int i=0;i<16;i++) m2 = m2*2 + s_o(pat(i)); h = h*131 ^ m2; }
 { u64 m2=0; for(int i=0;i<16;i++) m2 = m2*2 + s_no(pat(i)); h = h*131 ^ m2; }
 { u64 m2=0; for(int i=0;i<16;i++) m2 = m2*2 + s_b(pat(i)); h = h*131 ^ m2; }
 { u64 m2=0; for(int i=0;i<16;i++) m2 = m2*2 + s_ae(pat(i)); h = h*131 ^ m2; }
 { u64 m2=0; for(int i=0;i<16;i++) m2 = m2*2 + s_e(pat(i)); h = h*131 ^ m2; }
 { u64 m2=0; for(int i=0;i<16;i++) m2 = m2*2 + s_ne(pat(i)); h = h*131 ^ m2; }
 { u64 m2=0; for(int i=0;i<16;i++) m2 = m2*2 + s_be(pat(i)); h = h*131 ^ m2; }
 { u64 m2=0; for(int i=0;i<16;i++) m2 = m2*2 + s_a(pat(i)); h = h*131 ^ m2; }
 { u64 m2=0; for(int i=0;i<16;i++) m2 = m2*2 + s_s(pat(i)); h = h*131 ^ m2; }
 { u64 m2=0; for(int i=0;i<16;i++) m2 = m2*2 + s_ns(pat(i)); h = h*131 ^ m2; }
 { u64 m2=0; for(int i=0;i<16;i++) m2 = m2*2 + s_p(pat(i)); h = h*131 ^ m2; }
 { u64 m2=0; for(int i=0;i<16;i++) m2 = m2*2 + s_np(pat(i)); h = h*131 ^ m2; }
 { u64 m2=0; for(int i=0;i<16;i++) m2 = m2*2 + s_l(pat(i)); h = h*131 ^ m2; }
 { u64 m2=0; for(int i=0;i<16;i++) m2 = m2*2 + s_ge(pat(i)); h = h*131 ^ m2; }
 { u64 m2=0; for(int i=0;i<16;i++) m2 = m2*2 + s_le(pat(i)); h = h*131 ^ m2; }
 { u64 m2=0; for(int i=0;i<16;i++) m2 = m2*2 + s_g(pat(i)); h = h*131 ^ m2; }
 rt_hex("gen_setcc", h); return 0; }
