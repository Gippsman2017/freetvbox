#ifndef FREETVBOX_TV_POWER_REPORT_H
#define FREETVBOX_TV_POWER_REPORT_H

#include <stdint.h>
#include "ui.h"

#define TV_POWER_REPLY_WAIT_MS 5000

struct tv_power_report {
  int64_t asked_ms;
  int64_t replied_ms;
  int64_t standby_doubted_ms;
  int status;
  int previous_ask_answered;
};

void tv_power_report_ask(struct tv_power_report *report, int64_t now_ms);
void tv_power_report_hear(struct tv_power_report *report, int status, int64_t now_ms);
int tv_power_report_doubt_standby(struct tv_power_report *report, int64_t now_ms);
enum ui_cec_reply tv_power_report_reply(const struct tv_power_report *report, int64_t now_ms);

#endif
