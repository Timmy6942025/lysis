#include "../../../tools/cross/rt.h"
// gen_alu_flags: binary integer ALU ops, 8/16/32/64-bit result + EFLAGS.
__attribute__((noinline)) static u64 add8(u8 a, u8 b, u64 *r){u64 fl;
 __asm__ volatile("addb %b1, %b0\n pushfq\n popq %2" : "+q"(a), "+q"(b), "=r"(fl) :: "cc");
 *r = a; return fl;}
__attribute__((noinline)) static u64 sub8(u8 a, u8 b, u64 *r){u64 fl;
 __asm__ volatile("subb %b1, %b0\n pushfq\n popq %2" : "+q"(a), "+q"(b), "=r"(fl) :: "cc");
 *r = a; return fl;}
__attribute__((noinline)) static u64 and8(u8 a, u8 b, u64 *r){u64 fl;
 __asm__ volatile("andb %b1, %b0\n pushfq\n popq %2" : "+q"(a), "+q"(b), "=r"(fl) :: "cc");
 *r = a; return fl;}
__attribute__((noinline)) static u64 or8(u8 a, u8 b, u64 *r){u64 fl;
 __asm__ volatile("orb %b1, %b0\n pushfq\n popq %2" : "+q"(a), "+q"(b), "=r"(fl) :: "cc");
 *r = a; return fl;}
__attribute__((noinline)) static u64 xor8(u8 a, u8 b, u64 *r){u64 fl;
 __asm__ volatile("xorb %b1, %b0\n pushfq\n popq %2" : "+q"(a), "+q"(b), "=r"(fl) :: "cc");
 *r = a; return fl;}
__attribute__((noinline)) static u64 cmp8(u8 a, u8 b, u64 *r){u64 fl; (void)r;
 __asm__ volatile("cmpb %b1, %b0\n pushfq\n popq %2" : "+q"(a), "+q"(b), "=r"(fl) :: "cc");
 return fl;}
__attribute__((noinline)) static u64 add16(u16 a, u16 b, u64 *r){u64 fl;
 __asm__ volatile("addw %w1, %w0\n pushfq\n popq %2" : "+q"(a), "+q"(b), "=r"(fl) :: "cc");
 *r = a; return fl;}
__attribute__((noinline)) static u64 sub16(u16 a, u16 b, u64 *r){u64 fl;
 __asm__ volatile("subw %w1, %w0\n pushfq\n popq %2" : "+q"(a), "+q"(b), "=r"(fl) :: "cc");
 *r = a; return fl;}
__attribute__((noinline)) static u64 and16(u16 a, u16 b, u64 *r){u64 fl;
 __asm__ volatile("andw %w1, %w0\n pushfq\n popq %2" : "+q"(a), "+q"(b), "=r"(fl) :: "cc");
 *r = a; return fl;}
__attribute__((noinline)) static u64 or16(u16 a, u16 b, u64 *r){u64 fl;
 __asm__ volatile("orw %w1, %w0\n pushfq\n popq %2" : "+q"(a), "+q"(b), "=r"(fl) :: "cc");
 *r = a; return fl;}
__attribute__((noinline)) static u64 xor16(u16 a, u16 b, u64 *r){u64 fl;
 __asm__ volatile("xorw %w1, %w0\n pushfq\n popq %2" : "+q"(a), "+q"(b), "=r"(fl) :: "cc");
 *r = a; return fl;}
__attribute__((noinline)) static u64 cmp16(u16 a, u16 b, u64 *r){u64 fl; (void)r;
 __asm__ volatile("cmpw %w1, %w0\n pushfq\n popq %2" : "+q"(a), "+q"(b), "=r"(fl) :: "cc");
 return fl;}
__attribute__((noinline)) static u64 add32(u32 a, u32 b, u64 *r){u64 fl;
 __asm__ volatile("addl %k1, %k0\n pushfq\n popq %2" : "+q"(a), "+q"(b), "=r"(fl) :: "cc");
 *r = a; return fl;}
__attribute__((noinline)) static u64 sub32(u32 a, u32 b, u64 *r){u64 fl;
 __asm__ volatile("subl %k1, %k0\n pushfq\n popq %2" : "+q"(a), "+q"(b), "=r"(fl) :: "cc");
 *r = a; return fl;}
__attribute__((noinline)) static u64 and32(u32 a, u32 b, u64 *r){u64 fl;
 __asm__ volatile("andl %k1, %k0\n pushfq\n popq %2" : "+q"(a), "+q"(b), "=r"(fl) :: "cc");
 *r = a; return fl;}
__attribute__((noinline)) static u64 or32(u32 a, u32 b, u64 *r){u64 fl;
 __asm__ volatile("orl %k1, %k0\n pushfq\n popq %2" : "+q"(a), "+q"(b), "=r"(fl) :: "cc");
 *r = a; return fl;}
__attribute__((noinline)) static u64 xor32(u32 a, u32 b, u64 *r){u64 fl;
 __asm__ volatile("xorl %k1, %k0\n pushfq\n popq %2" : "+q"(a), "+q"(b), "=r"(fl) :: "cc");
 *r = a; return fl;}
__attribute__((noinline)) static u64 cmp32(u32 a, u32 b, u64 *r){u64 fl; (void)r;
 __asm__ volatile("cmpl %k1, %k0\n pushfq\n popq %2" : "+q"(a), "+q"(b), "=r"(fl) :: "cc");
 return fl;}
__attribute__((noinline)) static u64 add64(u64 a, u64 b, u64 *r){u64 fl;
 __asm__ volatile("addq %1, %0\n pushfq\n popq %2" : "+q"(a), "+q"(b), "=r"(fl) :: "cc");
 *r = a; return fl;}
__attribute__((noinline)) static u64 sub64(u64 a, u64 b, u64 *r){u64 fl;
 __asm__ volatile("subq %1, %0\n pushfq\n popq %2" : "+q"(a), "+q"(b), "=r"(fl) :: "cc");
 *r = a; return fl;}
__attribute__((noinline)) static u64 and64(u64 a, u64 b, u64 *r){u64 fl;
 __asm__ volatile("andq %1, %0\n pushfq\n popq %2" : "+q"(a), "+q"(b), "=r"(fl) :: "cc");
 *r = a; return fl;}
__attribute__((noinline)) static u64 or64(u64 a, u64 b, u64 *r){u64 fl;
 __asm__ volatile("orq %1, %0\n pushfq\n popq %2" : "+q"(a), "+q"(b), "=r"(fl) :: "cc");
 *r = a; return fl;}
__attribute__((noinline)) static u64 xor64(u64 a, u64 b, u64 *r){u64 fl;
 __asm__ volatile("xorq %1, %0\n pushfq\n popq %2" : "+q"(a), "+q"(b), "=r"(fl) :: "cc");
 *r = a; return fl;}
__attribute__((noinline)) static u64 cmp64(u64 a, u64 b, u64 *r){u64 fl; (void)r;
 __asm__ volatile("cmpq %1, %0\n pushfq\n popq %2" : "+q"(a), "+q"(b), "=r"(fl) :: "cc");
 return fl;}
int rt_main(void){
 u64 h = 1469598103934665603ULL; u64 fl; u64 r;
 { u8 v[] = {0x00, 0x01, 0x7f, 0x80, 0xff, 0x55, 0xaa, 0x0f}; for(int i=0;i<8;i++) for(int j=0;j<8;j++) {
  fl = add8(v[i], v[j], &r); h = h*1000003ULL ^ ((u64)r) ^ ((fl & 0xcd5ULL) << 8);
  fl = sub8(v[i], v[j], &r); h = h*1000003ULL ^ ((u64)r) ^ ((fl & 0xcd5ULL) << 8);
  fl = and8(v[i], v[j], &r); h = h*1000003ULL ^ ((u64)r) ^ ((fl & 0xcc5ULL) << 8);
  fl = or8(v[i], v[j], &r); h = h*1000003ULL ^ ((u64)r) ^ ((fl & 0xcc5ULL) << 8);
  fl = xor8(v[i], v[j], &r); h = h*1000003ULL ^ ((u64)r) ^ ((fl & 0xcc5ULL) << 8);
  fl = cmp8(v[i], v[j], &r); h = h*1000003ULL ^ (fl & 0xcd5ULL);
 } }
 { u16 v[] = {0x0000, 0x0001, 0x7fff, 0x8000, 0xffff, 0x5555, 0xaaaa, 0x00ff}; for(int i=0;i<8;i++) for(int j=0;j<8;j++) {
  fl = add16(v[i], v[j], &r); h = h*1000003ULL ^ ((u64)r) ^ ((fl & 0xcd5ULL) << 8);
  fl = sub16(v[i], v[j], &r); h = h*1000003ULL ^ ((u64)r) ^ ((fl & 0xcd5ULL) << 8);
  fl = and16(v[i], v[j], &r); h = h*1000003ULL ^ ((u64)r) ^ ((fl & 0xcc5ULL) << 8);
  fl = or16(v[i], v[j], &r); h = h*1000003ULL ^ ((u64)r) ^ ((fl & 0xcc5ULL) << 8);
  fl = xor16(v[i], v[j], &r); h = h*1000003ULL ^ ((u64)r) ^ ((fl & 0xcc5ULL) << 8);
  fl = cmp16(v[i], v[j], &r); h = h*1000003ULL ^ (fl & 0xcd5ULL);
 } }
 { u32 v[] = {0x00000000u, 0x00000001u, 0x7fffffffu, 0x80000000u, 0xffffffffu, 0x55555555u, 0xaaaaaaaau, 0x0000ffffu}; for(int i=0;i<8;i++) for(int j=0;j<8;j++) {
  fl = add32(v[i], v[j], &r); h = h*1000003ULL ^ ((u64)r) ^ ((fl & 0xcd5ULL) << 8);
  fl = sub32(v[i], v[j], &r); h = h*1000003ULL ^ ((u64)r) ^ ((fl & 0xcd5ULL) << 8);
  fl = and32(v[i], v[j], &r); h = h*1000003ULL ^ ((u64)r) ^ ((fl & 0xcc5ULL) << 8);
  fl = or32(v[i], v[j], &r); h = h*1000003ULL ^ ((u64)r) ^ ((fl & 0xcc5ULL) << 8);
  fl = xor32(v[i], v[j], &r); h = h*1000003ULL ^ ((u64)r) ^ ((fl & 0xcc5ULL) << 8);
  fl = cmp32(v[i], v[j], &r); h = h*1000003ULL ^ (fl & 0xcd5ULL);
 } }
 { u64 v[] = {0ull, 1ull, 0x7fffffffffffffffull, 0x8000000000000000ull, 0xffffffffffffffffull, 0x5555555555555555ull, 0xaaaaaaaaaaaaaaaaull, 0x00000000ffffffffull}; for(int i=0;i<8;i++) for(int j=0;j<8;j++) {
  fl = add64(v[i], v[j], &r); h = h*1000003ULL ^ ((u64)r) ^ ((fl & 0xcd5ULL) << 8);
  fl = sub64(v[i], v[j], &r); h = h*1000003ULL ^ ((u64)r) ^ ((fl & 0xcd5ULL) << 8);
  fl = and64(v[i], v[j], &r); h = h*1000003ULL ^ ((u64)r) ^ ((fl & 0xcc5ULL) << 8);
  fl = or64(v[i], v[j], &r); h = h*1000003ULL ^ ((u64)r) ^ ((fl & 0xcc5ULL) << 8);
  fl = xor64(v[i], v[j], &r); h = h*1000003ULL ^ ((u64)r) ^ ((fl & 0xcc5ULL) << 8);
  fl = cmp64(v[i], v[j], &r); h = h*1000003ULL ^ (fl & 0xcd5ULL);
 } }
 rt_hex("gen_alu_flags", h); return 0; }
