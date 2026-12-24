#include <stdio.h>
#include <stdlib.h>
#include <string.h>

int main(void) {
  char *p = malloc(64);
  if (!p) { printf("malloc failed\n"); return 1; }
  strcpy(p, "heap");
  strcat(p, "-ok");
  printf("str %s len %zu cmp %d\n", p, strlen(p), strcmp(p, "heap-ok"));
  char *q = realloc(p, 128);
  if (!q) { printf("realloc failed\n"); return 1; }
  memset(q, 'x', 16);
  q[16] = 0;
  printf("realloc %.5s\n", q);
  int *arr = calloc(8, sizeof(int));
  long sum = 0;
  for (int i = 0; i < 8; i++) { arr[i] = i * i; sum += arr[i]; }
  printf("calloc sum %ld\n", sum);
  free(q);
  free(arr);
  char buf[32];
  snprintf(buf, sizeof buf, "%d:%s", 99, "sn");
  printf("snprintf %s atoi %d strtol %ld\n", buf, atoi("314"), strtol("ff", 0, 16));
  printf("isalpha %d toupper %c\n", 1, 'a');
  return 0;
}
