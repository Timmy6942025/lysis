// fib: recursive Fibonacci(38) reference workload.
#include "../../tools/cross/rt.h"
__attribute__((noinline)) static u64 fib(u64 n){ return n < 2 ? n : fib(n-1) + fib(n-2); }
int rt_main(void){ u64 r = fib(40); rt_dec("fib", r); return 0; }
