#include <stdio.h>

int main(void) {
  printf("before flush %d\n", 123);
  fflush(stdout);
  fputs("fputs line\n", stdout);
  fputc('X', stdout);
  fputc('\n', stdout);
  fwrite("fwrite line\n", 1, 12, stdout);
  printf("after flush %.1f\n", 2.5);
  fflush(NULL);
  return 3;
}
