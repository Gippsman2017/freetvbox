#ifndef FREETVBOX_FAKE_TVHEADEND_H
#define FREETVBOX_FAKE_TVHEADEND_H

#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include "cjson/cJSON.h"

#define FAKE_LIMIT 64
#define FAKE_FORM 512
#define SHARED __attribute__((unused)) static
#define FIRST_NEW_ID 900000
#ifndef FAKE_NEW_IDS
#define FAKE_NEW_IDS 0
#endif

enum fake_state { FAKE_SCHEDULED, FAKE_RECORDING, FAKE_ENDED, FAKE_FREED };

struct fake_entry {
  char uuid[40];
  char autorec[40];
  char title[80];
  unsigned broadcast;
  enum fake_state state;
  int off;
  int has_file;
  long long start;
  long long stop;
};

struct fake_event {
  unsigned id;
  const char *title;
  long long start;
  long long stop;
};

struct fake_rule {
  char uuid[40];
  char name[80];
  char pattern[160];
  char comment[80];
  int books;
  int off;
};

static struct fake_entry fake_entries[FAKE_LIMIT];
static int fake_entry_count;
static struct fake_event fake_events[FAKE_LIMIT];
static int fake_event_count;
static unsigned fake_replaced_event;
static int fake_new_ids = FAKE_NEW_IDS;
static unsigned fake_last_id = FIRST_NEW_ID;
static long long fake_now;
static struct fake_rule fake_rule;
static int fake_crashes;
static int fake_lost_files;
static int fake_posts;
static int fake_deletes;
static int fake_down_after;
static const char *fake_refused_path;
static const char *fake_ignored_path;
static const char *fake_starts_before;
static int fake_failures;

cJSON *tvh_get_json(const char *path);
int tvh_post_form(const char *path, const char *form);

SHARED void fake_reset(void) {
  memset(fake_entries, 0, sizeof fake_entries);
  memset(&fake_rule, 0, sizeof fake_rule);
  fake_event_count = 0;
  fake_replaced_event = 0;
  fake_now = 0;
  fake_entry_count = fake_crashes = fake_lost_files = fake_posts = fake_deletes = 0;
  fake_down_after = -1;
  fake_refused_path = fake_ignored_path = fake_starts_before = NULL;
}

SHARED struct fake_entry *fake_add(const char *uuid, unsigned broadcast, enum fake_state state) {
  struct fake_entry *entry = &fake_entries[fake_entry_count++];
  memset(entry, 0, sizeof *entry);
  snprintf(entry->uuid, sizeof entry->uuid, "%s", uuid);
  snprintf(entry->title, sizeof entry->title, "Harbour Patrol");
  entry->broadcast = broadcast;
  entry->state = state;
  entry->has_file = state == FAKE_RECORDING;
  return entry;
}

SHARED struct fake_entry *fake_named(const char *form) {
  for (int i = 0; i < fake_entry_count; i++) {
    struct fake_entry *entry = &fake_entries[i];
    if (entry->state != FAKE_FREED && strstr(form, entry->uuid)) return entry;
  }
  return NULL;
}

static void fake_start(struct fake_entry *entry) {
  if (entry->state != FAKE_SCHEDULED) return;
  entry->state = entry->off ? FAKE_ENDED : FAKE_RECORDING;
  entry->has_file = !entry->off;
}

SHARED void fake_reschedule(void) {
  if (!fake_rule.uuid[0] || fake_rule.off || !fake_rule.books) return;
  for (int i = 0; i < fake_entry_count; i++) {
    if (fake_entries[i].state != FAKE_FREED && fake_entries[i].broadcast == (unsigned)fake_rule.books) {
      return;
    }
  }
  struct fake_entry *entry = fake_add("bbbb", (unsigned)fake_rule.books, FAKE_SCHEDULED);
  snprintf(entry->autorec, sizeof entry->autorec, "%s", fake_rule.uuid);
}

static void fake_delete_rule(void) {
  for (int i = 0; i < fake_entry_count; i++) {
    if (strcmp(fake_entries[i].autorec, fake_rule.uuid)) continue;
    if (fake_entries[i].state == FAKE_SCHEDULED) fake_entries[i].state = FAKE_FREED;
    fake_entries[i].autorec[0] = 0;
  }
  memset(&fake_rule, 0, sizeof fake_rule);
}

static int fake_event_is_held(const struct fake_event *event) {
  for (int i = 0; i < fake_entry_count; i++) {
    if (fake_entries[i].state != FAKE_FREED && fake_entries[i].broadcast == event->id) return 1;
  }
  return 0;
}

static int fake_event_is_listed(unsigned id) {
  for (int i = 0; i < fake_event_count; i++) {
    if (fake_events[i].id == id) return 1;
  }
  return 0;
}

static void fake_follow_event(struct fake_entry *entry, unsigned old_id, unsigned new_id) {
  if (entry->state != FAKE_SCHEDULED || entry->broadcast != old_id) return;
  entry->broadcast = new_id;
  if (entry->autorec[0]) snprintf(entry->uuid, sizeof entry->uuid, "ee%u", new_id);
}

static void fake_renumber_events(void) {
  for (int i = 0; i < fake_event_count; i++) {
    const unsigned old_id = fake_events[i].id;
    fake_events[i].id = ++fake_last_id;
    for (int at = 0; at < fake_entry_count; at++) {
      fake_follow_event(&fake_entries[at], old_id, fake_events[i].id);
    }
  }
}

static void fake_note_lost_event(const char *path) {
  const char *loaded = strstr(path, "events/load?eventId=");
  if (!loaded) return;
  const struct fake_event asked = {
    .id = (unsigned)strtoul(loaded + strlen("events/load?eventId="), NULL, 10)};
  if (!fake_event_is_listed(asked.id)) fake_crashes += fake_event_is_held(&asked);
}

static int fake_event_wanted(const struct fake_event *event, const char *path) {
  const int is_replaced = event->id == fake_replaced_event;
  const char *loaded = strstr(path, "events/load?eventId=");
  if (loaded) {
    const int asked = event->id == strtoul(loaded + strlen("events/load?eventId="), NULL, 10);
    if (asked && is_replaced) fake_crashes += fake_event_is_held(event);
    return asked && !is_replaced;
  }
  if (is_replaced || !strstr(path, "events/grid")) return 0;
  return !strstr(path, "mode=now") || (event->start <= fake_now && fake_now < event->stop);
}

cJSON *tvh_get_json(const char *path) {
  if (!fake_down_after) return NULL;
  if (fake_down_after > 0) fake_down_after--;
  if (fake_new_ids && strstr(path, "events/grid")) fake_renumber_events();
  fake_note_lost_event(path);
  cJSON *root = cJSON_CreateObject();
  cJSON *entries = cJSON_AddArrayToObject(root, "entries");
  if (strstr(path, "autorec/grid") && fake_rule.uuid[0]) {
    cJSON *rule = cJSON_CreateObject();
    cJSON_AddStringToObject(rule, "uuid", fake_rule.uuid);
    cJSON_AddStringToObject(rule, "name", fake_rule.name);
    cJSON_AddStringToObject(rule, "title", fake_rule.pattern);
    cJSON_AddStringToObject(rule, "channel", "");
    cJSON_AddStringToObject(rule, "comment", fake_rule.comment);
    cJSON_AddBoolToObject(rule, "enabled", !fake_rule.off);
    cJSON_AddItemToArray(entries, rule);
  }
  for (int i = 0; i < fake_event_count; i++) {
    if (!fake_event_wanted(&fake_events[i], path)) continue;
    cJSON *item = cJSON_CreateObject();
    cJSON_AddNumberToObject(item, "eventId", fake_events[i].id);
    cJSON_AddStringToObject(item, "title", fake_events[i].title);
    cJSON_AddStringToObject(item, "channelUuid", "c1");
    cJSON_AddNumberToObject(item, "start", (double)fake_events[i].start);
    cJSON_AddNumberToObject(item, "stop", (double)fake_events[i].stop);
    cJSON_AddItemToArray(entries, item);
  }
  for (int i = 0; i < fake_entry_count && strstr(path, "dvr/entry/grid"); i++) {
    const struct fake_entry *entry = &fake_entries[i];
    const int is_upcoming = entry->state == FAKE_SCHEDULED || entry->state == FAKE_RECORDING;
    if (entry->state == FAKE_FREED || (!is_upcoming && strstr(path, "grid_upcoming"))) continue;
    cJSON *item = cJSON_CreateObject();
    cJSON_AddStringToObject(item, "uuid", entry->uuid);
    cJSON_AddStringToObject(item, "autorec", entry->autorec);
    cJSON_AddStringToObject(item, "disp_title", entry->title);
    cJSON_AddStringToObject(item, "channel", "c1");
    cJSON_AddNumberToObject(item, "broadcast", entry->broadcast);
    cJSON_AddNumberToObject(item, "start", (double)entry->start);
    cJSON_AddNumberToObject(item, "stop", (double)entry->stop);
    cJSON_AddBoolToObject(item, "enabled", !entry->off);
    cJSON_AddStringToObject(item, "sched_status",
      entry->state == FAKE_RECORDING ? "recording" : is_upcoming ? "scheduled" : "completed");
    cJSON_AddItemToArray(entries, item);
  }
  return root;
}

int tvh_post_form(const char *path, const char *form) {
  fake_posts++;
  struct fake_entry *entry = fake_named(form);
  if (fake_starts_before && !strcmp(path, fake_starts_before) && entry) fake_start(entry);
  if (fake_refused_path && !strcmp(path, fake_refused_path)) return 1;
  if (fake_ignored_path && !strcmp(path, fake_ignored_path)) return 0;
  if (!strcmp(path, "/api/dvr/entry/cancel") || !strcmp(path, "/api/dvr/entry/remove")) {
    fake_crashes++;
    return 1;
  }
  if (!strcmp(path, "/api/idnode/delete")) {
    fake_deletes++;
    if (fake_rule.uuid[0] && strstr(form, fake_rule.uuid)) {
      fake_delete_rule();
      return 0;
    }
    if (!entry) return 1;
    fake_lost_files += entry->has_file;
    entry->has_file = 0;
    entry->state = FAKE_FREED;
    return 0;
  }
  if (!entry) return 1;
  if (!strcmp(path, "/api/idnode/save") && strstr(form, "false")) {
    entry->off = 1;
    if (entry->state == FAKE_RECORDING) entry->state = FAKE_ENDED;
    return 0;
  }
  if (!strcmp(path, "/api/dvr/entry/stop")) {
    if (entry->state == FAKE_RECORDING) entry->state = FAKE_ENDED;
    return 0;
  }
  return 1;
}

SHARED void expect(int condition, const char *what) {
  if (condition) return;
  fprintf(stderr, "failed: %s\n", what);
  fake_failures++;
}

SHARED int fake_finish(const char *name) {
  if (fake_failures) fprintf(stderr, "%s: %d failed\n", name, fake_failures);
  else printf("%s: ok\n", name);
  return fake_failures != 0;
}

#endif
