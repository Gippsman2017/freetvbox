#ifndef FREETVBOX_LIVE_RECORD_H
#define FREETVBOX_LIVE_RECORD_H

#include <stddef.h>
#include <stdint.h>
#include "cjson/cJSON.h"
#include "tvh.h"
#include "ui.h"

#define LIVE_RECORD_COMMENT "freetvbox: live"
#define LIVE_RECORD_STEP_LIMIT 2
#define LIVE_RECORD_LOOK_AFTER_START_SECONDS 2
#define LIVE_RECORD_LATE_START_SECONDS 15
#define LIVE_RECORD_DELETE_PATH "/api/idnode/delete"

enum live_record_step_kind {
  LIVE_RECORD_STOP,
  LIVE_RECORD_CANCEL,
  LIVE_RECORD_DELETE_RULE,
};

enum live_record_start {
  LIVE_RECORD_STARTED,
  LIVE_RECORD_NO_TUNER,
  LIVE_RECORD_NOT_STARTED,
  LIVE_RECORD_GONE,
};

struct live_record_manual {
  const char *channel_uuid;
  const char *channel_name;
  const char *config_uuid;
  int64_t start;
  int minutes;
  int clock_24_hour;
};

struct live_record_target {
  const char *title;
  const char *channel;
  const char *autorec;
};

struct live_record_step {
  enum live_record_step_kind kind;
  const char *uuid;
};

cJSON *live_record_manual_conf(const struct live_record_manual *manual);
void live_record_manual_title(const char *channel_name, int64_t start, int clock_24_hour,
  char *out, size_t size);
const cJSON *live_record_manual_entry(const cJSON *upcoming, const char *channel_uuid);
const struct tvh_series_rule *live_record_find_rule(const struct tvh_series_rule *rules, int count,
  const struct live_record_target *target);
int live_record_stop_and_cancel_steps(const char *entry_uuid, int recording, const char *rule_uuid,
  struct live_record_step *steps);
enum live_record_start live_record_start_outcome(const cJSON *upcoming, const cJSON *failed,
  const char *uuid);
int live_record_next_look(const cJSON *upcoming, int64_t now, int longest_seconds);
int live_record_entry_running(const cJSON *upcoming, const char *uuid, int64_t now);
const char *live_record_skipped_entry(const cJSON *upcoming, uint32_t event_id);
uint32_t live_record_title_key(const char *title);
uint32_t live_record_same_show(const cJSON *listing, uint32_t title_key, int64_t start,
  int64_t stop);
int live_record_tuner_free(const struct ui_tuner *tuners, const int *recording, int count,
  uint32_t frequency_hz);

#endif
