// bit_bmi: ANDN/BEXTR/BLSI/BLSMSK/BLSR (BMI1) and PEXT/PDEP (BMI2) + MULX.
#include "../../../tools/cross/rt.h"
__attribute__((noinline,target("bmi"))) static u64 andn(u64 a,u64 b){u64 r;__asm__ volatile("andnq %2, %1, %0":"=r"(r):"r"(a),"r"(b));return r;}
__attribute__((noinline,target("bmi"))) static u64 bextr(u64 a,u64 c){u64 r;__asm__ volatile("bextrq %2, %1, %0":"=r"(r):"r"(a),"r"(c));return r;}
__attribute__((noinline,target("bmi"))) static u64 blsi(u64 a){u64 r;__asm__ volatile("blsiq %1, %0":"=r"(r):"r"(a):"cc");return r;}
__attribute__((noinline,target("bmi"))) static u64 blsmsk(u64 a){u64 r;__asm__ volatile("blsmskq %1, %0":"=r"(r):"r"(a):"cc");return r;}
__attribute__((noinline,target("bmi"))) static u64 blsr(u64 a){u64 r;__asm__ volatile("blsrq %1, %0":"=r"(r):"r"(a):"cc");return r;}
__attribute__((noinline,target("bmi2"))) static u64 pext(u64 a,u64 m){u64 r;__asm__ volatile("pextq %2, %1, %0":"=r"(r):"r"(a),"r"(m));return r;}
__attribute__((noinline,target("bmi2"))) static u64 pdep(u64 a,u64 m){u64 r;__asm__ volatile("pdepq %2, %1, %0":"=r"(r):"r"(a),"r"(m));return r;}
__attribute__((noinline,target("bmi2"))) static void mulx(u64 a,u64 b,u64*lo,u64*hi){u64 l,h;__asm__ volatile("mulxq %3, %0, %1":"=r"(l),"=r"(h):"d"(a),"r"(b):"cc");*lo=l;*hi=h;}
int rt_main(void){
 u64 h=1469598103934665603ULL, lo, hi;
 u64 v[]={0,1,2,3,0x8000000000000000ull,0x123456789abcdef0ull,0xffffffffffffffffull,0x5555555555555555ull,0xf0f0f0f0f0f0f0f0ull};
 u64 m[]={0xffffffffffffffffull,0x0f0f0f0f0f0f0f0full,0x8000000000000001ull,0x5555555555555555ull};
 for(int i=0;i<9;i++) for(int j=0;j<4;j++){
  h=h*1000003ULL ^ andn(v[i],v[j]) ^ bextr(v[i],((u64)(j*17)<<32)|13) ^ blsi(v[i]) ^ blsmsk(v[i]) ^ blsr(v[i]);
  h=h*1000003ULL ^ pext(v[i],m[j]) ^ (pdep(v[i],m[j])*31);
 }
 for(int i=0;i<9;i++) for(int j=0;j<4;j++){ mulx(v[i],m[j],&lo,&hi); h=h*1000003ULL ^ lo ^ (hi*131); }
 rt_hex("bit_bmi",h); return 0;
}
