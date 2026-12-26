#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <unistd.h>
#include "reminders.h"

#define LINE_SIZE 512
#define FIELD_COUNT 7

static const char *reminders_path;
static struct ui_reminder reminders[UI_REMINDER_LIMIT];
static int reminder_count;
static unsigned generation;

static int parse_line(char *line, struct ui_reminder *out);
static int split_fields(char *line, char **fields);
static int parse_number(const char *text, int64_t *out);
static int find(const struct ui_reminder *reminder);
static int expired(const struct ui_reminder *reminder, int64_t now);
static int earliest_started(int64_t now);
static void remove_at(int index);
static void sort_by_start(void);
static int compare_start(const void *a, const void *b);
static void copy_clean(char *out, size_t size, const char *text);
static int changed(void);
static int save(void);

void reminders_load(const char *path) {
  reminders_path = path;
  reminder_count = 0;
  generation++;
  FILE *file = fopen(path, "r");
  if (!file) return;
  char line[LINE_SIZE];
  while (reminder_count < UI_REMINDER_LIMIT && fgets(line, sizeof line, file)) {
    if (parse_line(line, &reminders[reminder_count])) reminder_count++;
  }
  fclose(file);
  sort_by_start();
}

int reminders_add(const struct ui_reminder *reminder) {
  if (find(reminder) >= 0) return 0;
  if (reminder_count == UI_REMINDER_LIMIT) return 1;
  struct ui_reminder *entry = &reminders[reminder_count++];
  *entry = *reminder;
  copy_clean(entry->channel_uuid, sizeof entry->channel_uuid, reminder->channel_uuid);
  copy_clean(entry->channel, sizeof entry->channel, reminder->channel);
  copy_clean(entry->title, sizeof entry->title, reminder->title);
  sort_by_start();
  return changed();
}

int reminders_cancel(const struct ui_reminder *reminder) {
  const int index = find(reminder);
  if (index < 0) return 0;
  remove_at(index);
  return changed();
}

int reminders_count(void) {
  return reminder_count;
}

int reminders_copy(struct ui_reminder *out, int limit) {
  const int count = reminder_count < limit ? reminder_count : limit;
  memcpy(out, reminders, sizeof reminders[0] * (size_t)count);
  return count;
}

unsigned reminders_generation(void) {
  return generation;
}

int reminders_take_due(int64_t now, int can_show, struct ui_reminder *out) {
  const int before = reminder_count;
  for (int i = reminder_count - 1; i >= 0; i--) if (expired(&reminders[i], now)) remove_at(i);
  const int due = can_show ? earliest_started(now) : -1;
  if (due >= 0) {
    *out = reminders[due];
    remove_at(due);
  }
  if (reminder_count != before) changed();
  return due >= 0;
}

int reminders_same(const struct ui_reminder *a, const struct ui_reminder *b) {
  if (a->start != b->start || strcmp(a->title, b->title)) return 0;
  if (a->channel_uuid[0] && b->channel_uuid[0]) return !strcmp(a->channel_uuid, b->channel_uuid);
  return a->channel_number == b->channel_number;
}

static int parse_line(char *line, struct ui_reminder *out) {
  line[strcspn(line, "\r\n")] = 0;
  char *fields[FIELD_COUNT];
  if (split_fields(line, fields)) return 0;
  int64_t start;
  int64_t stop;
  int64_t number;
  int64_t event_id;
  const int numbers_read = parse_number(fields[0], &start) && parse_number(fields[1], &stop) &&
    parse_number(fields[2], &number) && parse_number(fields[3], &event_id);
  if (!numbers_read || stop <= start || !fields[6][0]) return 0;
  if (strlen(fields[4]) >= sizeof out->channel_uuid) return 0;
  memset(out, 0, sizeof *out);
  out->start = start;
  out->stop = stop;
  out->channel_number = (int)number;
  out->event_id = (uint32_t)event_id;
  copy_clean(out->channel_uuid, sizeof out->channel_uuid, fields[4]);
  copy_clean(out->channel, sizeof out->channel, fields[5]);
  copy_clean(out->title, sizeof out->title, fields[6]);
  return 1;
}

static int split_fields(char *line, char **fields) {
  fields[0] = line;
  for (int i = 1; i < FIELD_COUNT; i++) {
    char *tab = strchr(fields[i - 1], '\t');
    if (!tab) return 1;
    *tab = 0;
    fields[i] = tab + 1;
  }
  return strchr(fields[FIELD_COUNT - 1], '\t') != NULL;
}

static int parse_number(const char *text, int64_t *out) {
  char *end;
  const long long parsed = strtoll(text, &end, 10);
  if (end == text || *end || parsed < 0) return 0;
  *out = parsed;
  return 1;
}

static int find(const struct ui_reminder *reminder) {
  for (int i = 0; i < reminder_count; i++) if (reminders_same(&reminders[i], reminder)) return i;
  return -1;
}

static int expired(const struct ui_reminder *reminder, int64_t now) {
  return now >= reminder->stop || now >= reminder->start + REMINDER_GRACE_SECONDS;
}

static int earliest_started(int64_t now) {
  for (int i = 0; i < reminder_count; i++) if (reminders[i].start <= now) return i;
  return -1;
}

static void remove_at(int index) {
  memmove(&reminders[index], &reminders[index + 1],
    sizeof reminders[0] * (size_t)(reminder_count - index - 1));
  reminder_count--;
}

static void sort_by_start(void) {
  qsort(reminders, (size_t)reminder_count, sizeof reminders[0], compare_start);
}

static int compare_start(const void *a, const void *b) {
  const int64_t left = ((const struct ui_reminder *)a)->start;
  const int64_t right = ((const struct ui_reminder *)b)->start;
  return left < right ? -1 : left > right;
}

static void copy_clean(char *out, size_t size, const char *text) {
  if (out != text) snprintf(out, size, "%s", text);
  for (char *at = out; *at; at++) if (*at == '\t' || *at == '\n' || *at == '\r') *at = ' ';
}

static int changed(void) {
  generation++;
  return save();
}

static int save(void) {
  if (!reminders_path) return 0;
  char temporary[256];
  snprintf(temporary, sizeof temporary, "%s.new", reminders_path);
  FILE *file = fopen(temporary, "w");
  if (!file) return 2;
  int printed = 1;
  for (int i = 0; i < reminder_count; i++) {
    const struct ui_reminder *entry = &reminders[i];
    printed &= fprintf(file, "%lld\t%lld\t%d\t%u\t%s\t%s\t%s\n", (long long)entry->start,
      (long long)entry->stop, entry->channel_number, (unsigned)entry->event_id,
      entry->channel_uuid, entry->channel, entry->title) > 0;
  }
  const int flushed = !fflush(file) && !fsync(fileno(file));
  const int closed = !fclose(file);
  if (printed && flushed && closed && !rename(temporary, reminders_path)) return 0;
  unlink(temporary);
  return 2;
}
