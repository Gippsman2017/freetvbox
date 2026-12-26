#include <pthread.h>
#include <stdint.h>
#include <time.h>
#include <unistd.h>
#include "booking_turn.h"

#define WAITING_AT_ONCE 4
#define WAIT_MS 5000
#define POLL_MS 20

static pthread_mutex_t turn_lock = PTHREAD_MUTEX_INITIALIZER;
static int taken;
static int waiting;

static int take_if_free(void);
static int64_t now_ms(void);

int booking_turn_take(void) {
  pthread_mutex_lock(&turn_lock);
  const int waits = taken && waiting < WAITING_AT_ONCE;
  const int free_now = !taken;
  taken = 1;
  waiting += waits;
  pthread_mutex_unlock(&turn_lock);
  if (!waits) return free_now;
  int got = 0;
  const int64_t until = now_ms() + WAIT_MS;
  while (!got && now_ms() < until) {
    usleep(POLL_MS * 1000);
    got = take_if_free();
  }
  pthread_mutex_lock(&turn_lock);
  waiting--;
  pthread_mutex_unlock(&turn_lock);
  return got;
}

void booking_turn_give(void) {
  pthread_mutex_lock(&turn_lock);
  taken = 0;
  pthread_mutex_unlock(&turn_lock);
}

static int take_if_free(void) {
  pthread_mutex_lock(&turn_lock);
  const int free_now = !taken;
  taken = 1;
  pthread_mutex_unlock(&turn_lock);
  return free_now;
}

static int64_t now_ms(void) {
  struct timespec now;
  clock_gettime(CLOCK_MONOTONIC, &now);
  return (int64_t)now.tv_sec * 1000 + now.tv_nsec / 1000000;
}
