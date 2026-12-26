#ifndef FREETVBOX_RECORDING_CLASH_H
#define FREETVBOX_RECORDING_CLASH_H

#include <stdint.h>
#include "ui.h"

#define CLASH_ENTRY_LIMIT UI_SCHEDULE_LIMIT

struct clash_entry {
  char uuid[UI_TEXT];
  char mux[UI_TEXT];
  char network[UI_TEXT];
  char title[UI_LONG_TEXT];
  int64_t start;
  int64_t stop;
  int rank;
  int recording_now;
  int kept;
  int skipped;
  int clash;
};

#define CLASH_ADDED_SKIPS 8

struct clash_addition {
  int networks;
  int skipped_count;
  int skipped[CLASH_ADDED_SKIPS];
};

int recording_clash_check(struct clash_entry *entries, int count, int tuners,
  struct ui_clash *clashes, int clash_limit);
int recording_clash_add(struct clash_entry *entries, int count, int tuners,
  struct clash_addition *addition);
int recording_clash_networks_at(const struct clash_entry *entries, int count, int64_t moment);
int recording_clash_first_live(const struct clash_entry *entries, int count, int64_t now,
  int lead_seconds, int tuners_for_recordings);

#endif
