// alu_logic: AND/OR/XOR/NOT/TEST on 8/16/32/64-bit with defined-flag hashing.
#include "../../../tools/cross/rt.h"
__attribute__((noinline)) static u64 and8(u8 a,u8 b,u64*r){u64 fl;__asm__ volatile("andb %b1,%b0\n pushfq\n popq %2":"+q"(a),"+q"(b),"=r"(fl)::"cc");*r=a;return fl;}
__attribute__((noinline)) static u64 or8(u8 a,u8 b,u64*r){u64 fl;__asm__ volatile("orb %b1,%b0\n pushfq\n popq %2":"+q"(a),"+q"(b),"=r"(fl)::"cc");*r=a;return fl;}
__attribute__((noinline)) static u64 xor8(u8 a,u8 b,u64*r){u64 fl;__asm__ volatile("xorb %b1,%b0\n pushfq\n popq %2":"+q"(a),"+q"(b),"=r"(fl)::"cc");*r=a;return fl;}
__attribute__((noinline)) static u64 and16(u16 a,u16 b,u64*r){u64 fl;__asm__ volatile("andw %w1,%w0\n pushfq\n popq %2":"+q"(a),"+q"(b),"=r"(fl)::"cc");*r=a;return fl;}
__attribute__((noinline)) static u64 xor16(u16 a,u16 b,u64*r){u64 fl;__asm__ volatile("xorw %w1,%w0\n pushfq\n popq %2":"+q"(a),"+q"(b),"=r"(fl)::"cc");*r=a;return fl;}
__attribute__((noinline)) static u64 or32(u32 a,u32 b,u64*r){u64 fl;__asm__ volatile("orl %k1,%k0\n pushfq\n popq %2":"+q"(a),"+q"(b),"=r"(fl)::"cc");*r=a;return fl;}
__attribute__((noinline)) static u64 and64(u64 a,u64 b,u64*r){u64 fl;__asm__ volatile("andq %1,%0\n pushfq\n popq %2":"+q"(a),"+q"(b),"=r"(fl)::"cc");*r=a;return fl;}
__attribute__((noinline)) static u64 xor64(u64 a,u64 b,u64*r){u64 fl;__asm__ volatile("xorq %1,%0\n pushfq\n popq %2":"+q"(a),"+q"(b),"=r"(fl)::"cc");*r=a;return fl;}
__attribute__((noinline)) static u64 not64(u64 a,u64*r){__asm__ volatile("notq %0":"+q"(a));*r=a;return 0;}
__attribute__((noinline)) static u64 test64(u64 a,u64 b){u64 fl;__asm__ volatile("testq %1,%0\n pushfq\n popq %2":"+q"(a),"+q"(b),"=r"(fl)::"cc");return fl;}
int rt_main(void){
 u64 h=1469598103934665603ULL, r, fl, v[]={0,1,2,0xff,0x7fffffff,0x80000000ull,0x0101010101010101ull,0xaaaaaaaaaaaaaaaaull};
 for(int i=0;i<8;i++) for(int j=0;j<8;j++){
  fl=and8((u8)v[i],(u8)v[j],&r); h=h*1000003ULL^r^((fl&0xcc5ULL)<<8);
  fl=or8((u8)v[i],(u8)v[j],&r);  h=h*1000003ULL^r^((fl&0xcc5ULL)<<8);
  fl=xor8((u8)v[i],(u8)v[j],&r); h=h*1000003ULL^r^((fl&0xcc5ULL)<<8);
  fl=and16((u16)v[i],(u16)v[j],&r); h=h*1000003ULL^r^((fl&0xcc5ULL)<<8);
  fl=xor16((u16)v[i],(u16)v[j],&r); h=h*1000003ULL^r^((fl&0xcc5ULL)<<8);
  fl=or32((u32)v[i],(u32)v[j],&r);  h=h*1000003ULL^r^((fl&0xcc5ULL)<<8);
  fl=and64(v[i],v[j],&r); h=h*1000003ULL^r^((fl&0xcc5ULL)<<8);
  fl=xor64(v[i],v[j],&r); h=h*1000003ULL^r^((fl&0xcc5ULL)<<8);
  not64(v[i],&r); h=h*1000003ULL^r;
  fl=test64(v[i],v[j]); h=h*1000003ULL^((fl&0xcc5ULL)<<3);
 }
 rt_hex("alu_logic",h); return 0;
}
