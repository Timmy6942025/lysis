// Message passing (MP): T0: x=1; y=1 || T1: while(!y); r1=x.
// x86 TSO forbids r1==0: the writer's two stores are ordered and the reader's loads too.
#include "litmus_common.h"

static volatile int x, y, r1;
static Barrier bar;
static long g_iters;
static long g_bad;

static void *thread0(void *arg) {
  (void)arg;
  long bad = 0;
  for (long i = 0; i < g_iters; i++) {
    stx(&x, 0);
    stx(&y, 0);
    r1 = -1;
    bar_wait(&bar);
    stx(&x, 1);
    stx(&y, 1);
    bar_wait(&bar);
    if (r1 == 0) bad++;
  }
  g_bad = bad;
  return 0;
}

static void *thread1(void *arg) {
  (void)arg;
  for (long i = 0; i < g_iters; i++) {
    bar_wait(&bar);
    while (ldx(&y) == 0) {
      __asm__ volatile("pause");
    }
    r1 = ldx(&x);
    bar_wait(&bar);
  }
  return 0;
}

int main(int argc, char **argv) {
  g_iters = get_iters(argc, argv);
  bar_init(&bar, 2);
  pthread_t t0, t1;
  pthread_create(&t0, 0, thread0, 0);
  pthread_create(&t1, 0, thread1, 0);
  pthread_join(t0, 0);
  pthread_join(t1, 0);
  printf("mp iterations=%ld violations=%ld\n", g_iters, g_bad);
  return g_bad == 0 ? 0 : 1;
}
