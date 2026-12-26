#ifndef FREETVBOX_LIVE_TAKEBACK_H
#define FREETVBOX_LIVE_TAKEBACK_H

#include <stddef.h>
#include <stdint.h>

#define LIVE_TAKEBACK_CHANNEL_LIMIT 128
#define LIVE_TAKEBACK_GRACE_MS 1500
#define LIVE_TAKEBACK_RETRY_MS 500
#define LIVE_TAKEBACK_HANDBACK_MS 6000

struct live_takeback_case {
  int from_tvheadend;
  int lock_only;
  int tv_tuners;
  int recording_waits;
  int held_off;
  int client_gone;
  int mux_busy;
};

struct live_takeback_wait {
  int64_t deadline;
  int64_t next_try;
  int asked;
  int held_off;
};

int live_takeback_due(const struct live_takeback_case *request);
int live_takeback_tuners_for_recordings(int tuners, int tv_tuners);
struct live_takeback_wait live_takeback_wait_start(int64_t now, int64_t deadline);
int live_takeback_wait_turn(struct live_takeback_wait *wait, int64_t now, int64_t hold_off_end,
  int can_take);
void live_takeback_wait_answer(struct live_takeback_wait *wait, int64_t now, int asked);
void live_takeback_note_tv_tuners(int count);
int live_takeback_tv_tuners(void);
void live_takeback_ask(const char *channel);
int live_takeback_take(char *channel, size_t size);
void live_takeback_cancel(void);
void live_takeback_hold_off(int64_t until_ms);
int64_t live_takeback_hold_off_end(void);

#endif
