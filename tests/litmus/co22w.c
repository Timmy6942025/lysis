// 2+2W coherence: T0: x=1; y=2 || T1: y=1; x=2.
// TSO forbids final x==1 && y==1 (each thread's stores are ordered; the cycle needs
// T0.x < T0.y < T1.y < T1.x < T0.x).
#include "litmus_common.h"

static volatile int x, y;
static Barrier bar;
static long g_iters;
static long g_bad;

static void *thread0(void *arg) {
  (void)arg;
  long bad = 0;
  for (long i = 0; i < g_iters; i++) {
    stx(&x, 0);
    stx(&y, 0);
    bar_wait(&bar);
    stx(&x, 1);
    stx(&y, 2);
    bar_wait(&bar);
    if (ldx(&x) == 1 && ldx(&y) == 1) bad++;
  }
  g_bad = bad;
  return 0;
}

static void *thread1(void *arg) {
  (void)arg;
  for (long i = 0; i < g_iters; i++) {
    bar_wait(&bar);
    stx(&y, 1);
    stx(&x, 2);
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
  printf("co22w iterations=%ld violations=%ld\n", g_iters, g_bad);
  return g_bad == 0 ? 0 : 1;
}
