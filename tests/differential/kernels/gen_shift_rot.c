#include "../../../tools/cross/rt.h"
// gen_shift_rot: shl/shr/sar/rol/ror/rcl/rcr on 8/16/32/64-bit, count 0..65.
#ifdef __x86_64__
__attribute__((noinline)) static u64 shl8(u8 a, u8 c, u64 *r){u64 fl;
 __asm__ volatile("shlb %%cl, %%al\n pushfq\n popq %2" : "+a"(a), "+c"(c), "=r"(fl) :: "cc");
 *r = a; return fl;}
__attribute__((noinline)) static u64 shr8(u8 a, u8 c, u64 *r){u64 fl;
 __asm__ volatile("shrb %%cl, %%al\n pushfq\n popq %2" : "+a"(a), "+c"(c), "=r"(fl) :: "cc");
 *r = a; return fl;}
__attribute__((noinline)) static u64 sar8(u8 a, u8 c, u64 *r){u64 fl;
 __asm__ volatile("sarb %%cl, %%al\n pushfq\n popq %2" : "+a"(a), "+c"(c), "=r"(fl) :: "cc");
 *r = a; return fl;}
__attribute__((noinline)) static u64 rol8(u8 a, u8 c, u64 *r){u64 fl;
 __asm__ volatile("rolb %%cl, %%al\n pushfq\n popq %2" : "+a"(a), "+c"(c), "=r"(fl) :: "cc");
 *r = a; return fl;}
__attribute__((noinline)) static u64 ror8(u8 a, u8 c, u64 *r){u64 fl;
 __asm__ volatile("rorb %%cl, %%al\n pushfq\n popq %2" : "+a"(a), "+c"(c), "=r"(fl) :: "cc");
 *r = a; return fl;}
__attribute__((noinline)) static u64 shl8_1(u8 a, u64 *r){u64 fl;
 __asm__ volatile("shlb %%al\n pushfq\n popq %1" : "+a"(a), "=r"(fl) :: "cc");
 *r = a; return fl;}
__attribute__((noinline)) static u64 shr8_1(u8 a, u64 *r){u64 fl;
 __asm__ volatile("shrb %%al\n pushfq\n popq %1" : "+a"(a), "=r"(fl) :: "cc");
 *r = a; return fl;}
__attribute__((noinline)) static u64 sar8_1(u8 a, u64 *r){u64 fl;
 __asm__ volatile("sarb %%al\n pushfq\n popq %1" : "+a"(a), "=r"(fl) :: "cc");
 *r = a; return fl;}
__attribute__((noinline)) static u64 rol8_1(u8 a, u64 *r){u64 fl;
 __asm__ volatile("rolb %%al\n pushfq\n popq %1" : "+a"(a), "=r"(fl) :: "cc");
 *r = a; return fl;}
__attribute__((noinline)) static u64 ror8_1(u8 a, u64 *r){u64 fl;
 __asm__ volatile("rorb %%al\n pushfq\n popq %1" : "+a"(a), "=r"(fl) :: "cc");
 *r = a; return fl;}
__attribute__((noinline)) static u64 rcl8(u8 a, u8 c, int cin, u64 *r){u64 fl;
 if(cin) __asm__ volatile("stc\n rclb %%cl, %%al\n pushfq\n popq %2" : "+a"(a), "+c"(c), "=r"(fl) :: "cc");
 else __asm__ volatile("clc\n rclb %%cl, %%al\n pushfq\n popq %2" : "+a"(a), "+c"(c), "=r"(fl) :: "cc");
 *r = a; return fl;}
__attribute__((noinline)) static u64 rcr8(u8 a, u8 c, int cin, u64 *r){u64 fl;
 if(cin) __asm__ volatile("stc\n rcrb %%cl, %%al\n pushfq\n popq %2" : "+a"(a), "+c"(c), "=r"(fl) :: "cc");
 else __asm__ volatile("clc\n rcrb %%cl, %%al\n pushfq\n popq %2" : "+a"(a), "+c"(c), "=r"(fl) :: "cc");
 *r = a; return fl;}
__attribute__((noinline)) static u64 shl16(u16 a, u8 c, u64 *r){u64 fl;
 __asm__ volatile("shlw %%cl, %%ax\n pushfq\n popq %2" : "+a"(a), "+c"(c), "=r"(fl) :: "cc");
 *r = a; return fl;}
__attribute__((noinline)) static u64 shr16(u16 a, u8 c, u64 *r){u64 fl;
 __asm__ volatile("shrw %%cl, %%ax\n pushfq\n popq %2" : "+a"(a), "+c"(c), "=r"(fl) :: "cc");
 *r = a; return fl;}
__attribute__((noinline)) static u64 sar16(u16 a, u8 c, u64 *r){u64 fl;
 __asm__ volatile("sarw %%cl, %%ax\n pushfq\n popq %2" : "+a"(a), "+c"(c), "=r"(fl) :: "cc");
 *r = a; return fl;}
__attribute__((noinline)) static u64 rol16(u16 a, u8 c, u64 *r){u64 fl;
 __asm__ volatile("rolw %%cl, %%ax\n pushfq\n popq %2" : "+a"(a), "+c"(c), "=r"(fl) :: "cc");
 *r = a; return fl;}
__attribute__((noinline)) static u64 ror16(u16 a, u8 c, u64 *r){u64 fl;
 __asm__ volatile("rorw %%cl, %%ax\n pushfq\n popq %2" : "+a"(a), "+c"(c), "=r"(fl) :: "cc");
 *r = a; return fl;}
__attribute__((noinline)) static u64 shl16_1(u16 a, u64 *r){u64 fl;
 __asm__ volatile("shlw %%ax\n pushfq\n popq %1" : "+a"(a), "=r"(fl) :: "cc");
 *r = a; return fl;}
__attribute__((noinline)) static u64 shr16_1(u16 a, u64 *r){u64 fl;
 __asm__ volatile("shrw %%ax\n pushfq\n popq %1" : "+a"(a), "=r"(fl) :: "cc");
 *r = a; return fl;}
__attribute__((noinline)) static u64 sar16_1(u16 a, u64 *r){u64 fl;
 __asm__ volatile("sarw %%ax\n pushfq\n popq %1" : "+a"(a), "=r"(fl) :: "cc");
 *r = a; return fl;}
__attribute__((noinline)) static u64 rol16_1(u16 a, u64 *r){u64 fl;
 __asm__ volatile("rolw %%ax\n pushfq\n popq %1" : "+a"(a), "=r"(fl) :: "cc");
 *r = a; return fl;}
__attribute__((noinline)) static u64 ror16_1(u16 a, u64 *r){u64 fl;
 __asm__ volatile("rorw %%ax\n pushfq\n popq %1" : "+a"(a), "=r"(fl) :: "cc");
 *r = a; return fl;}
__attribute__((noinline)) static u64 rcl16(u16 a, u8 c, int cin, u64 *r){u64 fl;
 if(cin) __asm__ volatile("stc\n rclw %%cl, %%ax\n pushfq\n popq %2" : "+a"(a), "+c"(c), "=r"(fl) :: "cc");
 else __asm__ volatile("clc\n rclw %%cl, %%ax\n pushfq\n popq %2" : "+a"(a), "+c"(c), "=r"(fl) :: "cc");
 *r = a; return fl;}
__attribute__((noinline)) static u64 rcr16(u16 a, u8 c, int cin, u64 *r){u64 fl;
 if(cin) __asm__ volatile("stc\n rcrw %%cl, %%ax\n pushfq\n popq %2" : "+a"(a), "+c"(c), "=r"(fl) :: "cc");
 else __asm__ volatile("clc\n rcrw %%cl, %%ax\n pushfq\n popq %2" : "+a"(a), "+c"(c), "=r"(fl) :: "cc");
 *r = a; return fl;}
__attribute__((noinline)) static u64 shl32(u32 a, u8 c, u64 *r){u64 fl;
 __asm__ volatile("shll %%cl, %%eax\n pushfq\n popq %2" : "+a"(a), "+c"(c), "=r"(fl) :: "cc");
 *r = a; return fl;}
__attribute__((noinline)) static u64 shr32(u32 a, u8 c, u64 *r){u64 fl;
 __asm__ volatile("shrl %%cl, %%eax\n pushfq\n popq %2" : "+a"(a), "+c"(c), "=r"(fl) :: "cc");
 *r = a; return fl;}
__attribute__((noinline)) static u64 sar32(u32 a, u8 c, u64 *r){u64 fl;
 __asm__ volatile("sarl %%cl, %%eax\n pushfq\n popq %2" : "+a"(a), "+c"(c), "=r"(fl) :: "cc");
 *r = a; return fl;}
__attribute__((noinline)) static u64 rol32(u32 a, u8 c, u64 *r){u64 fl;
 __asm__ volatile("roll %%cl, %%eax\n pushfq\n popq %2" : "+a"(a), "+c"(c), "=r"(fl) :: "cc");
 *r = a; return fl;}
__attribute__((noinline)) static u64 ror32(u32 a, u8 c, u64 *r){u64 fl;
 __asm__ volatile("rorl %%cl, %%eax\n pushfq\n popq %2" : "+a"(a), "+c"(c), "=r"(fl) :: "cc");
 *r = a; return fl;}
__attribute__((noinline)) static u64 shl32_1(u32 a, u64 *r){u64 fl;
 __asm__ volatile("shll %%eax\n pushfq\n popq %1" : "+a"(a), "=r"(fl) :: "cc");
 *r = a; return fl;}
__attribute__((noinline)) static u64 shr32_1(u32 a, u64 *r){u64 fl;
 __asm__ volatile("shrl %%eax\n pushfq\n popq %1" : "+a"(a), "=r"(fl) :: "cc");
 *r = a; return fl;}
__attribute__((noinline)) static u64 sar32_1(u32 a, u64 *r){u64 fl;
 __asm__ volatile("sarl %%eax\n pushfq\n popq %1" : "+a"(a), "=r"(fl) :: "cc");
 *r = a; return fl;}
__attribute__((noinline)) static u64 rol32_1(u32 a, u64 *r){u64 fl;
 __asm__ volatile("roll %%eax\n pushfq\n popq %1" : "+a"(a), "=r"(fl) :: "cc");
 *r = a; return fl;}
__attribute__((noinline)) static u64 ror32_1(u32 a, u64 *r){u64 fl;
 __asm__ volatile("rorl %%eax\n pushfq\n popq %1" : "+a"(a), "=r"(fl) :: "cc");
 *r = a; return fl;}
__attribute__((noinline)) static u64 rcl32(u32 a, u8 c, int cin, u64 *r){u64 fl;
 if(cin) __asm__ volatile("stc\n rcll %%cl, %%eax\n pushfq\n popq %2" : "+a"(a), "+c"(c), "=r"(fl) :: "cc");
 else __asm__ volatile("clc\n rcll %%cl, %%eax\n pushfq\n popq %2" : "+a"(a), "+c"(c), "=r"(fl) :: "cc");
 *r = a; return fl;}
__attribute__((noinline)) static u64 rcr32(u32 a, u8 c, int cin, u64 *r){u64 fl;
 if(cin) __asm__ volatile("stc\n rcrl %%cl, %%eax\n pushfq\n popq %2" : "+a"(a), "+c"(c), "=r"(fl) :: "cc");
 else __asm__ volatile("clc\n rcrl %%cl, %%eax\n pushfq\n popq %2" : "+a"(a), "+c"(c), "=r"(fl) :: "cc");
 *r = a; return fl;}
__attribute__((noinline)) static u64 shl64(u64 a, u8 c, u64 *r){u64 fl;
 __asm__ volatile("shlq %%cl, %%rax\n pushfq\n popq %2" : "+a"(a), "+c"(c), "=r"(fl) :: "cc");
 *r = a; return fl;}
__attribute__((noinline)) static u64 shr64(u64 a, u8 c, u64 *r){u64 fl;
 __asm__ volatile("shrq %%cl, %%rax\n pushfq\n popq %2" : "+a"(a), "+c"(c), "=r"(fl) :: "cc");
 *r = a; return fl;}
__attribute__((noinline)) static u64 sar64(u64 a, u8 c, u64 *r){u64 fl;
 __asm__ volatile("sarq %%cl, %%rax\n pushfq\n popq %2" : "+a"(a), "+c"(c), "=r"(fl) :: "cc");
 *r = a; return fl;}
__attribute__((noinline)) static u64 rol64(u64 a, u8 c, u64 *r){u64 fl;
 __asm__ volatile("rolq %%cl, %%rax\n pushfq\n popq %2" : "+a"(a), "+c"(c), "=r"(fl) :: "cc");
 *r = a; return fl;}
__attribute__((noinline)) static u64 ror64(u64 a, u8 c, u64 *r){u64 fl;
 __asm__ volatile("rorq %%cl, %%rax\n pushfq\n popq %2" : "+a"(a), "+c"(c), "=r"(fl) :: "cc");
 *r = a; return fl;}
__attribute__((noinline)) static u64 shl64_1(u64 a, u64 *r){u64 fl;
 __asm__ volatile("shlq %%rax\n pushfq\n popq %1" : "+a"(a), "=r"(fl) :: "cc");
 *r = a; return fl;}
__attribute__((noinline)) static u64 shr64_1(u64 a, u64 *r){u64 fl;
 __asm__ volatile("shrq %%rax\n pushfq\n popq %1" : "+a"(a), "=r"(fl) :: "cc");
 *r = a; return fl;}
__attribute__((noinline)) static u64 sar64_1(u64 a, u64 *r){u64 fl;
 __asm__ volatile("sarq %%rax\n pushfq\n popq %1" : "+a"(a), "=r"(fl) :: "cc");
 *r = a; return fl;}
__attribute__((noinline)) static u64 rol64_1(u64 a, u64 *r){u64 fl;
 __asm__ volatile("rolq %%rax\n pushfq\n popq %1" : "+a"(a), "=r"(fl) :: "cc");
 *r = a; return fl;}
__attribute__((noinline)) static u64 ror64_1(u64 a, u64 *r){u64 fl;
 __asm__ volatile("rorq %%rax\n pushfq\n popq %1" : "+a"(a), "=r"(fl) :: "cc");
 *r = a; return fl;}
__attribute__((noinline)) static u64 rcl64(u64 a, u8 c, int cin, u64 *r){u64 fl;
 if(cin) __asm__ volatile("stc\n rclq %%cl, %%rax\n pushfq\n popq %2" : "+a"(a), "+c"(c), "=r"(fl) :: "cc");
 else __asm__ volatile("clc\n rclq %%cl, %%rax\n pushfq\n popq %2" : "+a"(a), "+c"(c), "=r"(fl) :: "cc");
 *r = a; return fl;}
__attribute__((noinline)) static u64 rcr64(u64 a, u8 c, int cin, u64 *r){u64 fl;
 if(cin) __asm__ volatile("stc\n rcrq %%cl, %%rax\n pushfq\n popq %2" : "+a"(a), "+c"(c), "=r"(fl) :: "cc");
 else __asm__ volatile("clc\n rcrq %%cl, %%rax\n pushfq\n popq %2" : "+a"(a), "+c"(c), "=r"(fl) :: "cc");
 *r = a; return fl;}
int rt_main(void){
 u64 h = 1469598103934665603ULL; u64 fl; u64 r;
 { u8 a[] = {0x81, 0xff277f3du & 0xffffffffu, 0x123456789abcdef0ull}; for(int i=0;i<3;i++) for(int c=0;c<=65;c++) {
  { u64 m = (c==0)?0ULL:((c==1)?0xcc5ULL:0x4c5ULL); fl = shl8(a[i], c, &r); h = h*1000003ULL ^ ((u64)r) ^ ((fl & m)<<5); }
  { u64 m = (c==0)?0ULL:((c==1)?0xcc5ULL:0x4c5ULL); fl = shr8(a[i], c, &r); h = h*1000003ULL ^ ((u64)r) ^ ((fl & m)<<5); }
  { u64 m = (c==0)?0ULL:((c==1)?0xcc5ULL:0x4c5ULL); fl = sar8(a[i], c, &r); h = h*1000003ULL ^ ((u64)r) ^ ((fl & m)<<5); }
  { u64 m = (c==0)?0ULL:((c==1)?0xcc5ULL:0x4c5ULL); fl = rol8(a[i], c, &r); h = h*1000003ULL ^ ((u64)r) ^ ((fl & m)<<5); }
  { u64 m = (c==0)?0ULL:((c==1)?0xcc5ULL:0x4c5ULL); fl = ror8(a[i], c, &r); h = h*1000003ULL ^ ((u64)r) ^ ((fl & m)<<5); }
  { u64 m = (c==0)?0ULL:((c==1)?0x801ULL:0x1ULL); fl = rcl8(a[i], c, (int)(c & 1), &r); h = h*1000003ULL ^ ((u64)r) ^ ((fl & m)<<5); }
  { u64 m = (c==0)?0ULL:((c==1)?0x801ULL:0x1ULL); fl = rcr8(a[i], c, (int)(c & 1), &r); h = h*1000003ULL ^ ((u64)r) ^ ((fl & m)<<5); }
  fl = shl8_1(a[i], &r); h = h*1000003ULL ^ ((u64)r) ^ ((fl & 0xcc5ULL)<<5);
  fl = shr8_1(a[i], &r); h = h*1000003ULL ^ ((u64)r) ^ ((fl & 0xcc5ULL)<<5);
  fl = sar8_1(a[i], &r); h = h*1000003ULL ^ ((u64)r) ^ ((fl & 0xcc5ULL)<<5);
  fl = rol8_1(a[i], &r); h = h*1000003ULL ^ ((u64)r) ^ ((fl & 0xcc5ULL)<<5);
  fl = ror8_1(a[i], &r); h = h*1000003ULL ^ ((u64)r) ^ ((fl & 0xcc5ULL)<<5);
 } }
 { u16 a[] = {0x8001, 0xff277f3du & 0xffffffffu, 0x123456789abcdef0ull}; for(int i=0;i<3;i++) for(int c=0;c<=65;c++) {
  { u64 m = (c==0)?0ULL:((c==1)?0xcc5ULL:0x4c5ULL); fl = shl16(a[i], c, &r); h = h*1000003ULL ^ ((u64)r) ^ ((fl & m)<<5); }
  { u64 m = (c==0)?0ULL:((c==1)?0xcc5ULL:0x4c5ULL); fl = shr16(a[i], c, &r); h = h*1000003ULL ^ ((u64)r) ^ ((fl & m)<<5); }
  { u64 m = (c==0)?0ULL:((c==1)?0xcc5ULL:0x4c5ULL); fl = sar16(a[i], c, &r); h = h*1000003ULL ^ ((u64)r) ^ ((fl & m)<<5); }
  { u64 m = (c==0)?0ULL:((c==1)?0xcc5ULL:0x4c5ULL); fl = rol16(a[i], c, &r); h = h*1000003ULL ^ ((u64)r) ^ ((fl & m)<<5); }
  { u64 m = (c==0)?0ULL:((c==1)?0xcc5ULL:0x4c5ULL); fl = ror16(a[i], c, &r); h = h*1000003ULL ^ ((u64)r) ^ ((fl & m)<<5); }
  { u64 m = (c==0)?0ULL:((c==1)?0x801ULL:0x1ULL); fl = rcl16(a[i], c, (int)(c & 1), &r); h = h*1000003ULL ^ ((u64)r) ^ ((fl & m)<<5); }
  { u64 m = (c==0)?0ULL:((c==1)?0x801ULL:0x1ULL); fl = rcr16(a[i], c, (int)(c & 1), &r); h = h*1000003ULL ^ ((u64)r) ^ ((fl & m)<<5); }
  fl = shl16_1(a[i], &r); h = h*1000003ULL ^ ((u64)r) ^ ((fl & 0xcc5ULL)<<5);
  fl = shr16_1(a[i], &r); h = h*1000003ULL ^ ((u64)r) ^ ((fl & 0xcc5ULL)<<5);
  fl = sar16_1(a[i], &r); h = h*1000003ULL ^ ((u64)r) ^ ((fl & 0xcc5ULL)<<5);
  fl = rol16_1(a[i], &r); h = h*1000003ULL ^ ((u64)r) ^ ((fl & 0xcc5ULL)<<5);
  fl = ror16_1(a[i], &r); h = h*1000003ULL ^ ((u64)r) ^ ((fl & 0xcc5ULL)<<5);
 } }
 { u32 a[] = {0x80000001u, 0xff277f3du & 0xffffffffu, 0x123456789abcdef0ull}; for(int i=0;i<3;i++) for(int c=0;c<=65;c++) {
  { u64 m = (c==0)?0ULL:((c==1)?0xcc5ULL:0x4c5ULL); fl = shl32(a[i], c, &r); h = h*1000003ULL ^ ((u64)r) ^ ((fl & m)<<5); }
  { u64 m = (c==0)?0ULL:((c==1)?0xcc5ULL:0x4c5ULL); fl = shr32(a[i], c, &r); h = h*1000003ULL ^ ((u64)r) ^ ((fl & m)<<5); }
  { u64 m = (c==0)?0ULL:((c==1)?0xcc5ULL:0x4c5ULL); fl = sar32(a[i], c, &r); h = h*1000003ULL ^ ((u64)r) ^ ((fl & m)<<5); }
  { u64 m = (c==0)?0ULL:((c==1)?0xcc5ULL:0x4c5ULL); fl = rol32(a[i], c, &r); h = h*1000003ULL ^ ((u64)r) ^ ((fl & m)<<5); }
  { u64 m = (c==0)?0ULL:((c==1)?0xcc5ULL:0x4c5ULL); fl = ror32(a[i], c, &r); h = h*1000003ULL ^ ((u64)r) ^ ((fl & m)<<5); }
  { u64 m = (c==0)?0ULL:((c==1)?0x801ULL:0x1ULL); fl = rcl32(a[i], c, (int)(c & 1), &r); h = h*1000003ULL ^ ((u64)r) ^ ((fl & m)<<5); }
  { u64 m = (c==0)?0ULL:((c==1)?0x801ULL:0x1ULL); fl = rcr32(a[i], c, (int)(c & 1), &r); h = h*1000003ULL ^ ((u64)r) ^ ((fl & m)<<5); }
  fl = shl32_1(a[i], &r); h = h*1000003ULL ^ ((u64)r) ^ ((fl & 0xcc5ULL)<<5);
  fl = shr32_1(a[i], &r); h = h*1000003ULL ^ ((u64)r) ^ ((fl & 0xcc5ULL)<<5);
  fl = sar32_1(a[i], &r); h = h*1000003ULL ^ ((u64)r) ^ ((fl & 0xcc5ULL)<<5);
  fl = rol32_1(a[i], &r); h = h*1000003ULL ^ ((u64)r) ^ ((fl & 0xcc5ULL)<<5);
  fl = ror32_1(a[i], &r); h = h*1000003ULL ^ ((u64)r) ^ ((fl & 0xcc5ULL)<<5);
 } }
 { u64 a[] = {0x8000000000000001ull, 0xff277f3du & 0xffffffffu, 0x123456789abcdef0ull}; for(int i=0;i<3;i++) for(int c=0;c<=65;c++) {
  { u64 m = (c==0)?0ULL:((c==1)?0xcc5ULL:0x4c5ULL); fl = shl64(a[i], c, &r); h = h*1000003ULL ^ ((u64)r) ^ ((fl & m)<<5); }
  { u64 m = (c==0)?0ULL:((c==1)?0xcc5ULL:0x4c5ULL); fl = shr64(a[i], c, &r); h = h*1000003ULL ^ ((u64)r) ^ ((fl & m)<<5); }
  { u64 m = (c==0)?0ULL:((c==1)?0xcc5ULL:0x4c5ULL); fl = sar64(a[i], c, &r); h = h*1000003ULL ^ ((u64)r) ^ ((fl & m)<<5); }
  { u64 m = (c==0)?0ULL:((c==1)?0xcc5ULL:0x4c5ULL); fl = rol64(a[i], c, &r); h = h*1000003ULL ^ ((u64)r) ^ ((fl & m)<<5); }
  { u64 m = (c==0)?0ULL:((c==1)?0xcc5ULL:0x4c5ULL); fl = ror64(a[i], c, &r); h = h*1000003ULL ^ ((u64)r) ^ ((fl & m)<<5); }
  { u64 m = (c==0)?0ULL:((c==1)?0x801ULL:0x1ULL); fl = rcl64(a[i], c, (int)(c & 1), &r); h = h*1000003ULL ^ ((u64)r) ^ ((fl & m)<<5); }
  { u64 m = (c==0)?0ULL:((c==1)?0x801ULL:0x1ULL); fl = rcr64(a[i], c, (int)(c & 1), &r); h = h*1000003ULL ^ ((u64)r) ^ ((fl & m)<<5); }
  fl = shl64_1(a[i], &r); h = h*1000003ULL ^ ((u64)r) ^ ((fl & 0xcc5ULL)<<5);
  fl = shr64_1(a[i], &r); h = h*1000003ULL ^ ((u64)r) ^ ((fl & 0xcc5ULL)<<5);
  fl = sar64_1(a[i], &r); h = h*1000003ULL ^ ((u64)r) ^ ((fl & 0xcc5ULL)<<5);
  fl = rol64_1(a[i], &r); h = h*1000003ULL ^ ((u64)r) ^ ((fl & 0xcc5ULL)<<5);
  fl = ror64_1(a[i], &r); h = h*1000003ULL ^ ((u64)r) ^ ((fl & 0xcc5ULL)<<5);
 } }
 rt_hex("gen_shift_rot", h); return 0; }
#endif
