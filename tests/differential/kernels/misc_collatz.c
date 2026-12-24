// misc_collatz: branch-heavy integer loop mixing (shifts, compares, cmov patterns).
#include "../../../tools/cross/rt.h"
int rt_main(void){
 u64 h=1469598103934665603ULL;
 for(u64 s=1;s<=200;s++){
  u64 n=s, steps=0, maxn=n;
  while(n!=1){ n = (n&1) ? 3*n+1 : n>>1; if(n>maxn) maxn=n; steps++; }
  h = h*1000003ULL ^ (steps<<3) ^ maxn ^ s*17;
 }
 rt_hex("misc_collatz",h); return 0;
}
