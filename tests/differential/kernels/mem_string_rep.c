// mem_string_rep: REP MOVSB/STOSB/SCASB/CMPSB, CLD/STD direction flag.
#include "../../../tools/cross/rt.h"
__attribute__((noinline)) static u64 rep_movsb(u8*d,const u8*s,u64 n){ __asm__ volatile("cld\n rep movsb" : "+D"(d), "+S"(s), "+c"(n) : : "memory"); return n; }
__attribute__((noinline)) static u64 rep_stosb(u8*d,u8 v,u64 n){ __asm__ volatile("cld\n rep stosb" : "+D"(d), "+c"(n) : "a"(v) : "memory"); return n; }
__attribute__((noinline)) static u64 rep_scasb(const u8*d,u8 v,u64 n){ u64 r;
 __asm__ volatile("cld\n repne scasb\n setz %%al" : "=a"(r), "+D"(d), "+c"(n) : "a"(v) : "cc", "memory"); return (r&1) ^ (n<<1); }
__attribute__((noinline)) static u64 rep_cmpsb(const u8*a,const u8*b,u64 n){ u64 r;
 __asm__ volatile("cld\n repe cmpsb\n setz %%al" : "=a"(r), "+S"(a), "+D"(b), "+c"(n) : : "cc", "memory"); return (r&1) ^ (n<<3); }
__attribute__((noinline)) static u64 rep_movsb_back(u8*d,const u8*s,u64 n){ d+=n-1; s+=n-1;
 __asm__ volatile("std\n rep movsb\n cld" : "+D"(d), "+S"(s), "+c"(n) : : "memory"); return n; }
int rt_main(void){
 u8 a[64], b[64];
 u64 h=1469598103934665603ULL;
 for(int i=0;i<64;i++){ a[i]=(u8)(i*37+11); b[i]=0; }
 rep_movsb(b,a,64);
 for(int i=0;i<64;i++) h=h*131+b[i];
 for(int i=0;i<64;i+=7) h=h*1000003ULL^rep_scasb(a,(u8)(i*37+11),64);
 rep_stosb(b,0x5a,64); for(int i=0;i<64;i++) h=h*131+b[i];
 for(int i=0;i<64;i++) b[i]=a[i]^((i&3)==0?1:0);
 h=h*1000003ULL^rep_cmpsb(a,b,64);
 rep_movsb_back(b+8,a,32); for(int i=0;i<64;i++) h=h*131+b[i];
 rt_hex("mem_string_rep",h); return 0;
}
