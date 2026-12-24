// misc_crc_loop: CRC-32 (IEEE) bitwise loop and FNV-1a over a deterministic buffer.
#include "../../../tools/cross/rt.h"
int rt_main(void){
 u32 crc=0xffffffff; u64 fnv=1469598103934665603ULL;
 u8 buf[256];
 for(int i=0;i<256;i++) buf[i]=(u8)(i*73+19);
 for(int i=0;i<256;i++){
  crc ^= buf[i];
  for(int k=0;k<8;k++) crc = (crc>>1) ^ (0xedb88320u & (0u - (crc & 1u)));
  fnv = (fnv ^ buf[i]) * 1099511628211ULL;
 }
 u64 h = ((u64)crc<<32) ^ fnv;
 rt_hex("misc_crc_loop",h); return 0;
}
