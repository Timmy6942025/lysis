// branch_setcc_c: SETcc/Jcc emitted from C comparisons across signed/unsigned/float conditions.
#include "../../../tools/cross/rt.h"
int rt_main(void){
 u64 h=1469598103934665603ULL;
 i64 sv[] = {-100,-1,0,1,2,100,0x7fffffffffffffffLL};
 u64 uv[] = {0,1,2,100,0x8000000000000000ULL,0xffffffffffffffffULL};
 for(int i=0;i<7;i++) for(int j=0;j<7;j++){
  i64 a=sv[i], b=sv[j];
  u64 bits = (u64)(a<b) | ((u64)(a<=b)<<1) | ((u64)(a>b)<<2) | ((u64)(a>=b)<<3) | ((u64)(a==b)<<4) | ((u64)(a!=b)<<5);
  h=h*1000003ULL^bits^(u64)(a-b);
  u64 c=uv[i%6], d=uv[j%6];
  u64 ub = (u64)(c<d) | ((u64)(c<=d)<<1) | ((u64)(c>d)<<2) | ((u64)(c>=d)<<3) | ((u64)(c==d)<<4);
  h=h*1000003ULL^ub^(c-d);
 }
 double dv[]={-2.5,-1.0,0.0,1.0,2.5,3.25};
 for(int i=0;i<6;i++) for(int j=0;j<6;j++){
  double a=dv[i], b=dv[j];
  u64 fb=(u64)(a<b)|((u64)(a<=b)<<1)|((u64)(a>b)<<2)|((u64)(a>=b)<<3)|((u64)(a==b)<<4);
  h=h*1000003ULL^fb;
 }
 rt_hex("branch_setcc_c",h); return 0;
}
