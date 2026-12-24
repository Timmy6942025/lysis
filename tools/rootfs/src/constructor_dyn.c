#include <stdio.h>

static int order[4];
static int n;

__attribute__((constructor)) static void c1(void) { order[n++] = 1; }
__attribute__((constructor)) static void c2(void) { order[n++] = 2; }
__attribute__((destructor)) static void d1(void) { printf("fini %d %d\n", n, order[0] + order[1]); }

int main(void) {
  printf("main %d %d %d\n", n, order[0], order[1]);
  return 3;
}
