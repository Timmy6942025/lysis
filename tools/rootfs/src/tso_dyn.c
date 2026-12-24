#include <pthread.h>
#include <stdio.h>
#include <stdatomic.h>

// Message-passing litmus: on x86 TSO a reader that observes y == 1 must observe
// x == 1 (store x precedes store y; the reader's loads are ordered). Run many
// ping-pong rounds concurrently.
static _Atomic int x_flag;
static _Atomic int y_flag;
static _Atomic long bad;
static const int ROUNDS = 2000;

static void *writer(void *arg) {
  (void)arg;
  for (int i = 0; i < ROUNDS; i++) {
    atomic_store_explicit(&x_flag, 1, memory_order_relaxed);
    atomic_store_explicit(&y_flag, 1, memory_order_release);
    while (atomic_load_explicit(&y_flag, memory_order_acquire))
      ;
    atomic_store_explicit(&x_flag, 0, memory_order_relaxed);
  }
  return 0;
}

static void *reader(void *arg) {
  (void)arg;
  int seen = 0;
  for (int i = 0; i < ROUNDS; i++) {
    while (!atomic_load_explicit(&y_flag, memory_order_acquire))
      ;
    if (!atomic_load_explicit(&x_flag, memory_order_relaxed)) atomic_fetch_add(&bad, 1);
    seen++;
    atomic_store_explicit(&y_flag, 0, memory_order_release);
  }
  return (void *)(long)(seen > 0);
}

// Atomic increment counter across threads (LOCK XADD path).
static _Atomic long counter;
static void *bumper(void *arg) {
  (void)arg;
  for (int i = 0; i < 100000; i++) atomic_fetch_add_explicit(&counter, 1, memory_order_relaxed);
  return 0;
}

int main(void) {
  pthread_t w, r;
  pthread_create(&w, 0, writer, 0);
  pthread_create(&r, 0, reader, 0);
  pthread_join(w, 0);
  pthread_join(r, 0);
  printf("mp violations %ld\n", (long)atomic_load(&bad));

  pthread_t b1, b2;
  pthread_create(&b1, 0, bumper, 0);
  pthread_create(&b2, 0, bumper, 0);
  pthread_join(b1, 0);
  pthread_join(b2, 0);
  printf("counter %ld\n", (long)atomic_load(&counter));
  return 0;
}
