#include <stdio.h>

__thread int tv = 7;
__thread int tz;

int main(void) {
  tv += 5;
  tz = 3;
  printf("tls %d %d\n", tv, tz);
  return (tv == 12 && tz == 3) ? 0 : 1;
}
