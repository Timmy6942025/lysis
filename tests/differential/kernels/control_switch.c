// control_switch: dense switch (jump-table) with fallthrough hits.
#include "../../../tools/cross/rt.h"
__attribute__((noinline)) static u64 sw(u64 i, u64 x){
 switch(i % 12){
  case 0: x += 1; break; case 1: x *= 3; break; case 2: x ^= 0x1234; break; case 3: x -= 7; break;
  case 4: x <<= 2; break; case 5: x >>= 1; break; case 6: x = ~x; break; case 7: x += x*5; break;
  case 8: x ^= x<<3; break; case 9: x *= 17; break; case 10: x -= x/3; break; default: x = x*2+1; break;
 }
 return x;
}
int rt_main(void){
 u64 h=1469598103934665603ULL, x=0x1234567;
 for(u64 i=0;i<200;i++){ x=sw(i,x); h=h*1000003ULL^x; }
 rt_hex("control_switch",h); return 0;
}
