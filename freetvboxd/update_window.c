#include <string.h>
#include "update_window.h"

static int in_overnight_window(int local_hour);
static int finished_before(const cJSON *entry, int64_t now);
static int64_t start_of(const cJSON *entry);
static double number_of(const cJSON *object, const char *name);

enum update_wait update_window_decide(const struct update_window_input *input) {
  if (input->reset_waiting) return UPDATE_WAIT_IN_USE;
  if (!input->clock_synced) return UPDATE_WAIT_CLOCK;
  if (!input->tvheadend_answered) return UPDATE_WAIT_TVHEADEND;
  if (input->recording_now) return UPDATE_WAIT_RECORDING;
  if (input->next_start > 0 && input->next_start - input->now < UPDATE_DUE_MARGIN_SECONDS) {
    return UPDATE_WAIT_DUE;
  }
  if (input->forced) return UPDATE_GO;
  if (input->standby_seconds >= UPDATE_STANDBY_SECONDS) return UPDATE_GO;
  return in_overnight_window(input->local_hour) ? UPDATE_GO : UPDATE_WAIT_IN_USE;
}

enum update_revert update_window_revert(int has_previous, int installing) {
  if (!has_previous) return UPDATE_REVERT_NO_PREVIOUS;
  if (installing) return UPDATE_REVERT_INSTALLING;
  return UPDATE_REVERT_STARTED;
}

int update_window_prompt_due(int64_t ready_since, int64_t snooze_until, int64_t now) {
  if (ready_since <= 0 || now < snooze_until) return 0;
  return now - ready_since >= UPDATE_PROMPT_AFTER_SECONDS;
}

void update_window_read_upcoming(const cJSON *upcoming, int64_t now,
  struct update_recordings *out) {
  out->recording_now = 0;
  out->next_start = 0;
  const cJSON *entry;
  cJSON_ArrayForEach(entry, cJSON_GetObjectItemCaseSensitive(upcoming, "entries")) {
    const cJSON *status = cJSON_GetObjectItemCaseSensitive(entry, "sched_status");
    if (cJSON_IsString(status) && !strncmp(status->valuestring, "recording", 9)) {
      out->recording_now = 1;
      continue;
    }
    if (finished_before(entry, now)) continue;
    int64_t start = start_of(entry);
    if (start <= 0) continue;
    if (start < now) start = now;
    if (!out->next_start || start < out->next_start) out->next_start = start;
  }
}

static int in_overnight_window(int local_hour) {
  return local_hour >= UPDATE_WINDOW_FIRST_HOUR && local_hour < UPDATE_WINDOW_END_HOUR;
}

static int finished_before(const cJSON *entry, int64_t now) {
  const double padded = number_of(entry, "stop_real");
  const double stop = padded > 0 ? padded : number_of(entry, "stop");
  return stop > 0 && stop < now;
}

static int64_t start_of(const cJSON *entry) {
  const double padded = number_of(entry, "start_real");
  return (int64_t)(padded > 0 ? padded : number_of(entry, "start"));
}

static double number_of(const cJSON *object, const char *name) {
  const cJSON *item = cJSON_GetObjectItemCaseSensitive(object, name);
  return cJSON_IsNumber(item) ? item->valuedouble : 0;
}
