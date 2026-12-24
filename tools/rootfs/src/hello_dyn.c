#include <stdio.h>

int main(void) {
  printf("hello dyn %d %s\n", 42, "world");
  printf("mix %.2f %d %x %c\n", 3.14159, -7, 0xBEEF, 'Z');
  printf("neg %d big %ld hex %llx\n", -12345, 1234567890123L, 0xDEADBEEFCAFEBABEULL);
  return 7;
}
