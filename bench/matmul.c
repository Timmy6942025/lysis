// Gate-1 benchmark: integer matrix multiply (inner-loop arithmetic + memory).
#include "bench_io.h"

#ifndef MAT_N
#define MAT_N 256
#endif
#ifndef MAT_REPS
#define MAT_REPS 16
#endif

#define MAX_N 256
static int A[MAX_N * MAX_N];
static int B[MAX_N * MAX_N];
static int C[MAX_N * MAX_N];

static int bench_main(void) {
    int n = MAT_N;
    u32 seed = 0x1234567u;
    int i = 0;
    while (i < n * n) {
        seed = seed * 1664525u + 1013904223u;
        A[i] = (int)(seed >> 16) & 0xFF;
        seed = seed * 1664525u + 1013904223u;
        B[i] = (int)(seed >> 16) & 0xFF;
        C[i] = 0;
        i++;
    }
    int rep = 0;
    while (rep < MAT_REPS) {
        int r = 0;
        while (r < n) {
            int c = 0;
            while (c < n) {
                i64 sum = 0;
                int k = 0;
                while (k < n) {
                    sum += (i64)A[r * n + k] * (i64)B[k * n + c];
                    k++;
                }
                C[r * n + c] = (int)sum;
                c++;
            }
            r++;
        }
        rep++;
    }
    u64 h = fnv1a64((const u8 *)(const void *)C, (u64)(n * n) * sizeof(int));
    out_str("matmul(");
    out_u64((u64)n);
    out_str(")=");
    out_u64(h);
    out_str("\n");
    return 0;
}

BENCH_ENTRY
