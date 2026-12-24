// Gate-1 benchmark: SHA-256 over a deterministic buffer (bit ops + rotates).
#include "bench_io.h"

#ifndef SHA_BYTES
#define SHA_BYTES (4 * 1024 * 1024)
#endif
#ifndef SHA_ROUNDS
#define SHA_ROUNDS 16
#endif

static const u32 K[64] = {
    0x428a2f98u, 0x71374491u, 0xb5c0fbcfu, 0xe9b5dba5u, 0x3956c25bu, 0x59f111f1u, 0x923f82a4u,
    0xab1c5ed5u, 0xd807aa98u, 0x12835b01u, 0x243185beu, 0x550c7dc3u, 0x72be5d74u, 0x80deb1feu,
    0x9bdc06a7u, 0xc19bf174u, 0xe49b69c1u, 0xefbe4786u, 0x0fc19dc6u, 0x240ca1ccu, 0x2de92c6fu,
    0x4a7484aau, 0x5cb0a9dcu, 0x76f988dau, 0x983e5152u, 0xa831c66du, 0xb00327c8u, 0xbf597fc7u,
    0xc6e00bf3u, 0xd5a79147u, 0x06ca6351u, 0x14292967u, 0x27b70a85u, 0x2e1b2138u, 0x4d2c6dfcu,
    0x53380d13u, 0x650a7354u, 0x766a0abbu, 0x81c2c92eu, 0x92722c85u, 0xa2bfe8a1u, 0xa81a664bu,
    0xc24b8b70u, 0xc76c51a3u, 0xd192e819u, 0xd6990624u, 0xf40e3585u, 0x106aa070u, 0x19a4c116u,
    0x1e376c08u, 0x2748774cu, 0x34b0bcb5u, 0x391c0cb3u, 0x4ed8aa4au, 0x5b9cca4fu, 0x682e6ff3u,
    0x748f82eeu, 0x78a5636fu, 0x84c87814u, 0x8cc70208u, 0x90befffau, 0xa4506cebu, 0xbef9a3f7u,
    0xc67178f2u};

static inline u32 rotr(u32 x, u32 n) {
    return (x >> n) | (x << (32u - n));
}

static void sha256_block(u32 st[8], const u8 *p) {
    u32 w[64];
    int i = 0;
    while (i < 16) {
        w[i] = ((u32)p[i * 4] << 24) | ((u32)p[i * 4 + 1] << 16) | ((u32)p[i * 4 + 2] << 8) |
               (u32)p[i * 4 + 3];
        i++;
    }
    while (i < 64) {
        u32 s0 = rotr(w[i - 15], 7) ^ rotr(w[i - 15], 18) ^ (w[i - 15] >> 3);
        u32 s1 = rotr(w[i - 2], 17) ^ rotr(w[i - 2], 19) ^ (w[i - 2] >> 10);
        w[i] = w[i - 16] + s0 + w[i - 7] + s1;
        i++;
    }
    u32 a = st[0], b = st[1], c = st[2], d = st[3], e = st[4], f = st[5], g = st[6], h = st[7];
    i = 0;
    while (i < 64) {
        u32 S1 = rotr(e, 6) ^ rotr(e, 11) ^ rotr(e, 25);
        u32 ch = (e & f) ^ ((~e) & g);
        u32 t1 = h + S1 + ch + K[i] + w[i];
        u32 S0 = rotr(a, 2) ^ rotr(a, 13) ^ rotr(a, 22);
        u32 maj = (a & b) ^ (a & c) ^ (b & c);
        u32 t2 = S0 + maj;
        h = g;
        g = f;
        f = e;
        e = d + t1;
        d = c;
        c = b;
        b = a;
        a = t1 + t2;
        i++;
    }
    st[0] += a;
    st[1] += b;
    st[2] += c;
    st[3] += d;
    st[4] += e;
    st[5] += f;
    st[6] += g;
    st[7] += h;
}

#define BUF_LEN 65536
static u8 buf[BUF_LEN];

static void fill_buf(u32 seed) {
    int i = 0;
    u32 x = seed;
    while (i < BUF_LEN) {
        x = x * 1664525u + 1013904223u;
        buf[i] = (u8)(x >> 24);
        i++;
    }
}

static int bench_main(void) {
    u32 st[8];
    st[0] = 0x6a09e667u;
    st[1] = 0xbb67ae85u;
    st[2] = 0x3c6ef372u;
    st[3] = 0xa54ff53au;
    st[4] = 0x510e527fu;
    st[5] = 0x9b05688cu;
    st[6] = 0x1f83d9abu;
    st[7] = 0x5be0cd19u;
    u64 total = (u64)SHA_BYTES;
    int rep = 0;
    while (rep < SHA_ROUNDS) {
        u64 left = total;
        u32 seed = (u32)(rep + 1) * 2654435761u;
        while (left >= BUF_LEN) {
            fill_buf(seed);
            seed += 0x9e3779b9u;
            int off = 0;
            while (off < BUF_LEN) {
                sha256_block(st, buf + off);
                off += 64;
            }
            left -= BUF_LEN;
        }
        if (left > 0) {
            fill_buf(seed);
            u64 off = 0;
            while (off + 64 <= left) {
                sha256_block(st, buf + off);
                off += 64;
            }
        }
        rep++;
    }
    out_str("sha256=");
    int i = 0;
    while (i < 8) {
        out_hex32(st[i]);
        i++;
    }
    out_str("\n");
    return 0;
}

BENCH_ENTRY
