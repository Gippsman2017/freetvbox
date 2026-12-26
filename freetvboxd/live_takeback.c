#include <pthread.h>
#include <stdio.h>
#include "live_takeback.h"

static pthread_mutex_t takeback_lock = PTHREAD_MUTEX_INITIALIZER;
static int tv_tuners_held;
static int asked;
static char asked_channel[LIVE_TAKEBACK_CHANNEL_LIMIT];
static int64_t hold_off_end;

int live_takeback_due(const struct live_takeback_case *request) {
  if (!request->from_tvheadend || request->lock_only || request->held_off) return 0;
  if (request->client_gone || request->mux_busy) return 0;
  return request->tv_tuners > 0 && request->recording_waits;
}

int live_takeback_tuners_for_recordings(int tuners, int tv_tuners) {
  const int free_tuners = tuners - tv_tuners;
  return free_tuners > 0 ? free_tuners : 0;
}

struct live_takeback_wait live_takeback_wait_start(int64_t now, int64_t deadline) {
  return (struct live_takeback_wait){
    .deadline = deadline, .next_try = now + LIVE_TAKEBACK_GRACE_MS,
  };
}

int live_takeback_wait_turn(struct live_takeback_wait *wait, int64_t now, int64_t hold_off_end,
  int can_take) {
  const int in_hold_off = can_take && now < hold_off_end;
  wait->held_off |= in_hold_off;
  const int64_t hold_off_deadline = hold_off_end + LIVE_TAKEBACK_GRACE_MS;
  if (in_hold_off && hold_off_deadline > wait->deadline) wait->deadline = hold_off_deadline;
  return can_take && !wait->asked && !wait->held_off && now >= wait->next_try;
}

void live_takeback_wait_answer(struct live_takeback_wait *wait, int64_t now, int asked) {
  wait->asked = asked;
  if (asked) wait->deadline = now + LIVE_TAKEBACK_HANDBACK_MS;
  else wait->next_try = now + LIVE_TAKEBACK_RETRY_MS;
}

void live_takeback_note_tv_tuners(int count) {
  pthread_mutex_lock(&takeback_lock);
  tv_tuners_held = count;
  pthread_mutex_unlock(&takeback_lock);
}

int live_takeback_tv_tuners(void) {
  pthread_mutex_lock(&takeback_lock);
  const int count = tv_tuners_held;
  pthread_mutex_unlock(&takeback_lock);
  return count;
}

void live_takeback_ask(const char *channel) {
  pthread_mutex_lock(&takeback_lock);
  asked = 1;
  snprintf(asked_channel, sizeof asked_channel, "%s", channel);
  pthread_mutex_unlock(&takeback_lock);
}

int live_takeback_take(char *channel, size_t size) {
  pthread_mutex_lock(&takeback_lock);
  const int waiting = asked;
  if (waiting) snprintf(channel, size, "%s", asked_channel);
  asked = 0;
  asked_channel[0] = 0;
  pthread_mutex_unlock(&takeback_lock);
  return waiting;
}

void live_takeback_cancel(void) {
  pthread_mutex_lock(&takeback_lock);
  asked = 0;
  asked_channel[0] = 0;
  pthread_mutex_unlock(&takeback_lock);
}

void live_takeback_hold_off(int64_t until_ms) {
  pthread_mutex_lock(&takeback_lock);
  hold_off_end = until_ms;
  pthread_mutex_unlock(&takeback_lock);
}

int64_t live_takeback_hold_off_end(void) {
  pthread_mutex_lock(&takeback_lock);
  const int64_t end = hold_off_end;
  pthread_mutex_unlock(&takeback_lock);
  return end;
}
