#ifndef FREETVBOX_GUIDE_ONE_OFF_H
#define FREETVBOX_GUIDE_ONE_OFF_H

#include <stdint.h>
#include <stdlib.h>
#include <string.h>
#include "cjson/cJSON.h"

#define GUIDE_FILM_AND_DRAMA 1
#define GUIDE_FILM_SECONDS (75 * 60)
#define GUIDE_AIRINGS_OF_A_SERIES 3

struct guide_airing {
  uint32_t channel;
  uint32_t title;
  uint32_t code;
  int64_t start;
  int has_link;
  int has_year;
  int is_film;
};

static inline const char *guide_airing_text(const cJSON *event, const char *name) {
  const cJSON *item = cJSON_GetObjectItem(event, name);
  return cJSON_IsString(item) ? item->valuestring : "";
}

static inline double guide_airing_number(const cJSON *event, const char *name) {
  const cJSON *item = cJSON_GetObjectItem(event, name);
  return cJSON_IsNumber(item) ? item->valuedouble : 0;
}

static inline uint32_t guide_airing_key(const char *text) {
  uint32_t key = 2166136261u;
  for (; *text; text++) key = (key ^ (unsigned char)*text) * 16777619u;
  return key;
}

static inline int guide_airing_has_year(const char *title) {
  const size_t length = strlen(title);
  if (length < sizeof "(2000)") return 0;
  const char *year = title + length - strlen("(2000)");
  return year[0] == '(' && year[5] == ')' && strspn(year + 1, "0123456789") == 4;
}

static inline struct guide_airing guide_airing_of(const cJSON *event) {
  const char *title = guide_airing_text(event, "title");
  const char *code = guide_airing_text(event, "episodeUri");
  const cJSON *genre = cJSON_GetArrayItem(cJSON_GetObjectItem(event, "genre"), 0);
  const double start = guide_airing_number(event, "start");
  const double seconds = guide_airing_number(event, "stop") - start;
  return (struct guide_airing){
    .channel = guide_airing_key(guide_airing_text(event, "channelUuid")),
    .title = guide_airing_key(title),
    .code = code[0] ? guide_airing_key(code) : (uint32_t)(int64_t)start,
    .start = (int64_t)start,
    .has_link = guide_airing_text(event, "serieslinkUri")[0] != 0,
    .has_year = guide_airing_has_year(title),
    .is_film = cJSON_IsNumber(genre) && genre->valueint >> 4 == GUIDE_FILM_AND_DRAMA &&
      seconds >= GUIDE_FILM_SECONDS,
  };
}

static inline int guide_airings_read(const cJSON *entries, struct guide_airing **out) {
  const int count = cJSON_GetArraySize(entries);
  struct guide_airing *airings = calloc((size_t)count + 1, sizeof *airings);
  int read = 0;
  const cJSON *event;
  if (airings) cJSON_ArrayForEach(event, entries) airings[read++] = guide_airing_of(event);
  *out = airings;
  return read;
}

static inline int guide_is_one_off(const struct guide_airing *airings, int count, int index) {
  const struct guide_airing *shown = &airings[index];
  if (shown->has_link && !shown->has_year) return 0;
  if (shown->is_film) return 1;
  int channel_has_links = 0;
  int airings_of_title = 1;
  for (int i = 0; i < count; i++) {
    const struct guide_airing *other = &airings[i];
    if (other->channel != shown->channel) continue;
    channel_has_links |= other->has_link;
    if (other->title != shown->title || other->start == shown->start) continue;
    if (other->code != shown->code) return 0;
    airings_of_title++;
  }
  return channel_has_links && airings_of_title < GUIDE_AIRINGS_OF_A_SERIES;
}

#endif
