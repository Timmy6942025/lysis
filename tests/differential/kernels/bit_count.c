// bit_count: POPCNT/LZCNT/TZCNT (BMI1 features; Rosetta 2 and qemu -cpu max execute them).
#include "../../../tools/cross/rt.h"
__attribute__((noinline,target("popcnt"))) static u64 pc64(u64 a){u64 r;__asm__ volatile("popcntq %1, %0":"=r"(r):"r"(a):"cc");return r;}
__attribute__((noinline,target("popcnt"))) static u64 pc32(u32 a){u64 r;__asm__ volatile("popcntl %k1, %k0":"=r"(r):"r"(a):"cc");return r;}
__attribute__((noinline,target("lzcnt"))) static u64 lz64(u64 a){u64 r;__asm__ volatile("lzcntq %1, %0":"=r"(r):"r"(a):"cc");return r;}
__attribute__((noinline,target("bmi"))) static u64 tz64(u64 a){u64 r;__asm__ volatile("tzcntq %1, %0":"=r"(r):"r"(a):"cc");return r;}
int rt_main(void){
 u64 h=1469598103934665603ULL;
 u64 v[]={0,1,2,3,0x8000000000000000ull,0x123456789abcdef0ull,0xffffffffffffffffull,0x5555555555555555ull,0xaaaaaaaaaaaaaaaaull,0x0000000000000100ull};
 for(int i=0;i<10;i++){
  h=h*1000003ULL ^ pc64(v[i]) ^ (pc32((u32)v[i])<<2) ^ (lz64(v[i])<<5) ^ (tz64(v[i])<<9);
 }
 rt_hex("bit_count",h); return 0;
}
