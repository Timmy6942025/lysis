#include "../../../tools/cross/rt.h"
// gen_unary_flags: inc/dec/neg/not 8/16/32/64-bit + EFLAGS.
__attribute__((noinline)) static u64 inc8(u8 a, u64 *r){u64 fl;
 __asm__ volatile("incb %b0\n pushfq\n popq %1" : "+q"(a), "=r"(fl) :: "cc");
 *r = a; return fl;}
__attribute__((noinline)) static u64 dec8(u8 a, u64 *r){u64 fl;
 __asm__ volatile("decb %b0\n pushfq\n popq %1" : "+q"(a), "=r"(fl) :: "cc");
 *r = a; return fl;}
__attribute__((noinline)) static u64 neg8(u8 a, u64 *r){u64 fl;
 __asm__ volatile("negb %b0\n pushfq\n popq %1" : "+q"(a), "=r"(fl) :: "cc");
 *r = a; return fl;}
__attribute__((noinline)) static u64 not8(u8 a, u64 *r){u64 fl;
 __asm__ volatile("notb %b0\n pushfq\n popq %1" : "+q"(a), "=r"(fl) :: "cc");
 *r = a; return fl;}
__attribute__((noinline)) static u64 inc16(u16 a, u64 *r){u64 fl;
 __asm__ volatile("incw %w0\n pushfq\n popq %1" : "+q"(a), "=r"(fl) :: "cc");
 *r = a; return fl;}
__attribute__((noinline)) static u64 dec16(u16 a, u64 *r){u64 fl;
 __asm__ volatile("decw %w0\n pushfq\n popq %1" : "+q"(a), "=r"(fl) :: "cc");
 *r = a; return fl;}
__attribute__((noinline)) static u64 neg16(u16 a, u64 *r){u64 fl;
 __asm__ volatile("negw %w0\n pushfq\n popq %1" : "+q"(a), "=r"(fl) :: "cc");
 *r = a; return fl;}
__attribute__((noinline)) static u64 not16(u16 a, u64 *r){u64 fl;
 __asm__ volatile("notw %w0\n pushfq\n popq %1" : "+q"(a), "=r"(fl) :: "cc");
 *r = a; return fl;}
__attribute__((noinline)) static u64 inc32(u32 a, u64 *r){u64 fl;
 __asm__ volatile("incl %k0\n pushfq\n popq %1" : "+q"(a), "=r"(fl) :: "cc");
 *r = a; return fl;}
__attribute__((noinline)) static u64 dec32(u32 a, u64 *r){u64 fl;
 __asm__ volatile("decl %k0\n pushfq\n popq %1" : "+q"(a), "=r"(fl) :: "cc");
 *r = a; return fl;}
__attribute__((noinline)) static u64 neg32(u32 a, u64 *r){u64 fl;
 __asm__ volatile("negl %k0\n pushfq\n popq %1" : "+q"(a), "=r"(fl) :: "cc");
 *r = a; return fl;}
__attribute__((noinline)) static u64 not32(u32 a, u64 *r){u64 fl;
 __asm__ volatile("notl %k0\n pushfq\n popq %1" : "+q"(a), "=r"(fl) :: "cc");
 *r = a; return fl;}
__attribute__((noinline)) static u64 inc64(u64 a, u64 *r){u64 fl;
 __asm__ volatile("incq %0\n pushfq\n popq %1" : "+q"(a), "=r"(fl) :: "cc");
 *r = a; return fl;}
__attribute__((noinline)) static u64 dec64(u64 a, u64 *r){u64 fl;
 __asm__ volatile("decq %0\n pushfq\n popq %1" : "+q"(a), "=r"(fl) :: "cc");
 *r = a; return fl;}
__attribute__((noinline)) static u64 neg64(u64 a, u64 *r){u64 fl;
 __asm__ volatile("negq %0\n pushfq\n popq %1" : "+q"(a), "=r"(fl) :: "cc");
 *r = a; return fl;}
__attribute__((noinline)) static u64 not64(u64 a, u64 *r){u64 fl;
 __asm__ volatile("notq %0\n pushfq\n popq %1" : "+q"(a), "=r"(fl) :: "cc");
 *r = a; return fl;}
int rt_main(void){
 u64 h = 1469598103934665603ULL; u64 fl, r;
 { u8 v[] = {0x00, 0x01, 0x7f, 0x80, 0xff, 0x55}; for(int i=0;i<6;i++) {
  fl = inc8(v[i], &r); h = h*1000003ULL ^ ((u64)r) ^ ((fl & 0xcd5ULL) << 8);
  fl = dec8(v[i], &r); h = h*1000003ULL ^ ((u64)r) ^ ((fl & 0xcd5ULL) << 8);
  fl = neg8(v[i], &r); h = h*1000003ULL ^ ((u64)r) ^ ((fl & 0xcd5ULL) << 8);
  fl = not8(v[i], &r); h = h*1000003ULL ^ ((u64)r) ^ ((fl & 0ULL) << 8);
 } }
 { u16 v[] = {0x0000, 0x0001, 0x7fff, 0x8000, 0xffff, 0x1234}; for(int i=0;i<6;i++) {
  fl = inc16(v[i], &r); h = h*1000003ULL ^ ((u64)r) ^ ((fl & 0xcd5ULL) << 8);
  fl = dec16(v[i], &r); h = h*1000003ULL ^ ((u64)r) ^ ((fl & 0xcd5ULL) << 8);
  fl = neg16(v[i], &r); h = h*1000003ULL ^ ((u64)r) ^ ((fl & 0xcd5ULL) << 8);
  fl = not16(v[i], &r); h = h*1000003ULL ^ ((u64)r) ^ ((fl & 0ULL) << 8);
 } }
 { u32 v[] = {0x00000000u, 0x00000001u, 0x7fffffffu, 0x80000000u, 0xffffffffu, 0x12345678u}; for(int i=0;i<6;i++) {
  fl = inc32(v[i], &r); h = h*1000003ULL ^ ((u64)r) ^ ((fl & 0xcd5ULL) << 8);
  fl = dec32(v[i], &r); h = h*1000003ULL ^ ((u64)r) ^ ((fl & 0xcd5ULL) << 8);
  fl = neg32(v[i], &r); h = h*1000003ULL ^ ((u64)r) ^ ((fl & 0xcd5ULL) << 8);
  fl = not32(v[i], &r); h = h*1000003ULL ^ ((u64)r) ^ ((fl & 0ULL) << 8);
 } }
 { u64 v[] = {0ull, 1ull, 0x7fffffffffffffffull, 0x8000000000000000ull, 0xffffffffffffffffull, 0x123456789abcdef0ull}; for(int i=0;i<6;i++) {
  fl = inc64(v[i], &r); h = h*1000003ULL ^ ((u64)r) ^ ((fl & 0xcd5ULL) << 8);
  fl = dec64(v[i], &r); h = h*1000003ULL ^ ((u64)r) ^ ((fl & 0xcd5ULL) << 8);
  fl = neg64(v[i], &r); h = h*1000003ULL ^ ((u64)r) ^ ((fl & 0xcd5ULL) << 8);
  fl = not64(v[i], &r); h = h*1000003ULL ^ ((u64)r) ^ ((fl & 0ULL) << 8);
 } }
 rt_hex("gen_unary_flags", h); return 0; }
