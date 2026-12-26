#ifndef FREETVBOX_UI_START_OVER_RULES_H
#define FREETVBOX_UI_START_OVER_RULES_H

#include <stdint.h>

#define UI_START_OVER_GRACE_SECONDS 60

enum ui_start_over {
  UI_START_OVER_NONE,
  UI_START_OVER_FROM_LIVE,
  UI_START_OVER_FROM_RECORDING,
  UI_START_OVER_NOT_KEPT,
  UI_START_OVER_OTHER_CHANNEL,
};

struct ui_start_over_facts {
  int64_t start;
  int64_t stop;
  int64_t now;
  int playable;
  int channel_watched;
  int64_t kept_since;
  int64_t recording_start;
  int64_t recording_began;
};

enum ui_start_over ui_start_over_choice(const struct ui_start_over_facts *facts);
int ui_start_over_reaches(int64_t kept_since, int64_t start);
int ui_start_over_records(int64_t recording_start, int64_t recording_began, int64_t start);
int ui_start_over_skip_seconds(int64_t start, int64_t now, int behind_seconds);

#endif
