// branch_indirect: indirect jmp via jump table, indirect call via function pointer.
#include "../../../tools/cross/rt.h"
__attribute__((noinline)) static u64 f0(u64 x){return x*3+1;}
__attribute__((noinline)) static u64 f1(u64 x){return x^0x5555;}
__attribute__((noinline)) static u64 f2(u64 x){return x+0x1000;}
__attribute__((noinline)) static u64 f3(u64 x){return x>>1;}
static u64 (*const fns[4])(u64) = {f0,f1,f2,f3};
__attribute__((noinline)) static u64 jump_table(u64 i, u64 x){
 switch(i & 7){
  case 0: return x+1; case 1: return x*2; case 2: return x^7; case 3: return x-9;
  case 4: return x<<2; case 5: return x>>1; case 6: return ~x; default: return x*5;
 }
}
int rt_main(void){
 u64 h=1469598103934665603ULL;
 for(u64 i=0;i<64;i++){
  u64 (*fp)(u64) = fns[(i*7)%4];
  h=h*1000003ULL^(fp(i)^jump_table(i, i*12345+7));
 }
 rt_hex("branch_indirect",h); return 0;
}
