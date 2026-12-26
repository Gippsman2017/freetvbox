#ifndef FREETVBOX_RECORDING_PRIORITY_H
#define FREETVBOX_RECORDING_PRIORITY_H

#include "ui.h"

#define PRIORITY_LIMIT (UI_SERIES_LIMIT + 1)

struct priority_rule {
  char uuid[UI_TEXT];
  int fetch_rank;
};

int recording_priority_load(const char *path, char (*order)[UI_TEXT], int limit);
int recording_priority_save(const char *path, const char (*order)[UI_TEXT], int count);
int recording_priority_merge(char (*order)[UI_TEXT], int count, const struct priority_rule *rules,
  int rule_count, int limit);
int recording_priority_move(char (*order)[UI_TEXT], int count, const char *id, int step);
int recording_priority_rank(const char (*order)[UI_TEXT], int count, const char *id);
int recording_priority_fetch_rank(const char *comment);

#endif
