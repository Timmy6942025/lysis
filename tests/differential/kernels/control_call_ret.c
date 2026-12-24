// control_call_ret: recursion (ackermann/fib), nested calls, many stack arguments.
#include "../../../tools/cross/rt.h"
__attribute__((noinline)) static u64 fib(u64 n){ return n<2 ? n : fib(n-1)+fib(n-2); }
__attribute__((noinline)) static u64 ack(u64 m,u64 n){ return m==0 ? n+1 : (n==0 ? ack(m-1,1) : ack(m-1,ack(m,n-1))); }
__attribute__((noinline)) static u64 many(u64 a,u64 b,u64 c,u64 d,u64 e,u64 f,u64 g,u64 h,u64 i){ return a+b*2+c*3+d*4+e*5+f*6+g*7+h*8+i*9; }
__attribute__((noinline)) static u64 fact(u64 n){ u64 r=1; while(n>1) r*=n--; return r; }
int rt_main(void){
 u64 h=1469598103934665603ULL;
 for(u64 i=0;i<15;i++) h=h*1000003ULL^fib(i);
 for(u64 m=0;m<3;m++) for(u64 n=0;n<5;n++) h=h*1000003ULL^ack(m,n);
 for(u64 i=0;i<12;i++) h=h*1000003ULL^many(i,i+1,i+2,i+3,i+4,i+5,i+6,i+7,i+8);
 for(u64 i=1;i<=20;i++) h=h*1000003ULL^fact(i);
 rt_hex("control_call_ret",h); return 0;
}
