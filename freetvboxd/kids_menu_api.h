#ifndef FREETVBOX_KIDS_MENU_API_H
#define FREETVBOX_KIDS_MENU_API_H

#include <stddef.h>
#include "kids_menu.h"
#include "settings_lock.h"

enum kids_action {
  KIDS_READ,
  KIDS_CHANGE,
  KIDS_OPEN,
  KIDS_LEAVE,
  KIDS_ADD_TIME,
  KIDS_MAKE_WAY,
};

enum kids_answer {
  KIDS_DONE,
  KIDS_SAVE_FAILED,
  KIDS_NOT_READY,
  KIDS_LIST_FULL,
  KIDS_CHANNEL_BLOCKED,
  KIDS_NOT_NOW,
  KIDS_CHECKING_UPDATE,
  KIDS_PIN_NEEDED,
  KIDS_LOCKED,
  KIDS_NO_PIN,
  KIDS_LOCK_FIRST,
  KIDS_LISTS_LOADING,
};

struct kids_patch {
  int has_opens;
  int has_locked;
  int has_buttons;
  int has_stop;
  int has_leave;
  int has_limit_from;
  int has_phone;
  int has_sharing;
  int has_limit;
  int has_bedtime_on;
  int has_weekdays;
  int has_weekends;
  int has_morning;
  int has_channel;
  int has_series;
  int has_game;
  int chosen;
  struct ui_kids_rules values;
  char target[UI_GAME_PATH_TEXT];
};

struct kids_request {
  enum kids_action action;
  int has_pin;
  char pin[SETTINGS_LOCK_DIGITS + 1];
  int pin_right;
  int minutes;
  struct kids_patch patch;
  int pin_needed;
  int available;
  int locked_now;
  struct ui_kids_rules rules;
  struct ui_kids_state state;
};

int kids_request_read(const char *body, enum kids_action action, struct kids_request *request,
  char *problem, size_t size);
void kids_request_wipe(struct kids_request *request);
enum kids_answer kids_patch_apply(const struct kids_patch *patch, int channel_blocked, int pin_set,
  struct ui_kids_rules *rules);
char *kids_menu_json(const struct kids_request *request, int lock_on, int wait_seconds);
const char *kids_answer_text(enum kids_answer answer);

#endif
