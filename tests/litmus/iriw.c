// IRIW: T0: x=1 || T1: y=1 || T2: r1=x; r2=y || T3: r3=y; r4=x.
// TSO forbids (r1==1&&r2==0) && (r3==1&&r4==0) (load-load order in each reader).
#include "litmus_common.h"

static volatile int x, y, r1, r2, r3, r4;
static Barrier bar;
static long g_iters;
static long g_bad;
#define NTHREADS 4

static void *t0_fn(void *arg) {
  (void)arg;
  long bad = 0;
  for (long i = 0; i < g_iters; i++) {
    stx(&x, 0);
    stx(&y, 0);
    r1 = r2 = r3 = r4 = 0;
    bar_wait(&bar);
    stx(&x, 1);
    bar_wait(&bar);
    if ((r1 == 1 && r2 == 0) && (r3 == 1 && r4 == 0)) bad++;
  }
  g_bad = bad;
  return 0;
}

static void *t1_fn(void *arg) {
  (void)arg;
  for (long i = 0; i < g_iters; i++) {
    bar_wait(&bar);
    stx(&y, 1);
    bar_wait(&bar);
  }
  return 0;
}

static void *t2_fn(void *arg) {
  (void)arg;
  for (long i = 0; i < g_iters; i++) {
    bar_wait(&bar);
    r1 = ldx(&x);
    r2 = ldx(&y);
    bar_wait(&bar);
  }
  return 0;
}

static void *t3_fn(void *arg) {
  (void)arg;
  for (long i = 0; i < g_iters; i++) {
    bar_wait(&bar);
    r3 = ldx(&y);
    r4 = ldx(&x);
    bar_wait(&bar);
  }
  return 0;
}

int main(int argc, char **argv) {
  g_iters = get_iters(argc, argv);
  bar_init(&bar, NTHREADS);
  pthread_t t0, t1, t2, t3;
  pthread_create(&t0, 0, t0_fn, 0);
  pthread_create(&t1, 0, t1_fn, 0);
  pthread_create(&t2, 0, t2_fn, 0);
  pthread_create(&t3, 0, t3_fn, 0);
  pthread_join(t0, 0);
  pthread_join(t1, 0);
  pthread_join(t2, 0);
  pthread_join(t3, 0);
  printf("iriw iterations=%ld violations=%ld\n", g_iters, g_bad);
  return g_bad == 0 ? 0 : 1;
}
