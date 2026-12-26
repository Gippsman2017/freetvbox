#ifndef FREETVBOX_PRETEND_TIME_H
#define FREETVBOX_PRETEND_TIME_H

#ifndef _GNU_SOURCE
#define _GNU_SOURCE
#endif
#include <dlfcn.h>
#include <pthread.h>
#include <stdint.h>
#include <time.h>
#include <unistd.h>

void pretend_time_begin(void);
int64_t pretend_now_ms(void);
void pretend_sleep_ms(int64_t milliseconds);
int pretend_usleep(unsigned microseconds);
int pretend_nanosleep(const struct timespec *wanted, struct timespec *left);
int pretend_clock_gettime(clockid_t clock, struct timespec *now);
time_t pretend_time(time_t *now);
int pretend_thread_create(pthread_t *thread, const pthread_attr_t *attributes,
  void *(*run)(void *), void *argument);
int pretend_mutex_lock(pthread_mutex_t *mutex);
int pretend_mutex_unlock(pthread_mutex_t *mutex);
int pretend_cond_wait(pthread_cond_t *cond, pthread_mutex_t *mutex);
int pretend_cond_timedwait(pthread_cond_t *cond, pthread_mutex_t *mutex,
  const struct timespec *deadline);
int pretend_cond_signal(pthread_cond_t *cond);
int pretend_cond_broadcast(pthread_cond_t *cond);
void *pretend_dlsym(void *library, const char *name);

#define usleep pretend_usleep
#define nanosleep pretend_nanosleep
#define clock_gettime pretend_clock_gettime
#define time pretend_time
#define pthread_create pretend_thread_create
#define pthread_mutex_lock pretend_mutex_lock
#define pthread_mutex_unlock pretend_mutex_unlock
#define pthread_cond_wait pretend_cond_wait
#define pthread_cond_timedwait pretend_cond_timedwait
#define pthread_cond_signal pretend_cond_signal
#define pthread_cond_broadcast pretend_cond_broadcast
#define dlsym pretend_dlsym

#endif
