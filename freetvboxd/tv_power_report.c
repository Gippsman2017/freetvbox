#include "tv_power_report.h"

#define CEC_POWER_ON 0
#define CEC_POWER_STANDBY 1
#define CEC_POWER_TURNING_ON 2
#define CEC_POWER_TURNING_OFF 3

static enum ui_cec_reply reply_of_status(int status);

void tv_power_report_ask(struct tv_power_report *report, int64_t now_ms) {
  report->previous_ask_answered = report->replied_ms && report->replied_ms >= report->asked_ms;
  report->asked_ms = now_ms;
}

void tv_power_report_hear(struct tv_power_report *report, int status, int64_t now_ms) {
  report->status = status;
  report->replied_ms = now_ms;
}

int tv_power_report_doubt_standby(struct tv_power_report *report, int64_t now_ms) {
  const int standby_trusted = report->status == CEC_POWER_STANDBY &&
    report->replied_ms > report->standby_doubted_ms;
  if (!standby_trusted) return 0;
  report->standby_doubted_ms = now_ms;
  return 1;
}

enum ui_cec_reply tv_power_report_reply(const struct tv_power_report *report, int64_t now_ms) {
  if (!report->asked_ms) return UI_CEC_NOT_CHECKED;
  const int trusted = report->replied_ms > report->standby_doubted_ms;
  const int answered = trusted && report->replied_ms >= report->asked_ms;
  if (answered) return reply_of_status(report->status);
  if (now_ms - report->asked_ms >= TV_POWER_REPLY_WAIT_MS) return UI_CEC_NO_REPLY;
  if (!trusted) return UI_CEC_NOT_CHECKED;
  return report->previous_ask_answered ? reply_of_status(report->status) : UI_CEC_NO_REPLY;
}

static enum ui_cec_reply reply_of_status(int status) {
  if (status == CEC_POWER_ON) return UI_CEC_TV_ON;
  if (status == CEC_POWER_STANDBY) return UI_CEC_TV_STANDBY;
  if (status == CEC_POWER_TURNING_ON) return UI_CEC_TV_TURNING_ON;
  if (status == CEC_POWER_TURNING_OFF) return UI_CEC_TV_TURNING_OFF;
  return UI_CEC_NO_REPLY;
}
