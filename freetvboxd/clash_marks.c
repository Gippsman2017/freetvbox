#include <stdio.h>
#include <string.h>
#include <unistd.h>
#include "clash_marks.h"

#define LINE_SIZE 128

static const char *const kind_words[CLASH_MARK_KINDS] = {"skip", "keep", "channel", "repeat"};

static int find(const struct clash_marks *marks, enum clash_mark kind, const char *uuid);
static int kind_of(const char *word);

void clash_marks_load(const char *path, struct clash_marks *marks) {
  memset(marks, 0, sizeof *marks);
  FILE *file = fopen(path, "r");
  if (!file) return;
  char line[LINE_SIZE];
  while (fgets(line, sizeof line, file)) {
    char word[8];
    char uuid[UI_TEXT];
    if (sscanf(line, "%7s %63s", word, uuid) != 2) continue;
    const int kind = kind_of(word);
    if (kind >= 0) clash_marks_set(marks, (enum clash_mark)kind, uuid, 1);
  }
  fclose(file);
}

int clash_marks_save(const char *path, const struct clash_marks *marks) {
  char temporary[256];
  snprintf(temporary, sizeof temporary, "%s.new", path);
  FILE *file = fopen(temporary, "w");
  if (!file) return 1;
  int printed = 1;
  for (int kind = 0; kind < CLASH_MARK_KINDS; kind++) {
    for (int i = 0; i < marks->counts[kind]; i++) {
      printed &= fprintf(file, "%s %s\n", kind_words[kind], marks->uuids[kind][i]) > 0;
    }
  }
  const int flushed = !fflush(file) && !fsync(fileno(file));
  const int closed = !fclose(file);
  if (printed && flushed && closed && !rename(temporary, path)) return 0;
  unlink(temporary);
  return 2;
}

int clash_marks_has(const struct clash_marks *marks, enum clash_mark kind, const char *uuid) {
  return find(marks, kind, uuid) >= 0;
}

int clash_marks_set(struct clash_marks *marks, enum clash_mark kind, const char *uuid, int on) {
  const int at = find(marks, kind, uuid);
  if (on == (at >= 0) || !uuid[0]) return 0;
  int *count = &marks->counts[kind];
  if (on) {
    if (*count == CLASH_MARK_LIMIT) return 0;
    snprintf(marks->uuids[kind][(*count)++], UI_TEXT, "%s", uuid);
    return 1;
  }
  memmove(marks->uuids[kind][at], marks->uuids[kind][at + 1], (size_t)(*count - at - 1) * UI_TEXT);
  (*count)--;
  return 1;
}

static int find(const struct clash_marks *marks, enum clash_mark kind, const char *uuid) {
  for (int i = 0; i < marks->counts[kind]; i++) if (!strcmp(marks->uuids[kind][i], uuid)) return i;
  return -1;
}

static int kind_of(const char *word) {
  for (int i = 0; i < CLASH_MARK_KINDS; i++) if (!strcmp(word, kind_words[i])) return i;
  return -1;
}
