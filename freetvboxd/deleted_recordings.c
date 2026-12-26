#include <stdlib.h>
#include <string.h>
#include "deleted_recordings.h"

#define LINE_TEXT (UI_TEXT + DELETED_PATH_TEXT + 64)
#define FIELD_COUNT 5

static struct deleted_recording *add(struct deleted_recordings *list, const char *uuid,
  const char *path);
static void drop(struct deleted_recordings *list, struct deleted_recording *entry);
static void give_back(struct deleted_recordings *list, struct deleted_recording *entry);
static void move_to_end(struct deleted_recordings *list, struct deleted_recording *entry);
static int split_fields(char *line, char *fields[FIELD_COUNT]);

int deleted_recordings_move(struct deleted_recordings *list, const char *uuid, const char *path,
  int64_t now) {
  if (deleted_recordings_find(list, uuid)) return 0;
  struct deleted_recording *entry = add(list, uuid, path);
  if (!entry) return 0;
  entry->stage = DELETED_KEPT;
  entry->restorable = 1;
  entry->deleted_at = now;
  return 1;
}

int deleted_recordings_restore(struct deleted_recordings *list, const char *uuid) {
  struct deleted_recording *entry = deleted_recordings_find(list, uuid);
  if (!entry || entry->stage != DELETED_KEPT) return 0;
  drop(list, entry);
  return 1;
}

int deleted_recordings_purge(struct deleted_recordings *list, const char *uuid, const char *path,
  enum purge_origin origin) {
  struct deleted_recording *entry = deleted_recordings_find(list, uuid);
  if (entry && entry->stage != DELETED_KEPT) return 0;
  if (!entry) entry = add(list, uuid, path);
  if (!entry) return 0;
  entry->stage = DELETED_PURGING;
  entry->origin = origin;
  entry->tries = 0;
  move_to_end(list, entry);
  return 1;
}

const struct deleted_recording *deleted_recordings_next_purge(
  const struct deleted_recordings *list) {
  for (int i = 0; i < list->count; i++) {
    if (list->entries[i].stage == DELETED_PURGING) return &list->entries[i];
  }
  return NULL;
}

void deleted_recordings_note_purge(struct deleted_recordings *list, const char *uuid,
  enum purge_result result) {
  struct deleted_recording *entry = deleted_recordings_find(list, uuid);
  if (!entry || entry->stage != DELETED_PURGING || result == PURGE_NO_ANSWER) return;
  if (result == PURGE_REMOVED) {
    entry->stage = DELETED_REMOVED;
    entry->seen = 1;
    return;
  }
  if (result == PURGE_REFUSED || ++entry->tries >= DELETED_PURGE_TRIES) {
    give_back(list, entry);
    return;
  }
  move_to_end(list, entry);
}

struct deleted_recording *deleted_recordings_find(struct deleted_recordings *list,
  const char *uuid) {
  for (int i = 0; uuid[0] && i < list->count; i++) {
    if (!strcmp(list->entries[i].uuid, uuid)) return &list->entries[i];
  }
  return NULL;
}

int deleted_recordings_date(struct deleted_recordings *list, int64_t now) {
  int dated = 0;
  for (int i = 0; now > 0 && i < list->count; i++) {
    if (!list->entries[i].restorable || list->entries[i].deleted_at > 0) continue;
    list->entries[i].deleted_at = now;
    dated = 1;
  }
  return dated;
}

void deleted_recordings_look_again(struct deleted_recordings *list) {
  for (int i = 0; i < list->count; i++) list->entries[i].seen = 0;
}

void deleted_recordings_forget_removed(struct deleted_recordings *list) {
  int kept = 0;
  for (int i = 0; i < list->count; i++) {
    if (list->entries[i].stage == DELETED_REMOVED && !list->entries[i].seen) continue;
    if (kept != i) list->entries[kept] = list->entries[i];
    kept++;
  }
  list->count = kept;
}

void deleted_recordings_read(struct deleted_recordings *list, FILE *file) {
  char line[LINE_TEXT];
  char *fields[FIELD_COUNT];
  list->count = 0;
  while (fgets(line, sizeof line, file)) {
    if (!split_fields(line, fields)) continue;
    if (deleted_recordings_find(list, fields[0])) continue;
    struct deleted_recording *entry = add(list, fields[0], fields[4]);
    if (!entry) continue;
    entry->deleted_at = strtoll(fields[1], NULL, 10);
    entry->restorable = atoi(fields[2]) != 0;
    entry->stage = !strcmp(fields[3], "kept") ? DELETED_KEPT : DELETED_PURGING;
    entry->origin = !strcmp(fields[3], "purge-by-box") ? PURGE_BY_BOX : PURGE_BY_VIEWER;
  }
}

void deleted_recordings_write(const struct deleted_recordings *list, FILE *file) {
  for (int i = 0; i < list->count; i++) {
    const struct deleted_recording *entry = &list->entries[i];
    const char *stage = entry->stage == DELETED_KEPT ? "kept"
      : entry->origin == PURGE_BY_BOX ? "purge-by-box" : "purge";
    fprintf(file, "%s\t%lld\t%d\t%s\t%s\n", entry->uuid, (long long)entry->deleted_at,
      entry->restorable, stage, entry->path);
  }
}

void deleted_recordings_write_paths(const struct deleted_recordings *list, FILE *file) {
  for (int i = 0; i < list->count; i++) {
    if (list->entries[i].path[0]) fprintf(file, "%s\n", list->entries[i].path);
  }
}

static struct deleted_recording *add(struct deleted_recordings *list, const char *uuid,
  const char *path) {
  if (!uuid[0] || strlen(uuid) >= UI_TEXT || strlen(path) >= DELETED_PATH_TEXT) return NULL;
  if (list->count == DELETED_LIMIT) return NULL;
  struct deleted_recording *entry = &list->entries[list->count++];
  memset(entry, 0, sizeof *entry);
  snprintf(entry->uuid, sizeof entry->uuid, "%s", uuid);
  snprintf(entry->path, sizeof entry->path, "%s", path);
  return entry;
}

static void drop(struct deleted_recordings *list, struct deleted_recording *entry) {
  const int at = (int)(entry - list->entries);
  memmove(entry, entry + 1, sizeof *entry * (size_t)(list->count - at - 1));
  list->count--;
}

static void give_back(struct deleted_recordings *list, struct deleted_recording *entry) {
  if (entry->restorable) entry->stage = DELETED_KEPT;
  else drop(list, entry);
}

static void move_to_end(struct deleted_recordings *list, struct deleted_recording *entry) {
  const struct deleted_recording moved = *entry;
  drop(list, entry);
  list->entries[list->count++] = moved;
}

static int split_fields(char *line, char *fields[FIELD_COUNT]) {
  line[strcspn(line, "\r\n")] = 0;
  for (int i = 0; i < FIELD_COUNT; i++) {
    fields[i] = line;
    char *tab = i < FIELD_COUNT - 1 ? strchr(line, '\t') : NULL;
    if (i < FIELD_COUNT - 1 && !tab) return 0;
    if (tab) *tab = 0;
    line = tab ? tab + 1 : line;
  }
  return fields[0][0] != 0;
}
