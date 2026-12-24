// alu_add_sub: 8/16/32/64-bit add/sub/inc/dec/neg, wrapping, sign extension.
#include "../../../tools/cross/rt.h"

static u64 fold(u64 h, u64 v) { return h * 1099511628211ULL ^ v; }

int rt_main(void) {
  u64 h = 1469598103934665603ULL;
  u8 a8 = 0xfe; a8 += 0x05;       h = fold(h, a8);
  a8 = 0x01; a8 -= 0x02;          h = fold(h, a8);
  i8 s8 = (i8)0x80; s8 = s8 - 1;  h = fold(h, (u8)s8);
  u16 a16 = 0xfffe; a16 += 3;     h = fold(h, a16);
  a16 = 0; a16--;                 h = fold(h, a16);
  u32 a32 = 0xfffffffdU; a32 += 9; h = fold(h, a32);
  i32 s32 = -2147483647 - 1; s32 = -s32; h = fold(h, (u32)s32);
  u64 a64 = 0xfffffffffffffff0ULL; a64 += 0x30; h = fold(h, a64);
  i64 s64 = 0x7fffffffffffffffLL; s64 += 1; h = fold(h, (u64)s64);
  u64 x = 0x123456789abcdef0ULL, y = 0x0fedcba987654321ULL;
  h = fold(h, x + y); h = fold(h, x - y); h = fold(h, y - x);
  u16 w = 0x8000; w = (u16)-w;     h = fold(h, w);
  u32 inc = 0xffffffffU; inc++;   h = fold(h, inc);
  i64 dec = -9223372036854775807LL - 1; dec--; h = fold(h, (u64)dec);
  rt_hex("alu_add_sub", h);
  return 0;
}
