#include <stdio.h>
#include "recording_rules.h"
#include "ui_internal.h"

static struct ui_recording_rules defaults = {
  RECORDING_RULES_START_EARLY, RECORDING_RULES_FINISH_LATE, RECORDING_RULES_KEEP_ALL,
  RECORDING_CHANNELS_BOTH, 0,
};

void ui_set_recording_rules(const struct ui_recording_rules *rules) {
  defaults = *rules;
}

struct ui_recording_rules *ui_recording_rules_defaults(void) {
  return &defaults;
}

void ui_minutes_text(int minutes, char *out, size_t size) {
  if (minutes <= 0) snprintf(out, size, "On time");
  else snprintf(out, size, "%d %s", minutes, minutes == 1 ? "minute" : "minutes");
}

void ui_keep_text(int keep, char *out, size_t size) {
  if (keep <= 0) snprintf(out, size, "All episodes");
  else snprintf(out, size, "Newest %d", keep);
}

const char *ui_channels_text(int channels) {
  static const char *const names[RECORDING_CHANNELS_COUNT] = {"Both", "HD only", "SD only"};
  return channels > 0 && channels < RECORDING_CHANNELS_COUNT ? names[channels] : names[0];
}
