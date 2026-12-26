#include <stdio.h>
#include <string.h>
#include "guide_event.h"

#define ENTRIES_PATH "/api/dvr/entry/grid?limit=100000"
#define PATH_SIZE 160

static const cJSON *entry_holding(const cJSON *entries, uint32_t event_id);
static cJSON *load_from_listing(cJSON *(*get)(const char *path), const cJSON *holder,
  uint32_t event_id);
static const cJSON *event_with_id(const cJSON *listing, uint32_t event_id);
static const cJSON *event_that_replaced(const cJSON *listing, const cJSON *holder);
static int records_event(const cJSON *entry, const cJSON *event);
static int is_same_airing(const cJSON *entry, const cJSON *event);
static int covers_middle_of(const cJSON *span, const cJSON *other);
static double number_of(const cJSON *object, const char *name);
static const char *text_of(const cJSON *object, const char *name);

cJSON *guide_event_load(cJSON *(*get)(const char *path), uint32_t event_id) {
  cJSON *entries = get(ENTRIES_PATH);
  if (!entries) return NULL;
  const cJSON *holder = entry_holding(entries, event_id);
  char path[PATH_SIZE];
  snprintf(path, sizeof path, "/api/epg/events/load?eventId=%u", event_id);
  cJSON *loaded = holder ? load_from_listing(get, holder, event_id) : get(path);
  cJSON_Delete(entries);
  return loaded;
}

const cJSON *guide_event_recording(const cJSON *upcoming, const cJSON *event) {
  const cJSON *same_airing = NULL;
  const cJSON *entry;
  cJSON_ArrayForEach(entry, cJSON_GetObjectItem(upcoming, "entries")) {
    if (cJSON_IsFalse(cJSON_GetObjectItem(entry, "enabled"))) continue;
    if (records_event(entry, event)) return entry;
    if (!same_airing && is_same_airing(entry, event)) same_airing = entry;
  }
  return same_airing;
}

static int records_event(const cJSON *entry, const cJSON *event) {
  const double event_id = number_of(event, "eventId");
  return event_id > 0 && number_of(entry, "broadcast") == event_id &&
    !strcmp(text_of(entry, "channel"), text_of(event, "channelUuid"));
}

static int is_same_airing(const cJSON *entry, const cJSON *event) {
  const char *title = text_of(event, "title");
  return title[0] && !strcmp(text_of(entry, "disp_title"), title) &&
    !strcmp(text_of(entry, "channel"), text_of(event, "channelUuid")) &&
    (covers_middle_of(entry, event) || covers_middle_of(event, entry));
}

static int covers_middle_of(const cJSON *span, const cJSON *other) {
  const double middle = (number_of(other, "start") + number_of(other, "stop")) / 2;
  return number_of(span, "start") <= middle && middle < number_of(span, "stop");
}

static const cJSON *entry_holding(const cJSON *entries, uint32_t event_id) {
  const cJSON *entry;
  cJSON_ArrayForEach(entry, cJSON_GetObjectItem(entries, "entries")) {
    if (event_id && number_of(entry, "broadcast") == (double)event_id) return entry;
  }
  return NULL;
}

static cJSON *load_from_listing(cJSON *(*get)(const char *path), const cJSON *holder,
  uint32_t event_id) {
  char path[PATH_SIZE];
  snprintf(path, sizeof path, "/api/epg/events/grid?channel=%s&sort=start&dir=ASC&limit=1000",
    text_of(holder, "channel"));
  cJSON *listing = text_of(holder, "channel")[0] ? get(path) : cJSON_CreateObject();
  if (!listing) return NULL;
  const cJSON *listed = event_with_id(listing, event_id);
  const cJSON *event = listed ? listed : event_that_replaced(listing, holder);
  cJSON *loaded = cJSON_CreateObject();
  cJSON *events = cJSON_AddArrayToObject(loaded, "entries");
  if (event) cJSON_AddItemToArray(events, cJSON_Duplicate(event, 1));
  cJSON_Delete(listing);
  return loaded;
}

static const cJSON *event_with_id(const cJSON *listing, uint32_t event_id) {
  const cJSON *event;
  cJSON_ArrayForEach(event, cJSON_GetObjectItem(listing, "entries")) {
    if (number_of(event, "eventId") == (double)event_id) return event;
  }
  return NULL;
}

static const cJSON *event_that_replaced(const cJSON *listing, const cJSON *holder) {
  const cJSON *event;
  cJSON_ArrayForEach(event, cJSON_GetObjectItem(listing, "entries")) {
    const int overlaps = number_of(event, "start") < number_of(holder, "stop") &&
      number_of(holder, "start") < number_of(event, "stop");
    if (overlaps && !strcmp(text_of(event, "title"), text_of(holder, "disp_title"))) return event;
  }
  return NULL;
}

static double number_of(const cJSON *object, const char *name) {
  const cJSON *item = cJSON_GetObjectItem(object, name);
  return cJSON_IsNumber(item) ? item->valuedouble : 0;
}

static const char *text_of(const cJSON *object, const char *name) {
  const cJSON *item = cJSON_GetObjectItem(object, name);
  return cJSON_IsString(item) ? item->valuestring : "";
}
