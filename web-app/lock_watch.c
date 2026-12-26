#include <stdio.h>
#include <time.h>
#include "../freetvboxd/cjson/cJSON.h"
#include "lock_watch.h"

#define CHECK_MS 10000
#define UNANSWERED_LIMIT 3

static int64_t now_ms(void);

void lock_watch_start(struct lock_watch *watch, const struct upstream *freetvboxd,
  const char *kind, const char *uuid) {
  watch->freetvboxd = *freetvboxd;
  snprintf(watch->path, sizeof watch->path, "/parental/locked?%s=%s", kind, uuid);
  watch->next_check_ms = now_ms() + CHECK_MS;
  watch->unanswered = 0;
}

int lock_watch_locked(struct lock_watch *watch) {
  if (now_ms() < watch->next_check_ms) return 0;
  struct upstream_response response;
  const int failed = upstream_get(&watch->freetvboxd, watch->path, &response);
  cJSON *answer = failed || response.status != 200 ? NULL : cJSON_Parse(response.body);
  if (!failed) upstream_response_free(&response);
  const cJSON *locked = cJSON_GetObjectItem(answer, "locked");
  watch->unanswered = cJSON_IsBool(locked) ? 0 : watch->unanswered + 1;
  const int stops = cJSON_IsTrue(locked) || watch->unanswered >= UNANSWERED_LIMIT;
  cJSON_Delete(answer);
  watch->next_check_ms = now_ms() + CHECK_MS;
  if (stops) printf("WEB PARENTAL_STOP %s\n", watch->path);
  return stops;
}

static int64_t now_ms(void) {
  struct timespec now;
  clock_gettime(CLOCK_MONOTONIC, &now);
  return (int64_t)now.tv_sec * 1000 + now.tv_nsec / 1000000;
}
