#include "pretend_time.h"
#undef usleep
#undef nanosleep
#undef clock_gettime
#undef time
#undef pthread_create
#undef pthread_mutex_lock
#undef pthread_mutex_unlock
#undef pthread_cond_wait
#undef pthread_cond_timedwait
#undef pthread_cond_signal
#undef pthread_cond_broadcast
#undef dlsym
#include <errno.h>
#include <stdio.h>
#include <stdlib.h>

#define THREAD_LIMIT 8
#define BEGAN_US 1000000000LL
#define NEVER INT64_MAX

struct pretend_thread {
  pthread_cond_t turn;
  const void *waits_for;
  int64_t wakes_us;
  int ready;
  int timed_out;
  void *(*run)(void *);
  void *argument;
};

static pthread_mutex_t baton = PTHREAD_MUTEX_INITIALIZER;
static struct pretend_thread threads[THREAD_LIMIT];
static int thread_count;
static int running;
static int64_t now_us = BEGAN_US;
static __thread int own_number;

static void *begin_thread(void *argument);
static void wait_until(const void *waits_for, int64_t wakes_us);
static void hand_over(void);
static int next_ready(void);
static int next_to_wake(void);
static void wake(const void *waited_for, int limit);
static int64_t microseconds_of(const struct timespec *moment);

void pretend_time_begin(void) {
  pthread_mutex_lock(&baton);
  pthread_cond_init(&threads[0].turn, NULL);
  thread_count = 1;
}

int64_t pretend_now_ms(void) {
  return now_us / 1000;
}

void pretend_sleep_ms(int64_t milliseconds) {
  wait_until(NULL, now_us + milliseconds * 1000);
}

int pretend_usleep(unsigned microseconds) {
  wait_until(NULL, now_us + microseconds);
  return 0;
}

int pretend_nanosleep(const struct timespec *wanted, struct timespec *left) {
  (void)left;
  wait_until(NULL, now_us + microseconds_of(wanted));
  return 0;
}

int pretend_clock_gettime(clockid_t clock, struct timespec *now) {
  (void)clock;
  now->tv_sec = now_us / 1000000;
  now->tv_nsec = now_us % 1000000 * 1000;
  return 0;
}

time_t pretend_time(time_t *now) {
  if (now) *now = now_us / 1000000;
  return now_us / 1000000;
}

int pretend_thread_create(pthread_t *thread, const pthread_attr_t *attributes,
  void *(*run)(void *), void *argument) {
  if (thread_count == THREAD_LIMIT) return EAGAIN;
  struct pretend_thread *added = &threads[thread_count];
  *added = (struct pretend_thread){.ready = 1, .run = run, .argument = argument};
  pthread_cond_init(&added->turn, NULL);
  void *number = (void *)(intptr_t)thread_count;
  const int failed = pthread_create(thread, attributes, begin_thread, number);
  if (!failed) thread_count++;
  return failed;
}

int pretend_mutex_lock(pthread_mutex_t *mutex) {
  while (pthread_mutex_trylock(mutex) == EBUSY) wait_until(mutex, NEVER);
  return 0;
}

int pretend_mutex_unlock(pthread_mutex_t *mutex) {
  const int failed = pthread_mutex_unlock(mutex);
  wake(mutex, THREAD_LIMIT);
  return failed;
}

int pretend_cond_wait(pthread_cond_t *cond, pthread_mutex_t *mutex) {
  pretend_mutex_unlock(mutex);
  wait_until(cond, NEVER);
  return pretend_mutex_lock(mutex);
}

int pretend_cond_timedwait(pthread_cond_t *cond, pthread_mutex_t *mutex,
  const struct timespec *deadline) {
  pretend_mutex_unlock(mutex);
  wait_until(cond, microseconds_of(deadline));
  const int timed_out = threads[own_number].timed_out;
  pretend_mutex_lock(mutex);
  return timed_out ? ETIMEDOUT : 0;
}

int pretend_cond_signal(pthread_cond_t *cond) {
  wake(cond, 1);
  return 0;
}

int pretend_cond_broadcast(pthread_cond_t *cond) {
  wake(cond, THREAD_LIMIT);
  return 0;
}

static void *begin_thread(void *argument) {
  own_number = (int)(intptr_t)argument;
  struct pretend_thread *self = &threads[own_number];
  pthread_mutex_lock(&baton);
  while (running != own_number) pthread_cond_wait(&self->turn, &baton);
  void *result = self->run(self->argument);
  self->wakes_us = NEVER;
  self->ready = 0;
  hand_over();
  pthread_mutex_unlock(&baton);
  return result;
}

static void wait_until(const void *waits_for, int64_t wakes_us) {
  struct pretend_thread *self = &threads[own_number];
  self->waits_for = waits_for;
  self->wakes_us = wakes_us;
  self->ready = 0;
  self->timed_out = 0;
  hand_over();
  while (running != own_number) pthread_cond_wait(&self->turn, &baton);
}

static void hand_over(void) {
  int next = next_ready();
  if (next < 0) {
    next = next_to_wake();
    if (threads[next].wakes_us > now_us) now_us = threads[next].wakes_us;
    threads[next].ready = 1;
    threads[next].timed_out = 1;
  }
  running = next;
  if (next != own_number) pthread_cond_signal(&threads[next].turn);
}

static int next_ready(void) {
  for (int step = 1; step <= thread_count; step++) {
    const int number = (own_number + step) % thread_count;
    if (threads[number].ready) return number;
  }
  return -1;
}

static int next_to_wake(void) {
  int next = 0;
  for (int number = 1; number < thread_count; number++) {
    if (threads[number].wakes_us < threads[next].wakes_us) next = number;
  }
  if (threads[next].wakes_us != NEVER) return next;
  fprintf(stderr, "pretend time: every thread waits for another one\n");
  abort();
}

static void wake(const void *waited_for, int limit) {
  for (int number = 0; number < thread_count && limit; number++) {
    struct pretend_thread *sleeper = &threads[number];
    if (sleeper->ready || sleeper->waits_for != waited_for) continue;
    sleeper->ready = 1;
    limit--;
  }
}

static int64_t microseconds_of(const struct timespec *moment) {
  return (int64_t)moment->tv_sec * 1000000 + moment->tv_nsec / 1000;
}
