// flags_cmp_test: CMP/TEST/NEG/ADD/SUB flag edge cases (CF PF AF ZF SF OF).
#include "../../../tools/cross/rt.h"
__attribute__((noinline)) static u64 cmp64(u64 a,u64 b){u64 fl;__asm__ volatile("cmpq %1, %0\n pushfq\n popq %2":"+q"(a),"+q"(b),"=r"(fl)::"cc");return fl&0xcd5;}
__attribute__((noinline)) static u64 test64(u64 a,u64 b){u64 fl;__asm__ volatile("testq %1, %0\n pushfq\n popq %2":"+q"(a),"+q"(b),"=r"(fl)::"cc");return fl&0xcc5;}
__attribute__((noinline)) static u64 test8(u8 a,u8 b){u64 fl;__asm__ volatile("testb %b1, %b0\n pushfq\n popq %2":"+q"(a),"+q"(b),"=r"(fl)::"cc");return fl&0xcc5;}
__attribute__((noinline)) static u64 add8(u8 a,u8 b,u64*r){u64 fl;__asm__ volatile("addb %b1, %b0\n pushfq\n popq %2":"+q"(a),"+q"(b),"=r"(fl)::"cc");*r=a;return fl&0xcd5;}
__attribute__((noinline)) static u64 sub8(u8 a,u8 b,u64*r){u64 fl;__asm__ volatile("subb %b1, %b0\n pushfq\n popq %2":"+q"(a),"+q"(b),"=r"(fl)::"cc");*r=a;return fl&0xcd5;}
__attribute__((noinline)) static u64 sub32(u32 a,u32 b,u64*r){u64 fl;__asm__ volatile("subl %k1, %k0\n pushfq\n popq %2":"+q"(a),"+q"(b),"=r"(fl)::"cc");*r=a;return fl&0xcd5;}
int rt_main(void){
 u64 h=1469598103934665603ULL, r;
 u8 b[]={0x00,0x01,0x0f,0x10,0x7e,0x7f,0x80,0x81,0xfe,0xff,0x55,0xaa};
 for(int i=0;i<12;i++) for(int j=0;j<12;j++){
  h=h*1000003ULL^cmp64(b[i],b[j])^(sub8(b[i],b[j],&r)<<5)^(r<<9);
  h=h*1000003ULL^(add8(b[i],b[j],&r)<<3)^(r<<13);
  h=h*1000003ULL^(test64(b[i],b[j])<<7)^(test8(b[i],b[j])<<11);
  h=h*1000003ULL^(sub32((u32)b[i],(u32)b[j],&r)<<13)^(r<<17);
 }
 rt_hex("flags_cmp_test",h); return 0;
}
