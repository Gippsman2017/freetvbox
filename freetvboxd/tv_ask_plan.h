#ifndef FREETVBOX_TV_ASK_PLAN_H
#define FREETVBOX_TV_ASK_PLAN_H

#include <stdint.h>
#include "ui.h"

#define TV_ASK_STEP_MS 60000
#define TV_ASK_KEY_GAP_MS 10000
#define TV_ASK_STANDBY_TV_ON_MS 300000
#define TV_ASK_SLOW_MS 900000
#define TV_ASK_AWAKE_QUESTIONS 5
#define TV_ASK_STANDBY_QUESTIONS 2
#define TV_ASK_LOST_QUESTIONS 3
#define TV_ASK_NAME_ROUNDS 3
#define TV_ASK_SEND_ATTEMPTS 5
#define TV_ASK_HOTPLUG_SETTLE_MS 5000

#define TV_NAME_OSD 1u
#define TV_NAME_VENDOR 2u

struct tv_ask_plan {
  int connected;
  int awake;
  int asked;
  int questions_left;
  int wanted;
  int settling;
  int unacknowledged;
  int name_rounds;
  unsigned names_answered;
  int64_t wanted_ms;
  int64_t waited_from_ms;
  int64_t connected_ms;
  int64_t names_asked_ms;
};

void tv_ask_note_connection(struct tv_ask_plan *plan, int connected, int64_t now_ms);
void tv_ask_note_hotplug(struct tv_ask_plan *plan, int connected, int64_t now_ms);
void tv_ask_note_awake(struct tv_ask_plan *plan, int64_t now_ms);
void tv_ask_note_standby(struct tv_ask_plan *plan, int64_t now_ms);
void tv_ask_note_event(struct tv_ask_plan *plan, int64_t now_ms);
void tv_ask_note_tv_sign(struct tv_ask_plan *plan, int64_t now_ms);
void tv_ask_note_tv_message(struct tv_ask_plan *plan, enum ui_cec_reply reply, int64_t now_ms);
void tv_ask_note_key(struct tv_ask_plan *plan, int doubted, enum ui_cec_reply reply,
  int64_t now_ms);
void tv_ask_note_tv_on(struct tv_ask_plan *plan);
int tv_ask_power_due(const struct tv_ask_plan *plan, enum ui_cec_reply reply, int follows,
  int64_t now_ms);
int tv_ask_power_attempts(const struct tv_ask_plan *plan);
void tv_ask_note_power_asked(struct tv_ask_plan *plan, int64_t now_ms);
void tv_ask_note_power_sent(struct tv_ask_plan *plan, int acknowledged);
unsigned tv_ask_names_due(const struct tv_ask_plan *plan, int64_t now_ms);
void tv_ask_note_names_asked(struct tv_ask_plan *plan, int64_t now_ms);
void tv_ask_note_name_answered(struct tv_ask_plan *plan, unsigned name);
void tv_ask_names_again(struct tv_ask_plan *plan);

#endif
