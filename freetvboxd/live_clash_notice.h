#ifndef FREETVBOX_LIVE_CLASH_NOTICE_H
#define FREETVBOX_LIVE_CLASH_NOTICE_H

#include "schedule.h"
#include "ui.h"

void live_clash_notice_describe(const struct schedule_live_clash *clash, int clock_24_hour,
  struct ui_notice *notice);

#endif
