#include "../../../tools/cross/rt.h"
// gen_jcc: all 16 Jcc conditions over 16 flag patterns (CF PF AF ZF SF OF).
static u64 flagval[16];
__attribute__((noinline)) static u64 j_o(u64 fl){
 u64 r; __asm__ volatile("pushq %1\n popfq\n xor %%eax, %%eax\n jo 1f\n inc %%eax\n 1:\n"
  : "=a"(r) : "r"(fl) : "cc"); return r;}
__attribute__((noinline)) static u64 j_no(u64 fl){
 u64 r; __asm__ volatile("pushq %1\n popfq\n xor %%eax, %%eax\n jno 1f\n inc %%eax\n 1:\n"
  : "=a"(r) : "r"(fl) : "cc"); return r;}
__attribute__((noinline)) static u64 j_b(u64 fl){
 u64 r; __asm__ volatile("pushq %1\n popfq\n xor %%eax, %%eax\n jb 1f\n inc %%eax\n 1:\n"
  : "=a"(r) : "r"(fl) : "cc"); return r;}
__attribute__((noinline)) static u64 j_ae(u64 fl){
 u64 r; __asm__ volatile("pushq %1\n popfq\n xor %%eax, %%eax\n jae 1f\n inc %%eax\n 1:\n"
  : "=a"(r) : "r"(fl) : "cc"); return r;}
__attribute__((noinline)) static u64 j_e(u64 fl){
 u64 r; __asm__ volatile("pushq %1\n popfq\n xor %%eax, %%eax\n je 1f\n inc %%eax\n 1:\n"
  : "=a"(r) : "r"(fl) : "cc"); return r;}
__attribute__((noinline)) static u64 j_ne(u64 fl){
 u64 r; __asm__ volatile("pushq %1\n popfq\n xor %%eax, %%eax\n jne 1f\n inc %%eax\n 1:\n"
  : "=a"(r) : "r"(fl) : "cc"); return r;}
__attribute__((noinline)) static u64 j_be(u64 fl){
 u64 r; __asm__ volatile("pushq %1\n popfq\n xor %%eax, %%eax\n jbe 1f\n inc %%eax\n 1:\n"
  : "=a"(r) : "r"(fl) : "cc"); return r;}
__attribute__((noinline)) static u64 j_a(u64 fl){
 u64 r; __asm__ volatile("pushq %1\n popfq\n xor %%eax, %%eax\n ja 1f\n inc %%eax\n 1:\n"
  : "=a"(r) : "r"(fl) : "cc"); return r;}
__attribute__((noinline)) static u64 j_s(u64 fl){
 u64 r; __asm__ volatile("pushq %1\n popfq\n xor %%eax, %%eax\n js 1f\n inc %%eax\n 1:\n"
  : "=a"(r) : "r"(fl) : "cc"); return r;}
__attribute__((noinline)) static u64 j_ns(u64 fl){
 u64 r; __asm__ volatile("pushq %1\n popfq\n xor %%eax, %%eax\n jns 1f\n inc %%eax\n 1:\n"
  : "=a"(r) : "r"(fl) : "cc"); return r;}
__attribute__((noinline)) static u64 j_p(u64 fl){
 u64 r; __asm__ volatile("pushq %1\n popfq\n xor %%eax, %%eax\n jp 1f\n inc %%eax\n 1:\n"
  : "=a"(r) : "r"(fl) : "cc"); return r;}
__attribute__((noinline)) static u64 j_np(u64 fl){
 u64 r; __asm__ volatile("pushq %1\n popfq\n xor %%eax, %%eax\n jnp 1f\n inc %%eax\n 1:\n"
  : "=a"(r) : "r"(fl) : "cc"); return r;}
__attribute__((noinline)) static u64 j_l(u64 fl){
 u64 r; __asm__ volatile("pushq %1\n popfq\n xor %%eax, %%eax\n jl 1f\n inc %%eax\n 1:\n"
  : "=a"(r) : "r"(fl) : "cc"); return r;}
__attribute__((noinline)) static u64 j_ge(u64 fl){
 u64 r; __asm__ volatile("pushq %1\n popfq\n xor %%eax, %%eax\n jge 1f\n inc %%eax\n 1:\n"
  : "=a"(r) : "r"(fl) : "cc"); return r;}
__attribute__((noinline)) static u64 j_le(u64 fl){
 u64 r; __asm__ volatile("pushq %1\n popfq\n xor %%eax, %%eax\n jle 1f\n inc %%eax\n 1:\n"
  : "=a"(r) : "r"(fl) : "cc"); return r;}
__attribute__((noinline)) static u64 j_g(u64 fl){
 u64 r; __asm__ volatile("pushq %1\n popfq\n xor %%eax, %%eax\n jg 1f\n inc %%eax\n 1:\n"
  : "=a"(r) : "r"(fl) : "cc"); return r;}
static u64 pat(int i){ u64 f=0x2; if(i&1)f|=0x1; if(i&2)f|=0x4; if(i&4)f|=0x40; if(i&8)f|=0x80; if(i&16)f|=0x800; if(i&32)f|=0x10; return f; }
int rt_main(void){ u64 h = 1469598103934665603ULL; int c[16];
 for(int i=0;i<16;i++) c[i] = (int)j_o(pat(i));
 h = h*131 + (c[0]|c[1]<<1|c[2]<<2|c[3]<<3|c[4]<<4|c[5]<<5|c[6]<<6|c[7]<<7|c[8]<<8|c[9]<<9|c[10]<<10|c[11]<<11|c[12]<<12|c[13]<<13|c[14]<<14|c[15]<<15);
 for(int i=0;i<16;i++) c[i] = (int)j_no(pat(i));
 h = h*131 + (c[0]|c[1]<<1|c[2]<<2|c[3]<<3|c[4]<<4|c[5]<<5|c[6]<<6|c[7]<<7|c[8]<<8|c[9]<<9|c[10]<<10|c[11]<<11|c[12]<<12|c[13]<<13|c[14]<<14|c[15]<<15);
 for(int i=0;i<16;i++) c[i] = (int)j_b(pat(i));
 h = h*131 + (c[0]|c[1]<<1|c[2]<<2|c[3]<<3|c[4]<<4|c[5]<<5|c[6]<<6|c[7]<<7|c[8]<<8|c[9]<<9|c[10]<<10|c[11]<<11|c[12]<<12|c[13]<<13|c[14]<<14|c[15]<<15);
 for(int i=0;i<16;i++) c[i] = (int)j_ae(pat(i));
 h = h*131 + (c[0]|c[1]<<1|c[2]<<2|c[3]<<3|c[4]<<4|c[5]<<5|c[6]<<6|c[7]<<7|c[8]<<8|c[9]<<9|c[10]<<10|c[11]<<11|c[12]<<12|c[13]<<13|c[14]<<14|c[15]<<15);
 for(int i=0;i<16;i++) c[i] = (int)j_e(pat(i));
 h = h*131 + (c[0]|c[1]<<1|c[2]<<2|c[3]<<3|c[4]<<4|c[5]<<5|c[6]<<6|c[7]<<7|c[8]<<8|c[9]<<9|c[10]<<10|c[11]<<11|c[12]<<12|c[13]<<13|c[14]<<14|c[15]<<15);
 for(int i=0;i<16;i++) c[i] = (int)j_ne(pat(i));
 h = h*131 + (c[0]|c[1]<<1|c[2]<<2|c[3]<<3|c[4]<<4|c[5]<<5|c[6]<<6|c[7]<<7|c[8]<<8|c[9]<<9|c[10]<<10|c[11]<<11|c[12]<<12|c[13]<<13|c[14]<<14|c[15]<<15);
 for(int i=0;i<16;i++) c[i] = (int)j_be(pat(i));
 h = h*131 + (c[0]|c[1]<<1|c[2]<<2|c[3]<<3|c[4]<<4|c[5]<<5|c[6]<<6|c[7]<<7|c[8]<<8|c[9]<<9|c[10]<<10|c[11]<<11|c[12]<<12|c[13]<<13|c[14]<<14|c[15]<<15);
 for(int i=0;i<16;i++) c[i] = (int)j_a(pat(i));
 h = h*131 + (c[0]|c[1]<<1|c[2]<<2|c[3]<<3|c[4]<<4|c[5]<<5|c[6]<<6|c[7]<<7|c[8]<<8|c[9]<<9|c[10]<<10|c[11]<<11|c[12]<<12|c[13]<<13|c[14]<<14|c[15]<<15);
 for(int i=0;i<16;i++) c[i] = (int)j_s(pat(i));
 h = h*131 + (c[0]|c[1]<<1|c[2]<<2|c[3]<<3|c[4]<<4|c[5]<<5|c[6]<<6|c[7]<<7|c[8]<<8|c[9]<<9|c[10]<<10|c[11]<<11|c[12]<<12|c[13]<<13|c[14]<<14|c[15]<<15);
 for(int i=0;i<16;i++) c[i] = (int)j_ns(pat(i));
 h = h*131 + (c[0]|c[1]<<1|c[2]<<2|c[3]<<3|c[4]<<4|c[5]<<5|c[6]<<6|c[7]<<7|c[8]<<8|c[9]<<9|c[10]<<10|c[11]<<11|c[12]<<12|c[13]<<13|c[14]<<14|c[15]<<15);
 for(int i=0;i<16;i++) c[i] = (int)j_p(pat(i));
 h = h*131 + (c[0]|c[1]<<1|c[2]<<2|c[3]<<3|c[4]<<4|c[5]<<5|c[6]<<6|c[7]<<7|c[8]<<8|c[9]<<9|c[10]<<10|c[11]<<11|c[12]<<12|c[13]<<13|c[14]<<14|c[15]<<15);
 for(int i=0;i<16;i++) c[i] = (int)j_np(pat(i));
 h = h*131 + (c[0]|c[1]<<1|c[2]<<2|c[3]<<3|c[4]<<4|c[5]<<5|c[6]<<6|c[7]<<7|c[8]<<8|c[9]<<9|c[10]<<10|c[11]<<11|c[12]<<12|c[13]<<13|c[14]<<14|c[15]<<15);
 for(int i=0;i<16;i++) c[i] = (int)j_l(pat(i));
 h = h*131 + (c[0]|c[1]<<1|c[2]<<2|c[3]<<3|c[4]<<4|c[5]<<5|c[6]<<6|c[7]<<7|c[8]<<8|c[9]<<9|c[10]<<10|c[11]<<11|c[12]<<12|c[13]<<13|c[14]<<14|c[15]<<15);
 for(int i=0;i<16;i++) c[i] = (int)j_ge(pat(i));
 h = h*131 + (c[0]|c[1]<<1|c[2]<<2|c[3]<<3|c[4]<<4|c[5]<<5|c[6]<<6|c[7]<<7|c[8]<<8|c[9]<<9|c[10]<<10|c[11]<<11|c[12]<<12|c[13]<<13|c[14]<<14|c[15]<<15);
 for(int i=0;i<16;i++) c[i] = (int)j_le(pat(i));
 h = h*131 + (c[0]|c[1]<<1|c[2]<<2|c[3]<<3|c[4]<<4|c[5]<<5|c[6]<<6|c[7]<<7|c[8]<<8|c[9]<<9|c[10]<<10|c[11]<<11|c[12]<<12|c[13]<<13|c[14]<<14|c[15]<<15);
 for(int i=0;i<16;i++) c[i] = (int)j_g(pat(i));
 h = h*131 + (c[0]|c[1]<<1|c[2]<<2|c[3]<<3|c[4]<<4|c[5]<<5|c[6]<<6|c[7]<<7|c[8]<<8|c[9]<<9|c[10]<<10|c[11]<<11|c[12]<<12|c[13]<<13|c[14]<<14|c[15]<<15);
 rt_hex("gen_jcc", h); return 0; }
