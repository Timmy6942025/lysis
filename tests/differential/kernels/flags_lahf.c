// flags_lahf: LAHF/SAHF round-trip and PUSHFQ/POPFQ of CF/PF/AF/ZF/SF/OF.
#include "../../../tools/cross/rt.h"
__attribute__((noinline)) static u64 SetFlags(u64 fl){ u64 r;
 __asm__ volatile("pushq %1\n popfq\n pushfq\n popq %0" : "=r"(r) : "r"(fl) : "cc"); return r & 0xcd5; }
__attribute__((noinline)) static u64 lahf_after(u64 fl){ u64 r;
 __asm__ volatile("pushq %1\n popfq\n lahf\n movzbl %%ah, %%eax" : "=a"(r) : "r"(fl) : "cc"); return r; }
__attribute__((noinline)) static u64 sahf_after(u8 ah){ u64 fl;
 __asm__ volatile("movb %b1, %%ah\n sahf\n pushfq\n popq %0" : "=r"(fl) : "q"((u64)ah) : "rax", "cc"); return fl & 0xcd5; }
__attribute__((noinline)) static u64 adc_flags(u64 a,u64 b,int cin,u64*r){ u64 fl; u64 c=(u64)cin;
 __asm__ volatile("btq %4, %3\n adcq %2, %0\n pushfq\n popq %1" : "+q"(a), "=r"(fl) : "q"(b), "q"(c), "i"(0) : "cc"); *r=a; return fl & 0xcd5; }
int rt_main(void){
 u64 h=1469598103934665603ULL, r;
 for(int i=0;i<128;i++){
  u64 f = 0x2 | ((u64)(i&1)) | ((u64)(i&2)<<1) | ((u64)(i&4)<<2) | ((u64)(i&8)<<3) | ((u64)(i&16)<<3) | ((u64)(i&32)<<6) | ((u64)(i&64)<<5);
  h = h*131 ^ SetFlags(f) ^ (lahf_after(f) << 7) ^ (sahf_after((u8)lahf_after(f)) << 13);
 }
 // ADC/SBB generated AF/CF/OF/PF via defined arithmetic
 u64 v[]={0,1,0x7f,0x80,0xff,0x7fffffffffffffffull,0x8000000000000000ull,0xffffffffffffffffull};
 for(int i=0;i<8;i++) for(int j=0;j<8;j++) for(int c=0;c<2;c++){
  h=h*1000003ULL ^ adc_flags(v[i],v[j],c,&r) ^ (r<<5);
 }
 rt_hex("flags_lahf",h); return 0;
}
