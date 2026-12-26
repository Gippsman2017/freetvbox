#include "ui_start_over_rules.h"

enum ui_start_over ui_start_over_choice(const struct ui_start_over_facts *facts) {
  const int on_now = facts->start <= facts->now && facts->now < facts->stop;
  if (!on_now || !facts->playable) return UI_START_OVER_NONE;
  if (facts->channel_watched && ui_start_over_reaches(facts->kept_since, facts->start)) {
    return UI_START_OVER_FROM_LIVE;
  }
  if (ui_start_over_records(facts->recording_start, facts->recording_began, facts->start)) {
    return UI_START_OVER_FROM_RECORDING;
  }
  return facts->channel_watched ? UI_START_OVER_NOT_KEPT : UI_START_OVER_OTHER_CHANNEL;
}

int ui_start_over_reaches(int64_t kept_since, int64_t start) {
  return kept_since > 0 && kept_since <= start + UI_START_OVER_GRACE_SECONDS;
}

int ui_start_over_records(int64_t recording_start, int64_t recording_began, int64_t start) {
  const int64_t apart = recording_start > start ? recording_start - start : start - recording_start;
  return apart <= UI_START_OVER_GRACE_SECONDS && ui_start_over_reaches(recording_began, start);
}

int ui_start_over_skip_seconds(int64_t start, int64_t now, int behind_seconds) {
  return (int)(start - (now - behind_seconds));
}
