#include <stdio.h>
#include "clock_text.h"
#include "live_clash_notice.h"

void live_clash_notice_describe(const struct schedule_live_clash *clash, int clock_24_hour,
  struct ui_notice *notice) {
  char start[16];
  clock_text(clash->start, clock_24_hour, start, sizeof start);
  *notice = (struct ui_notice){.kind = UI_NOTICE_RECORDING};
  snprintf(notice->title, sizeof notice->title, "Recording starts at %s", start);
  snprintf(notice->detail, sizeof notice->detail,
    "All tuners are in use then. Change channel to record %s on %s and watch it, or keep "
    "watching and skip the recording.", clash->title, clash->channel);
  snprintf(notice->accept, sizeof notice->accept, "Change channel");
  snprintf(notice->dismiss, sizeof notice->dismiss, "Keep watching");
}
