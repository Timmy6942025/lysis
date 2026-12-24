// x87_basic: x87 FPU arithmetic via FLD/FADD/FMUL/FDIV/FSTP and long double ops.
#include "../../../tools/cross/rt.h"
static u64 dbits(double d){ u64 u; __builtin_memcpy(&u,&d,8); return u; }
static double bitsd(u64 u){ double d; __builtin_memcpy(&d,&u,8); return d; }
__attribute__((noinline)) static u64 fadd(double a,double b){ double r; __asm__ volatile("fldl %1\n faddl %2\n fstpl %0":"=m"(r):"m"(a),"m"(b)); return dbits(r); }
__attribute__((noinline)) static u64 fsub(double a,double b){ double r; __asm__ volatile("fldl %1\n fsubl %2\n fstpl %0":"=m"(r):"m"(a),"m"(b)); return dbits(r); }
__attribute__((noinline)) static u64 fmul(double a,double b){ double r; __asm__ volatile("fldl %1\n fmull %2\n fstpl %0":"=m"(r):"m"(a),"m"(b)); return dbits(r); }
__attribute__((noinline)) static u64 fdiv(double a,double b){ double r; __asm__ volatile("fldl %1\n fdivl %2\n fstpl %0":"=m"(r):"m"(a),"m"(b)); return dbits(r); }
__attribute__((noinline)) static u64 fsqrt(double a){ double r; __asm__ volatile("fldl %1\n fsqrt\n fstpl %0":"=m"(r):"m"(a)); return dbits(r); }
__attribute__((noinline)) static u64 fabs(double a){ double r; __asm__ volatile("fldl %1\n fabs\n fstpl %0":"=m"(r):"m"(a)); return dbits(r); }
__attribute__((noinline)) static u64 fchs(double a){ double r; __asm__ volatile("fldl %1\n fchs\n fstpl %0":"=m"(r):"m"(a)); return dbits(r); }
__attribute__((noinline)) static u64 fsqrt80(long double a){ long double r; __asm__ volatile("fldt %1\n fsqrt\n fstpt %0":"=m"(r):"m"(a)); u64 o[2]; __builtin_memcpy(o,&r,16); return o[0]^o[1]*31; }
int rt_main(void){
 u64 h=1469598103934665603ULL; double v[]={-2.5,-1.0,0.0,0.5,1.0,2.0,3.125,1e10};
 for(int i=0;i<8;i++) for(int j=0;j<8;j++){
  h=h*1000003ULL^fadd(v[i],v[j])^(fsub(v[i],v[j])*3)^(fmul(v[i],v[j])*5)^(fdiv(v[i],v[j])*7);
 }
 for(int i=0;i<8;i++) h=h*1000003ULL^fsqrt(v[i]<0?-v[i]:v[i])^fabs(v[i])^fchs(v[i]);
 h=h*1000003ULL^fsqrt80(2.0L)^fsqrt80(1e-10L);
 rt_hex("x87_basic",h); return 0;
}
