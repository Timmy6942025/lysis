// x87_compare: FCOMI/FUCOMI comparisons, FNSTSW, FCMOVcc, FILD/FISTP int conversions.
#include "../../../tools/cross/rt.h"
__attribute__((noinline)) static u64 ucomi(double a,double b){ u16 sw=0; u64 fl;
 __asm__ volatile("fldl %2\n fldl %3\n fucomip %%st(1), %%st\n fstp %%st(0)\n fnstsw %%ax\n pushfq\n popq %0" : "=r"(fl), "=a"(sw) : "m"(a), "m"(b) : "cc");
 return (fl & 0xcd5) ^ ((u64)(sw & 0x4500) << 7); }
__attribute__((noinline)) static u64 comi(double a,double b){ u16 sw=0; u64 fl;
 __asm__ volatile("fldl %2\n fldl %3\n fcomip %%st(1), %%st\n fstp %%st(0)\n fnstsw %%ax\n pushfq\n popq %0" : "=r"(fl), "=a"(sw) : "m"(a), "m"(b) : "cc");
 return (fl & 0xcd5) ^ ((u64)(sw & 0x4500) << 7); }
__attribute__((noinline)) static u64 fcmov(double a,double b){ double r;
 __asm__ volatile("fldl %1\n fldl %2\n fcomi %%st(1), %%st\n fcmovb %%st(1), %%st\n fstpl %0\n fstp %%st(0)" : "=m"(r) : "m"(a), "m"(b) : "cc"); u64 u; __builtin_memcpy(&u,&r,8); return u; }
__attribute__((noinline)) static u64 fild_round(i64 v){ i64 r; __asm__ volatile("fildq %1\n fistpq %0" : "=m"(r) : "m"(v)); return (u64)r; }
__attribute__((noinline)) static u64 fild_mul(i64 a,i64 b){ i32 aa=(i32)a, bb=(i32)b; i32 r; __asm__ volatile("fildl %1\n fildl %2\n fmulp %%st, %%st(1)\n fistpl %0" : "=m"(r) : "m"(aa), "m"(bb)); return (u64)r; }
int rt_main(void){
 u64 h=1469598103934665603ULL;
 double v[]={-2.5,-1.0,0.0,0.5,1.0,2.0};
 for(int i=0;i<6;i++) for(int j=0;j<6;j++){
  h=h*1000003ULL^ucomi(v[i],v[j])^(comi(v[i],v[j])<<5)^(fcmov(v[i],v[j])*3);
 }
 i64 iv[]={-100000,-1,0,1,7,100000,123456789};
 for(int i=0;i<7;i++) for(int j=0;j<7;j++) h=h*1000003ULL^fild_round(iv[i])^fild_mul(iv[i],iv[j]);
 rt_hex("x87_compare",h); return 0;
}
