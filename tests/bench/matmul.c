// matmul: 1024x1024 int64 matrix multiply (3 nested loops, cache-friendly ikj order).
#include "../../tools/cross/rt.h"
static u64 A[1024][1024], B[1024][1024], C[1024][1024];
int rt_main(void){
 for(int i=0;i<1024;i++) for(int j=0;j<1024;j++){ A[i][j]=(u64)(i*7+j*3+1)&0xff; B[i][j]=(u64)(i*5+j*11+2)&0xff; C[i][j]=0; }
 for(int i=0;i<1024;i++) for(int k=0;k<1024;k++){ u64 a=A[i][k]; for(int j=0;j<1024;j++) C[i][j]+=a*B[k][j]; }
 u64 h=0; for(int i=0;i<1024;i++) for(int j=0;j<1024;j++) h=h*31+C[i][j];
 rt_dec("matmul", h); return 0;
}
