#ifndef FREETVBOX_AUTO_DELETE_H
#define FREETVBOX_AUTO_DELETE_H

#include <stdint.h>
#include "ui.h"

#define AUTO_DELETE_START_HOURS (UI_LOW_SPACE_HOURS + 2)
#define AUTO_DELETE_STOP_HOURS (UI_LOW_SPACE_HOURS + 6)
#define AUTO_DELETE_WAIT_SECONDS 120
#define AUTO_DELETE_REFUSED_LIMIT 4
#define AUTO_DELETE_REFUSED_SECONDS 600
#define AUTO_DELETE_REWATCH_DAYS 7
#define AUTO_DELETE_REWATCH_SECONDS (AUTO_DELETE_REWATCH_DAYS * 86400LL)

struct auto_delete_state {
  int64_t waiting_until;
  int64_t free_before_bytes;
  int64_t expected_free_bytes;
  int stalled;
  int emptying;
  char picked[UI_TEXT];
  char refused[AUTO_DELETE_REFUSED_LIMIT][UI_TEXT];
  int64_t refused_until[AUTO_DELETE_REFUSED_LIMIT];
  int refused_next;
};

struct auto_delete_inputs {
  const struct ui_recording *recordings;
  int recording_count;
  const struct ui_recording *deleted;
  int deleted_count;
  const char *playing_uuid;
  int make_room;
  int clock_set;
  int64_t free_bytes;
  int64_t total_bytes;
  int64_t bytes_per_hour;
  int64_t now;
};

int auto_delete_eligible(const struct ui_recording *recording, const char *playing_uuid,
  int64_t now);
int64_t auto_delete_room_bytes(const struct auto_delete_inputs *inputs);
int auto_delete_plan(struct auto_delete_state *state, const struct auto_delete_inputs *inputs,
  char (*out)[UI_TEXT], int limit);
void auto_delete_refused(struct auto_delete_state *state, int64_t now);
int auto_delete_expired(const struct auto_delete_inputs *inputs, char (*out)[UI_TEXT], int limit);

#endif
