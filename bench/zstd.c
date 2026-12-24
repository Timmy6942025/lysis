// Gate-1 benchmark: self-contained LZ77 block compressor + decoder roundtrip.
// This is the gate's "zstd" workload in the spirit of zstd's LZ match finder
// (hash table, match/literal token stream) without vendoring the zstd library.
#include "bench_io.h"

#ifndef ZSTD_BYTES
#define ZSTD_BYTES (512 * 1024)
#endif
#ifndef ZSTD_ROUNDS
#define ZSTD_ROUNDS 64
#endif

#define SRC_LEN ZSTD_BYTES
#define HASH_BITS 15
#define HASH_SIZE (1u << HASH_BITS)
#define MAX_MATCH 255
#define MAX_LITS 127

static u8 src[SRC_LEN];
static u8 dst[SRC_LEN + 64];
static u8 dec[SRC_LEN];
static u32 hashtab[HASH_SIZE];

static u32 hash4(const u8 *p) {
    u32 v = ((u32)p[0] << 24) | ((u32)p[1] << 16) | ((u32)p[2] << 8) | (u32)p[3];
    return (v * 2654435761u) >> (32 - HASH_BITS);
}

static void make_src(void) {
    u32 x = 0x13579BDFu;
    // Deterministic mix of pseudo-random bytes and repeated phrases so the
    // compressor sees both literals and matches.
    u64 i = 0;
    while (i < SRC_LEN) {
        x = x * 1664525u + 1013904223u;
        u32 r = x >> 8;
        if ((r & 7u) == 0 && i >= 128) {
            // Repeat a phrase from earlier in the buffer.
            u32 back = 16u + ((r >> 4) % 112u);
            u32 len = 8u + ((r >> 12) % 48u);
            u64 j = 0;
            while (j < len && i + j < SRC_LEN) {
                src[i + j] = src[i + j - back];
                j++;
            }
            i += j;
        } else {
            src[i] = (u8)(r & 0xFF);
            i++;
        }
    }
}

// Compress src -> dst. Returns compressed length.
static u64 compress(u32 *hash, const u8 *in, u64 n, u8 *out) {
    u64 pos = 0;
    u64 o = 0;
    u64 lit_start = 0;
    while (pos + 4 <= n) {
        u32 h = hash4(in + pos);
        u32 prev = hash[h];
        hash[h] = (u32)pos;
        u64 best_len = 0;
        u32 best_off = 0;
        if (prev < (u32)pos) {
            u32 off = (u32)pos - prev;
            if (off < 65536u) {
                u64 l = 0;
                while (l < MAX_MATCH && pos + l < n && in[prev + l] == in[pos + l]) {
                    l++;
                }
                if (l >= 4) {
                    best_len = l;
                    best_off = off;
                }
            }
        }
        if (best_len >= 4) {
            // Flush pending literals.
            u64 lit = pos - lit_start;
            while (lit > 0) {
                u64 take = lit > MAX_LITS ? MAX_LITS : lit;
                out[o++] = (u8)take;  // high bit 0: literal token
                u64 k = 0;
                while (k < take) {
                    out[o++] = in[lit_start + k];
                    k++;
                }
                lit_start += take;
                lit -= take;
            }
            out[o++] = (u8)(0x80u | (best_len - 4));  // high bit 1: match token
            out[o++] = (u8)(best_off & 0xFF);
            out[o++] = (u8)((best_off >> 8) & 0xFF);
            pos += best_len;
            lit_start = pos;
        } else {
            pos++;
        }
    }
    u64 lit = n - lit_start;
    while (lit > 0) {
        u64 take = lit > MAX_LITS ? MAX_LITS : lit;
        out[o++] = (u8)take;
        u64 k = 0;
        while (k < take) {
            out[o++] = in[lit_start + k];
            k++;
        }
        lit_start += take;
        lit -= take;
    }
    return o;
}

static u64 decompress(const u8 *in, u64 n, u8 *out) {
    u64 i = 0;
    u64 o = 0;
    while (i < n) {
        u8 tok = in[i++];
        if (tok & 0x80u) {
            u64 len = (u64)(tok & 0x7Fu) + 4;
            u32 off = (u32)in[i] | ((u32)in[i + 1] << 8);
            i += 2;
            u64 k = 0;
            while (k < len) {
                out[o] = out[o - off];
                o++;
                k++;
            }
        } else {
            u64 lit = (u64)tok;
            u64 k = 0;
            while (k < lit) {
                out[o++] = in[i++];
                k++;
            }
        }
    }
    return o;
}

static int bench_main(void) {
    make_src();
    u64 total = 0;
    int rep = 0;
    while (rep < ZSTD_ROUNDS) {
        int i = 0;
        while (i < (int)HASH_SIZE) {
            hashtab[i] = 0xFFFFFFFFu;
            i++;
        }
        // Re-run hash over the prefix so repeated matches are valid.
        u64 clen = compress(hashtab, src, SRC_LEN, dst);
        u64 dlen = decompress(dst, clen, dec);
        if (dlen != SRC_LEN) {
            out_str("zstd: decode length mismatch\n");
            return 1;
        }
        u64 mismatch = 0;
        u64 k = 0;
        while (k < SRC_LEN) {
            if (dec[k] != src[k]) {
                mismatch++;
            }
            k++;
        }
        if (mismatch != 0) {
            out_str("zstd: roundtrip mismatch\n");
            return 1;
        }
        total += clen;
        rep++;
    }
    out_str("zstd=");
    out_u64(total);
    out_str("\n");
    return 0;
}

BENCH_ENTRY
