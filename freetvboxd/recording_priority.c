#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <unistd.h>
#include "recording_priority.h"

#define LINE_SIZE 128
#define RANK_MARK " rank "

struct ranked_rule {
  const struct priority_rule *rule;
  int arrival;
};

static int known(const char (*order)[UI_TEXT], int count, const char *id);
static int is_rule(const struct priority_rule *rules, int rule_count, const char *id);
static int keep_known(char (*order)[UI_TEXT], int count, const struct priority_rule *rules,
  int rule_count);
static int put_one_offs_first_if_missing(char (*order)[UI_TEXT], int count, int limit);
static int append_new_rules(char (*order)[UI_TEXT], int count, const struct priority_rule *rules,
  int rule_count, int limit);
static int compare_new_rules(const void *a, const void *b);
static void trim_line(char *line);

int recording_priority_load(const char *path, char (*order)[UI_TEXT], int limit) {
  FILE *file = fopen(path, "r");
  if (!file) return 0;
  char line[LINE_SIZE];
  int count = 0;
  while (count < limit && fgets(line, sizeof line, file)) {
    trim_line(line);
    if (!line[0] || strlen(line) >= UI_TEXT || known((const char (*)[UI_TEXT])order, count, line)) {
      continue;
    }
    snprintf(order[count++], UI_TEXT, "%s", line);
  }
  fclose(file);
  return count;
}

int recording_priority_save(const char *path, const char (*order)[UI_TEXT], int count) {
  char temporary[256];
  snprintf(temporary, sizeof temporary, "%s.new", path);
  FILE *file = fopen(temporary, "w");
  if (!file) return 1;
  int printed = 1;
  for (int i = 0; i < count; i++) printed &= fprintf(file, "%s\n", order[i]) > 0;
  const int flushed = !fflush(file) && !fsync(fileno(file));
  const int closed = !fclose(file);
  if (printed && flushed && closed && !rename(temporary, path)) return 0;
  unlink(temporary);
  return 2;
}

int recording_priority_merge(char (*order)[UI_TEXT], int count, const struct priority_rule *rules,
  int rule_count, int limit) {
  count = keep_known(order, count, rules, rule_count);
  count = put_one_offs_first_if_missing(order, count, limit);
  return append_new_rules(order, count, rules, rule_count, limit);
}

int recording_priority_move(char (*order)[UI_TEXT], int count, const char *id, int step) {
  const int from = recording_priority_rank((const char (*)[UI_TEXT])order, count, id);
  if (from < 0) return -1;
  int to = from + step;
  if (to < 0) to = 0;
  if (to >= count) to = count - 1;
  char held[UI_TEXT];
  memcpy(held, order[from], UI_TEXT);
  if (to < from) memmove(order[to + 1], order[to], (size_t)(from - to) * UI_TEXT);
  else memmove(order[from], order[from + 1], (size_t)(to - from) * UI_TEXT);
  memcpy(order[to], held, UI_TEXT);
  return to;
}

int recording_priority_rank(const char (*order)[UI_TEXT], int count, const char *id) {
  for (int i = 0; i < count; i++) if (!strcmp(order[i], id)) return i;
  return -1;
}

int recording_priority_fetch_rank(const char *comment) {
  const char *mark = comment ? strstr(comment, RANK_MARK) : NULL;
  if (!mark) return 0;
  const int rank = atoi(mark + strlen(RANK_MARK));
  return rank > 0 ? rank : 0;
}

static int known(const char (*order)[UI_TEXT], int count, const char *id) {
  return recording_priority_rank(order, count, id) >= 0;
}

static int is_rule(const struct priority_rule *rules, int rule_count, const char *id) {
  for (int i = 0; i < rule_count; i++) if (!strcmp(rules[i].uuid, id)) return 1;
  return 0;
}

static int keep_known(char (*order)[UI_TEXT], int count, const struct priority_rule *rules,
  int rule_count) {
  int kept = 0;
  for (int i = 0; i < count; i++) {
    const int one_offs = !strcmp(order[i], UI_PRIORITY_ONE_OFFS);
    if (!one_offs && !is_rule(rules, rule_count, order[i])) continue;
    if (known((const char (*)[UI_TEXT])order, kept, order[i])) continue;
    if (kept != i) memcpy(order[kept], order[i], UI_TEXT);
    kept++;
  }
  return kept;
}

static int put_one_offs_first_if_missing(char (*order)[UI_TEXT], int count, int limit) {
  if (known((const char (*)[UI_TEXT])order, count, UI_PRIORITY_ONE_OFFS) || limit < 1) return count;
  if (count == limit) count--;
  memmove(order[1], order[0], (size_t)count * UI_TEXT);
  snprintf(order[0], UI_TEXT, "%s", UI_PRIORITY_ONE_OFFS);
  return count + 1;
}

static int append_new_rules(char (*order)[UI_TEXT], int count, const struct priority_rule *rules,
  int rule_count, int limit) {
  struct ranked_rule *fresh = calloc((size_t)(rule_count ? rule_count : 1), sizeof *fresh);
  if (!fresh) return count;
  int fresh_count = 0;
  for (int i = 0; i < rule_count; i++) {
    if (known((const char (*)[UI_TEXT])order, count, rules[i].uuid)) continue;
    fresh[fresh_count++] = (struct ranked_rule){&rules[i], i};
  }
  qsort(fresh, (size_t)fresh_count, sizeof fresh[0], compare_new_rules);
  for (int i = 0; i < fresh_count && count < limit; i++) {
    if (known((const char (*)[UI_TEXT])order, count, fresh[i].rule->uuid)) continue;
    snprintf(order[count++], UI_TEXT, "%s", fresh[i].rule->uuid);
  }
  free(fresh);
  return count;
}

static int compare_new_rules(const void *a, const void *b) {
  const struct ranked_rule *left = a;
  const struct ranked_rule *right = b;
  const int left_rank = left->rule->fetch_rank;
  const int right_rank = right->rule->fetch_rank;
  if (!left_rank != !right_rank) return left_rank ? -1 : 1;
  if (left_rank != right_rank) return left_rank - right_rank;
  return left->arrival - right->arrival;
}

static void trim_line(char *line) {
  size_t length = strlen(line);
  while (length && (line[length - 1] == '\n' || line[length - 1] == '\r' ||
    line[length - 1] == ' ')) {
    line[--length] = 0;
  }
}
