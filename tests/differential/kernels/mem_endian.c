// mem_endian: BSWAP, unaligned loads/stores, byte-granular reassembly, MOVBE if available.
#include "../../../tools/cross/rt.h"
__attribute__((noinline,target("movbe"))) static u64 movbe64(u64 a){u64 r;__asm__ volatile("movbeq %1, %0":"=r"(r):"m"(a));return r;}
int rt_main(void){
 u64 h=1469598103934665603ULL;
 u64 v[]={0x0123456789abcdefull,0xfedcba9876543210ull,0x00000000ffffffffull,0xffffffff00000000ull};
 for(int i=0;i<4;i++){
  h=h*1000003ULL^__builtin_bswap64(v[i])^__builtin_bswap32((u32)v[i])^__builtin_bswap16((u16)v[i]);
  u8 buf[16]; *(u64*)(buf+1)=v[i]; h=h*1000003ULL^(u64)buf[1]^(u64)buf[8]*3; // unaligned
  *(u64*)(buf+3)=__builtin_bswap64(v[i]); h=h*1000003ULL^*(u64*)(buf+3);
  h=h*1000003ULL^movbe64(v[i]);
 }
 // 16-bit and 32-bit unaligned
 u8 b[8]={1,2,3,4,5,6,7,8};
 h=h*1000003ULL^(*(u16*)(b+1))^(*(u32*)(b+2))^(*(u16*)(b+5));
 rt_hex("mem_endian",h); return 0;
}
