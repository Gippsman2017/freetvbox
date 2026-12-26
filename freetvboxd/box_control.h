#ifndef FREETVBOX_BOX_CONTROL_H
#define FREETVBOX_BOX_CONTROL_H

#include "favourites.h"
#include "ui.h"

enum box_control_answer {
  BOX_CONTROL_OK,
  BOX_CONTROL_NOT_FOUND,
  BOX_CONTROL_STANDING_BY,
  BOX_CONTROL_RECORDING,
  BOX_CONTROL_FULL,
  BOX_CONTROL_FAILED,
  BOX_CONTROL_INSTALLING,
  BOX_CONTROL_KIDS_MENU,
  BOX_CONTROL_RECORDING_SOON,
  BOX_CONTROL_SCANNING,
};

enum box_control_action {
  BOX_CONTROL_READ,
  BOX_CONTROL_SET,
  BOX_CONTROL_CLEAR,
};

#define RESTART_DUE_SECONDS (5 * 60)

struct restart_facts {
  int recordings_now;
  int recording_due;
  int scanning;
};

struct sleep_request {
  enum box_control_action action;
  int minutes;
};

struct sleep_state {
  int minutes;
  int minutes_left;
};

struct reminder_request {
  enum box_control_action action;
  struct ui_reminder reminder;
  struct ui_reminder *list;
  int count;
};

struct favourite_channel {
  int number;
  char name[UI_TEXT];
  char uuid[UI_CHANNEL_UUID_SIZE];
  int radio;
};

struct favourite_pick {
  int number;
  char uuid[UI_CHANNEL_UUID_SIZE];
};

struct favourites_request {
  enum box_control_action action;
  struct favourite_pick picks[FAVOURITES_LIMIT];
  int count;
  struct favourite_channel *list;
  int listed;
};

enum watch_kind {
  WATCH_CHANNEL,
  WATCH_RECORDING,
};

struct watch_request {
  enum watch_kind kind;
  int number;
  char uuid[UI_CHANNEL_UUID_SIZE];
  int tv_wanted;
};

enum box_control_answer box_control_restart(const struct restart_facts *facts);
const char *box_control_restart_refusal(enum box_control_answer answer);
int box_control_read_sleep(const char *body, int *minutes);
char *box_control_sleep_json(const struct sleep_state *state);
int box_control_read_reminder(const char *body, struct ui_reminder *out);
char *box_control_reminders_json(const struct ui_reminder *list, int count);
int box_control_read_favourites(const char *body, struct favourite_pick *picks, int limit);
char *box_control_favourites_json(const struct favourite_channel *list, int count);
int box_control_read_watch(const char *body, struct watch_request *out);

#endif
