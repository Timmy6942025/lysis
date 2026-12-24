#include <stdio.h>

extern long lysis_host_sum8(long, long, long, long, long, long, long, long);
typedef struct { long quot; long rem; } pair_t;
extern pair_t lysis_host_ldiv(long, long);

int main(void) {
  long s = lysis_host_sum8(1, 2, 3, 4, 5, 6, 7, 8);
  pair_t p = lysis_host_ldiv(1000000007L, 13L);
  printf("sum8 %ld pair %ld %ld\n", s, p.quot, p.rem);
  return 0;
}
