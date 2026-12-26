#ifndef FREETVBOX_KEEP_NEWEST_H
#define FREETVBOX_KEEP_NEWEST_H

#include <stdint.h>
#include "ui.h"

#define KEEP_NEWEST_SERIES_LIMIT UI_SERIES_LIMIT

struct keep_episode {
  char uuid[UI_TEXT];
  char series[UI_TEXT];
  int64_t start;
  int recording_now;
  int partly_watched;
  int playing;
  int protected;
};

struct keep_newest_seen {
  char series[KEEP_NEWEST_SERIES_LIMIT][UI_TEXT];
  int64_t newest[KEEP_NEWEST_SERIES_LIMIT];
  int count;
};

int keep_newest_choose(const struct keep_episode *episodes, int count, const char *series,
  int keep, char (*out)[UI_TEXT], int limit);
int keep_newest_due(struct keep_newest_seen *seen, const struct keep_episode *episodes, int count,
  const char *series);

struct keep_newest_inputs {
  const struct ui_recording *recordings;
  int recording_count;
  const struct ui_series_rule *series;
  int series_count;
  int default_keep;
  const char *playing_uuid;
};

int keep_newest_plan(struct keep_newest_seen *seen, const struct keep_newest_inputs *inputs,
  char (*out)[UI_TEXT], int limit);

#endif
