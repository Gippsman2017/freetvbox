#include "tv_ask_plan.h"

static void want_at(struct tv_ask_plan *plan, int64_t due_ms);
static void allow_questions(struct tv_ask_plan *plan, int count);
static int quick_questions(const struct tv_ask_plan *plan);
static void start_connection(struct tv_ask_plan *plan, int64_t now_ms);

void tv_ask_note_connection(struct tv_ask_plan *plan, int connected, int64_t now_ms) {
  if (plan->connected == connected) return;
  plan->connected = connected;
  if (connected) {
    start_connection(plan, now_ms);
    return;
  }
  plan->wanted = 0;
  plan->questions_left = 0;
  if (!plan->awake) return;
  plan->questions_left = TV_ASK_LOST_QUESTIONS;
  want_at(plan, now_ms);
}

void tv_ask_note_hotplug(struct tv_ask_plan *plan, int connected, int64_t now_ms) {
  tv_ask_note_connection(plan, connected, now_ms);
  if (!connected || now_ms - plan->connected_ms < TV_ASK_HOTPLUG_SETTLE_MS) return;
  start_connection(plan, now_ms);
}

void tv_ask_note_awake(struct tv_ask_plan *plan, int64_t now_ms) {
  plan->awake = 1;
  plan->settling = 0;
  tv_ask_note_event(plan, now_ms);
}

void tv_ask_note_standby(struct tv_ask_plan *plan, int64_t now_ms) {
  plan->awake = 0;
  plan->waited_from_ms = now_ms;
  plan->settling = plan->connected;
  plan->questions_left = plan->wanted + plan->settling;
}

void tv_ask_note_event(struct tv_ask_plan *plan, int64_t now_ms) {
  if (plan->connected) tv_ask_note_tv_sign(plan, now_ms);
}

void tv_ask_note_tv_sign(struct tv_ask_plan *plan, int64_t now_ms) {
  allow_questions(plan, quick_questions(plan));
  want_at(plan, now_ms);
}

void tv_ask_note_tv_message(struct tv_ask_plan *plan, enum ui_cec_reply reply, int64_t now_ms) {
  if (reply == UI_CEC_TV_ON) return;
  const int asked_lately = plan->asked && now_ms - plan->waited_from_ms < TV_ASK_STEP_MS;
  allow_questions(plan, asked_lately ? 1 : TV_ASK_STANDBY_QUESTIONS);
  if (!asked_lately) want_at(plan, now_ms);
}

void tv_ask_note_key(struct tv_ask_plan *plan, int doubted, enum ui_cec_reply reply,
  int64_t now_ms) {
  if (!plan->connected) return;
  const int64_t waited_ms = now_ms - plan->waited_from_ms;
  if (doubted) {
    allow_questions(plan, quick_questions(plan));
    const int too_soon = plan->asked && waited_ms < TV_ASK_KEY_GAP_MS;
    want_at(plan, too_soon ? plan->waited_from_ms + TV_ASK_KEY_GAP_MS : now_ms);
    return;
  }
  const int gave_up = plan->asked && !plan->questions_left && reply == UI_CEC_NO_REPLY;
  if (gave_up && waited_ms >= TV_ASK_STANDBY_TV_ON_MS) want_at(plan, now_ms);
}

void tv_ask_note_tv_on(struct tv_ask_plan *plan) {
  if (plan->connected) allow_questions(plan, quick_questions(plan));
}

int tv_ask_power_due(const struct tv_ask_plan *plan, enum ui_cec_reply reply, int follows,
  int64_t now_ms) {
  if (plan->wanted) return now_ms >= plan->wanted_ms;
  const int64_t waited_ms = now_ms - plan->waited_from_ms;
  if (plan->connected && reply == UI_CEC_TV_ON) {
    const int soon = plan->settling || (plan->awake && follows);
    return waited_ms >= (soon ? TV_ASK_STEP_MS : TV_ASK_STANDBY_TV_ON_MS);
  }
  if (plan->questions_left) return waited_ms >= TV_ASK_STEP_MS;
  if (!plan->connected || !plan->awake) return 0;
  return waited_ms >= TV_ASK_SLOW_MS;
}

int tv_ask_power_attempts(const struct tv_ask_plan *plan) {
  return plan->unacknowledged && !plan->wanted ? 1 : TV_ASK_SEND_ATTEMPTS;
}

void tv_ask_note_power_asked(struct tv_ask_plan *plan, int64_t now_ms) {
  plan->asked = 1;
  if (!plan->wanted) plan->settling = 0;
  plan->wanted = 0;
  plan->waited_from_ms = now_ms;
  if (plan->questions_left) plan->questions_left--;
}

void tv_ask_note_power_sent(struct tv_ask_plan *plan, int acknowledged) {
  plan->unacknowledged = !acknowledged;
}

unsigned tv_ask_names_due(const struct tv_ask_plan *plan, int64_t now_ms) {
  if (!plan->connected || !plan->asked || plan->unacknowledged) return 0;
  if (plan->name_rounds >= TV_ASK_NAME_ROUNDS) return 0;
  if (plan->name_rounds && now_ms - plan->names_asked_ms < TV_ASK_STEP_MS) return 0;
  return (TV_NAME_OSD | TV_NAME_VENDOR) & ~plan->names_answered;
}

void tv_ask_note_names_asked(struct tv_ask_plan *plan, int64_t now_ms) {
  plan->name_rounds++;
  plan->names_asked_ms = now_ms;
}

void tv_ask_note_name_answered(struct tv_ask_plan *plan, unsigned name) {
  plan->names_answered |= name;
}

void tv_ask_names_again(struct tv_ask_plan *plan) {
  plan->name_rounds = 0;
}

static void start_connection(struct tv_ask_plan *plan, int64_t now_ms) {
  plan->connected_ms = now_ms;
  plan->name_rounds = 0;
  plan->names_answered = 0;
  tv_ask_note_event(plan, now_ms);
}

static void want_at(struct tv_ask_plan *plan, int64_t due_ms) {
  if (plan->wanted && plan->wanted_ms <= due_ms) return;
  plan->wanted = 1;
  plan->wanted_ms = due_ms;
}

static void allow_questions(struct tv_ask_plan *plan, int count) {
  if (plan->questions_left < count) plan->questions_left = count;
}

static int quick_questions(const struct tv_ask_plan *plan) {
  return plan->awake ? TV_ASK_AWAKE_QUESTIONS : TV_ASK_STANDBY_QUESTIONS;
}
