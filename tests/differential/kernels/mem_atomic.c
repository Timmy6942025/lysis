// mem_atomic: LOCK XADD / XCHG / CMPXCHG / LOCK INC / LOCK OR (single-threaded semantics).
#include "../../../tools/cross/rt.h"
__attribute__((noinline)) static u64 lock_xadd(u64*p,u64 v){ u64 old; __asm__ volatile("lock xaddq %0, %1" : "+r"(v), "+m"(*p) : : "cc", "memory"); old=v; return old; }
__attribute__((noinline)) static u64 lock_cmpxchg(u64*p,u64 expect,u64 repl){ u64 old;
 __asm__ volatile("lock cmpxchgq %2, %1" : "=a"(old), "+m"(*p) : "r"(repl), "a"(expect) : "cc", "memory"); return old; }
__attribute__((noinline)) static u64 xchg_mem(u64*p,u64 v){ __asm__ volatile("xchgq %0, %1" : "+r"(v), "+m"(*p) : : "memory"); return v; }
__attribute__((noinline)) static u64 lock_add(u64*p,u64 v){ __asm__ volatile("lock addq %1, %0" : "+m"(*p) : "r"(v) : "cc", "memory"); return *p; }
__attribute__((noinline)) static u64 lock_or(u64*p,u64 v){ __asm__ volatile("lock orq %1, %0" : "+m"(*p) : "r"(v) : "cc", "memory"); return *p; }
int rt_main(void){
 u64 cell=0, h=1469598103934665603ULL;
 for(u64 i=0;i<50;i++){
  u64 old = lock_xadd(&cell, i*3+1); h=h*1000003ULL^old^cell;
  h=h*1000003ULL^xchg_mem(&cell, old^0x55);
  u64 got = lock_cmpxchg(&cell, cell, cell*2); h=h*1000003ULL^got^cell;
  got = lock_cmpxchg(&cell, cell+1, 0); h=h*1000003ULL^got^cell;
  h=h*1000003ULL^lock_add(&cell, 7)^lock_or(&cell, 0x800);
 }
 rt_hex("mem_atomic",h); return 0;
}
