// Gate-1 benchmark: recursive fib (integer control flow, calls, stack).
#include "bench_io.h"

#ifndef FIB_N
#define FIB_N 40
#endif

static u64 fib(u64 n) {
    if (n < 2) {
        return n;
    }
    return fib(n - 1) + fib(n - 2);
}

static int bench_main(void) {
    u64 r = fib(FIB_N);
    out_str("fib(");
    out_u64(FIB_N);
    out_str(")=");
    out_u64(r);
    out_str("\n");
    return 0;
}

BENCH_ENTRY
