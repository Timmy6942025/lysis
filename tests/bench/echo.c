// echo: streaming load/store + XOR reduction over a 1 MiB buffer, repeated (memory bandwidth).
#include "../../tools/cross/rt.h"
static u64 buf[131072]; // 1 MiB
static u64 out[131072];
int rt_main(void){
 for(int i=0;i<131072;i++) buf[i]=(u64)i*0x9e3779b97f4a7c15ull;
 for(int rep=0; rep<1024; rep++){
  for(int i=0;i<131072;i++) out[i]=buf[i]^((u64)rep*0x1111 + i);
  for(int i=0;i<131072;i++) buf[i]=out[i]+1;
 }
 u64 h=0; for(int i=0;i<131072;i++) h^=buf[i]*31;
 rt_dec("echo", h); return 0;
}
