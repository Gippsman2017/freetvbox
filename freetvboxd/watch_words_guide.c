#include <ctype.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include "watch_words.h"
#include "watch_words_guide.h"

#define DAY_SECONDS 86400
#define HOUR_SECONDS 3600
#define KNOWN_WINDOW_HOURS 3
#define KNOWN_SHARE 2
#define PREVIEW_FETCH 5000
#define SCOPE_FETCH 2500
#define WINDOW_FETCH 2000

static void words_path(const char *words, int descriptions, int limit, int64_t now, char *out,
  size_t size);
static void events_path(const char *search, int limit, int64_t after, int64_t before, char *out,
  size_t size);
static void encode(const char *text, char *out, size_t size);
static int listed(const cJSON *const *events, int count, const char *channel_uuid);
static int counted(const cJSON *const *events, int count, const cJSON *event);
static struct watch_words_showing showing_of(const cJSON *event);
static const char *text_of(const cJSON *event, const char *name);
static int64_t number_of(const cJSON *object, const char *name);

void watch_words_guide_path(int64_t now, char *out, size_t size) {
  const int64_t tomorrow = now + DAY_SECONDS;
  events_path("", WINDOW_FETCH, tomorrow, tomorrow + KNOWN_WINDOW_HOURS * HOUR_SECONDS, out, size);
}

int watch_words_guide_known(const cJSON *grid, const struct watch_words_channels *channels) {
  const cJSON *events = cJSON_GetObjectItem(grid, "entries");
  const cJSON **seen = calloc((size_t)cJSON_GetArraySize(events) + 1, sizeof *seen);
  int count = 0;
  const cJSON *event;
  cJSON_ArrayForEach(event, events) {
    const char *uuid = text_of(event, "channelUuid");
    if (!seen || !channels->records(channels->context, uuid)) continue;
    if (!listed(seen, count, uuid)) seen[count++] = event;
  }
  free(seen);
  return count > 0 && count * KNOWN_SHARE >= channels->count;
}

void watch_words_preview_path(const char *words, int64_t now, char *out, size_t size) {
  words_path(words, 1, PREVIEW_FETCH, now, out, size);
}

void watch_words_scope_path(const char *words, int descriptions, int64_t now, char *out,
  size_t size) {
  words_path(words, descriptions, SCOPE_FETCH, now, out, size);
}

int watch_words_find(const char *words, const cJSON *grid,
  const struct watch_words_channels *channels, struct watch_words_matches *found) {
  const cJSON *events = cJSON_GetObjectItem(grid, "entries");
  const int size = cJSON_GetArraySize(events);
  memset(found, 0, sizeof *found);
  if (!cJSON_IsArray(events)) return 1;
  found->events = calloc((size_t)size + 1, sizeof *found->events);
  if (!found->events) return 1;
  found->cut_short = number_of(grid, "totalCount") > size;
  const cJSON *event;
  cJSON_ArrayForEach(event, events) {
    if (!channels->records(channels->context, text_of(event, "channelUuid"))) continue;
    if (counted(found->events, found->descriptions, event)) continue;
    found->events[found->descriptions++] = event;
    found->titles += watch_words_match(words, text_of(event, "title"));
  }
  return 0;
}

void watch_words_matches_free(struct watch_words_matches *found) {
  free(found->events);
  found->events = NULL;
}

enum watch_words_verdict watch_words_judge(const struct watch_words_matches *found,
  int descriptions) {
  const int count = descriptions ? found->descriptions : found->titles;
  return watch_words_over_limit(count) || found->cut_short ? WATCH_WORDS_OVER_LIMIT
    : WATCH_WORDS_ALLOWED;
}

static void words_path(const char *words, int descriptions, int limit, int64_t now, char *out,
  size_t size) {
  char pattern[WATCH_WORDS_PATTERN_SIZE];
  char title[sizeof pattern * 3];
  char search[sizeof title + 32];
  watch_words_pattern(words, pattern, sizeof pattern);
  encode(pattern, title, sizeof title);
  snprintf(search, sizeof search, "&fulltext=%d&title=%s", descriptions, title);
  events_path(search, limit, now, now + WATCH_WORDS_DAYS * DAY_SECONDS, out, size);
}

static void events_path(const char *search, int limit, int64_t after, int64_t before, char *out,
  size_t size) {
  char filter[256];
  char encoded[sizeof filter * 3];
  snprintf(filter, sizeof filter,
    "[{\"field\":\"stop\",\"type\":\"numeric\",\"value\":%lld,\"comparison\":\"gt\"},"
    "{\"field\":\"start\",\"type\":\"numeric\",\"value\":%lld,\"comparison\":\"lt\"}]",
    (long long)after, (long long)before);
  encode(filter, encoded, sizeof encoded);
  snprintf(out, size, "/api/epg/events/grid?limit=%d&sort=start&dir=ASC%s&filter=%s", limit, search,
    encoded);
}

static void encode(const char *text, char *out, size_t size) {
  static const char digits[] = "0123456789ABCDEF";
  size_t used = 0;
  for (const unsigned char *at = (const unsigned char *)text; *at && used + 4 <= size; at++) {
    if (isalnum(*at) || strchr("-_.~", *at)) {
      out[used++] = (char)*at;
      continue;
    }
    out[used++] = '%';
    out[used++] = digits[*at >> 4];
    out[used++] = digits[*at & 15];
  }
  out[used] = 0;
}

static int listed(const cJSON *const *events, int count, const char *channel_uuid) {
  for (int i = 0; i < count; i++) {
    if (!strcmp(text_of(events[i], "channelUuid"), channel_uuid)) return 1;
  }
  return 0;
}

static int counted(const cJSON *const *events, int count, const cJSON *event) {
  const struct watch_words_showing showing = showing_of(event);
  for (int i = count - 1; i >= 0; i--) {
    const struct watch_words_showing known = showing_of(events[i]);
    if (showing.start - known.start > WATCH_WORDS_SIMULCAST_SECONDS) return 0;
    if (watch_words_same_showing(&known, &showing)) return 1;
  }
  return 0;
}

static struct watch_words_showing showing_of(const cJSON *event) {
  return (struct watch_words_showing){text_of(event, "title"), number_of(event, "start"),
    number_of(event, "stop")};
}

static const char *text_of(const cJSON *event, const char *name) {
  const cJSON *item = cJSON_GetObjectItem(event, name);
  return cJSON_IsString(item) ? item->valuestring : "";
}

static int64_t number_of(const cJSON *object, const char *name) {
  const cJSON *item = cJSON_GetObjectItem(object, name);
  return cJSON_IsNumber(item) ? (int64_t)item->valuedouble : 0;
}
