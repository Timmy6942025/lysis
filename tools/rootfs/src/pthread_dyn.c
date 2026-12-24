#include <pthread.h>
#include <stdio.h>
#include <stdatomic.h>

static _Atomic long total = 0;
static int results[4];

static void *worker(void *arg) {
  int id = (int)(long)arg;
  long local = 0;
  for (int i = 1; i <= 1000; i++) local += (long)i * (id + 1);
  results[id] = (int)(local % 1000000);
  atomic_fetch_add(&total, local);
  return (void *)(long)(id + 100);
}

int main(void) {
  pthread_t th[4];
  for (int i = 0; i < 4; i++) {
    if (pthread_create(&th[i], 0, worker, (void *)(long)i) != 0) {
      printf("pthread_create failed %d\n", i);
      return 1;
    }
  }
  long rets = 0;
  for (int i = 0; i < 4; i++) {
    void *rv = 0;
    if (pthread_join(th[i], &rv) != 0) { printf("pthread_join failed %d\n", i); return 1; }
    rets += (long)rv;
  }
  printf("threads rets %ld total %ld mods %d %d %d %d\n", rets, (long)atomic_load(&total),
         results[0], results[1], results[2], results[3]);
  return 0;
}
