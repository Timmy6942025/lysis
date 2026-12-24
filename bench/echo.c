// Gate-1 benchmark: echo (stream copy through raw write syscalls).
#include "bench_io.h"

#ifndef ECHO_BYTES
#define ECHO_BYTES (32 * 1024 * 1024)
#endif

#define ECHO_CHUNK 65536
static u8 chunk[ECHO_CHUNK];

static int bench_main(void) {
    u64 left = (u64)ECHO_BYTES;
    u32 x = 2463534242u;
    while (left > 0) {
        u64 n = left < ECHO_CHUNK ? left : ECHO_CHUNK;
        u64 i = 0;
        while (i < n) {
            x ^= x << 13;
            x ^= x >> 17;
            x ^= x << 5;
            chunk[i] = (u8)(x >> 16);
            i++;
        }
        bench_write(1, chunk, n);
        left -= n;
    }
    return 0;
}

BENCH_ENTRY
