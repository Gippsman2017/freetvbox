#include <string.h>
#include "player_rescue.h"

static int is_running(const cJSON *entry);
static int is_planned(const cJSON *entry, int64_t now);
static int count_planned_before(const cJSON *entries, int64_t limit, int64_t now,
  int64_t *ends_at);
static int64_t later(int64_t a, int64_t b);
static int64_t moment_of(const cJSON *entry, const char *padded, const char *plain);
static int64_t number_of(const cJSON *entry, const char *name);

enum player_rescue_plan player_rescue_decide(const struct player_rescue_input *input) {
  if (!input->stopped_for_good) return PLAYER_RESCUE_NONE;
  if (input->updating) return PLAYER_RESCUE_AFTER_UPDATE;
  if (!input->tvheadend_answered) return PLAYER_RESCUE_AFTER_CHECK;
  if (input->recordings.running || input->recordings.planned) return PLAYER_RESCUE_AFTER_RECORDING;
  if (input->scanning) return PLAYER_RESCUE_AFTER_SCAN;
  if (input->restarts_not_saved || input->recent_restarts >= PLAYER_RESCUE_LIMIT) {
    return PLAYER_RESCUE_BY_HAND;
  }
  return PLAYER_RESCUE_RESTART;
}

void player_rescue_read_upcoming(const cJSON *upcoming, int64_t now,
  struct player_rescue_recordings *out) {
  *out = (struct player_rescue_recordings){0};
  const cJSON *entries = cJSON_GetObjectItemCaseSensitive(upcoming, "entries");
  const cJSON *entry;
  cJSON_ArrayForEach(entry, entries) {
    if (!is_running(entry)) continue;
    out->running++;
    out->ends_at = later(out->ends_at, moment_of(entry, "stop_real", "stop"));
  }
  int64_t known_end;
  do {
    known_end = out->ends_at;
    const int64_t limit = later(known_end, now) + PLAYER_RESCUE_DUE_SECONDS;
    out->planned = count_planned_before(entries, limit, now, &out->ends_at);
  } while (out->ends_at != known_end);
}

int player_rescue_recent(const struct player_rescue_restarts *restarts, int64_t now) {
  int recent = 0;
  for (int i = 0; i < PLAYER_RESCUE_LIMIT; i++) {
    const int64_t apart = now - restarts->at[i];
    recent += restarts->at[i] > 0 && apart < PLAYER_RESCUE_LIMIT_SECONDS &&
      apart > -PLAYER_RESCUE_LIMIT_SECONDS;
  }
  return recent;
}

void player_rescue_note(struct player_rescue_restarts *restarts, int64_t now) {
  memmove(restarts->at + 1, restarts->at, sizeof restarts->at - sizeof restarts->at[0]);
  restarts->at[0] = now;
}

static int count_planned_before(const cJSON *entries, int64_t limit, int64_t now,
  int64_t *ends_at) {
  int planned = 0;
  const cJSON *entry;
  cJSON_ArrayForEach(entry, entries) {
    if (!is_planned(entry, now) || moment_of(entry, "start_real", "start") >= limit) continue;
    planned++;
    *ends_at = later(*ends_at, moment_of(entry, "stop_real", "stop"));
  }
  return planned;
}

static int is_running(const cJSON *entry) {
  const cJSON *status = cJSON_GetObjectItemCaseSensitive(entry, "sched_status");
  return cJSON_IsString(status) && !strncmp(status->valuestring, "recording", 9);
}

static int is_planned(const cJSON *entry, int64_t now) {
  if (is_running(entry)) return 0;
  if (cJSON_IsFalse(cJSON_GetObjectItemCaseSensitive(entry, "enabled"))) return 0;
  const int64_t stop = moment_of(entry, "stop_real", "stop");
  const int finished = stop > 0 && stop < now;
  return !finished && moment_of(entry, "start_real", "start") > 0;
}

static int64_t later(int64_t a, int64_t b) {
  return a > b ? a : b;
}

static int64_t moment_of(const cJSON *entry, const char *padded, const char *plain) {
  const int64_t with_padding = number_of(entry, padded);
  return with_padding > 0 ? with_padding : number_of(entry, plain);
}

static int64_t number_of(const cJSON *entry, const char *name) {
  const cJSON *item = cJSON_GetObjectItemCaseSensitive(entry, name);
  return cJSON_IsNumber(item) ? (int64_t)item->valuedouble : 0;
}
