// bit_bt_reg_mem: BT/BTS/BTR/BTC with register and immediate forms; BSF/BSR.
#include "../../../tools/cross/rt.h"
__attribute__((noinline)) static u64 bt_r(u64 a,u64 i){u64 fl;__asm__ volatile("btq %1, %0\n pushfq\n popq %2":"+q"(a),"+q"(i),"=r"(fl)::"cc");return fl&1;}
__attribute__((noinline)) static u64 bt_i(u64 a){u64 fl;__asm__ volatile("btq %2, %0\n pushfq\n popq %1":"+q"(a),"=r"(fl):"i"(37):"cc");return fl&1;}
__attribute__((noinline)) static u64 bts_r(u64 a,u64 i,u64*r){u64 fl;__asm__ volatile("btsq %1, %0\n pushfq\n popq %2":"+q"(a),"+q"(i),"=r"(fl)::"cc");*r=a;return fl&1;}
__attribute__((noinline)) static u64 btr_r(u64 a,u64 i,u64*r){u64 fl;__asm__ volatile("btrq %1, %0\n pushfq\n popq %2":"+q"(a),"+q"(i),"=r"(fl)::"cc");*r=a;return fl&1;}
__attribute__((noinline)) static u64 btc_r(u64 a,u64 i,u64*r){u64 fl;__asm__ volatile("btcq %1, %0\n pushfq\n popq %2":"+q"(a),"+q"(i),"=r"(fl)::"cc");*r=a;return fl&1;}
__attribute__((noinline)) static u64 btc_i(u64 a,u64*r){u64 fl;__asm__ volatile("btcq %2, %0\n pushfq\n popq %1":"+q"(a),"=r"(fl):"i"(63):"cc");*r=a;return fl&1;}
__attribute__((noinline)) static u64 bsf64(u64 a,u64*z){u64 fl,r;__asm__ volatile("bsfq %2, %0\n pushfq\n popq %1":"=r"(r),"=r"(fl):"r"(a):"cc");*z=fl&0x40;return r;}
__attribute__((noinline)) static u64 bsr64(u64 a,u64*z){u64 fl,r;__asm__ volatile("bsrq %2, %0\n pushfq\n popq %1":"=r"(r),"=r"(fl):"r"(a):"cc");*z=fl&0x40;return r;}
int rt_main(void){
 u64 h=1469598103934665603ULL, r, z;
 u64 v[]={0,1,2,3,0x8000000000000000ull,0x123456789abcdef0ull,0xffffffffffffffffull,0x5555555555555555ull};
 for(int i=0;i<8;i++){
  for(u64 b=0;b<64;b+=3){
   h=h*131+bt_r(v[i],b);
   h=h*1000003ULL^bts_r(v[i],b,&r)^(r*3);
   h=h*1000003ULL^btr_r(v[i],b,&r)^(r*5);
   h=h*1000003ULL^btc_r(v[i],b,&r)^(r*7);
  }
  h=h*1000003ULL^bt_i(v[i])^(btc_i(v[i],&r)*11)^r;
  if(v[i]){ u64 f=bsf64(v[i],&z), g=bsr64(v[i],&z); h=h*1000003ULL^f^(z<<3)^(g<<1); }
  else { h=h*1000003ULL^0x99; }
 }
 // memory bit test against a local array
 u64 arr[4]={0xdeadbeefcafebabeull,0x0123456789abcdefull,0,0xffffffffffffffffull};
 for(u64 b=0;b<256;b+=5){ u64 fl; __asm__ volatile("btq %1, %2\n pushfq\n popq %0":"=r"(fl):"r"(b),"m"(arr):"cc"); h=h*131+(fl&1); }
 rt_hex("bit_bt_reg_mem",h); return 0;
}
