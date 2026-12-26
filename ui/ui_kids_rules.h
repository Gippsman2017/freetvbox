#ifndef FREETVBOX_UI_KIDS_RULES_H
#define FREETVBOX_UI_KIDS_RULES_H

#include <stdint.h>
#include "ui.h"
#include "ui_parental_rules.h"

#define UI_KIDS_CHANNEL_LIMIT 40
#define UI_KIDS_SERIES_LIMIT 60
#define UI_KIDS_GAME_LIMIT 70
#define UI_KIDS_BUILT_IN_GAMES 6
#define UI_KIDS_TIME_STEP 15
#define UI_KIDS_BEDTIME_EARLIEST (16 * 60)
#define UI_KIDS_BEDTIME_LATEST (23 * 60 + 45)
#define UI_KIDS_MORNING_EARLIEST (4 * 60)
#define UI_KIDS_MORNING_LATEST (11 * 60 + 45)
#define UI_KIDS_FINISH_SECONDS (15 * 60)
#define UI_KIDS_SUNSET_SECONDS (30 * 60)
#define UI_KIDS_FIRST_WARNING_SECONDS (10 * 60)
#define UI_KIDS_LAST_WARNING_SECONDS 60
#define UI_KIDS_STANDBY_SECONDS (5 * 60)
#define UI_KIDS_GUIDE_GAP_SECONDS 120
#define UI_KIDS_SEQUENCE_MS 3000
#define UI_KIDS_SEQUENCE_LIMIT 8
#define UI_KIDS_RETURN_MS 1000
#define UI_KIDS_HELD_GAP_MS 250

#define UI_KIDS_FIRST_OPENS UI_KIDS_FROM_MENU
#define UI_KIDS_FIRST_STOP UI_KIDS_STOP_AT_TIME
#define UI_KIDS_FIRST_LEAVE UI_KIDS_LEAVE_WITH_PIN
#define UI_KIDS_FIRST_LIMIT_FROM UI_KIDS_LIMIT_OWN
#define UI_KIDS_FIRST_PHONE UI_KIDS_PHONE_LIMITS
#define UI_KIDS_FIRST_SHARING UI_KIDS_SHARING_PAUSED
#define UI_KIDS_FIRST_BUTTONS UI_KIDS_MENU_TEXT

enum ui_kids_opens { UI_KIDS_OFF, UI_KIDS_FROM_MENU, UI_KIDS_AT_POWER_ON, UI_KIDS_OPENS_COUNT };
enum ui_kids_stop { UI_KIDS_STOP_AT_TIME, UI_KIDS_FINISH_PROGRAMME, UI_KIDS_STOP_COUNT };
enum ui_kids_leave { UI_KIDS_LEAVE_WITH_PIN, UI_KIDS_LEAVE_IN_SET_HOURS, UI_KIDS_LEAVE_COUNT };
enum ui_kids_limit_from { UI_KIDS_LIMIT_OWN, UI_KIDS_LIMIT_SHARED, UI_KIDS_LIMIT_FROM_COUNT };
enum ui_kids_phone { UI_KIDS_PHONE_LIMITS, UI_KIDS_PHONE_CHOSEN, UI_KIDS_PHONE_COUNT };
enum ui_kids_sharing { UI_KIDS_SHARING_PAUSED, UI_KIDS_SHARING_LEFT, UI_KIDS_SHARING_COUNT };

enum ui_kids_sequence {
  UI_KIDS_MENU_THREE_TIMES,
  UI_KIDS_MENU_TEXT,
  UI_KIDS_MENU_TEXT_INFO,
  UI_KIDS_ARROWS,
  UI_KIDS_SEQUENCE_COUNT,
};

enum ui_kids_phase { UI_KIDS_FULL_MENU, UI_KIDS_OPEN, UI_KIDS_BEDTIME, UI_KIDS_NO_CLOCK };
enum ui_kids_warning { UI_KIDS_NO_WARNING, UI_KIDS_FIRST_WARNING, UI_KIDS_LAST_WARNING };

struct ui_kids_bedtime {
  int on;
  int weekdays;
  int weekends;
  int morning;
};

struct ui_kids_rules {
  enum ui_kids_opens opens;
  int locked;
  enum ui_kids_sequence buttons;
  int own_channels;
  int own_series;
  int own_games;
  enum ui_kids_stop stop;
  enum ui_kids_leave leave;
  enum ui_kids_limit_from limit_from;
  enum ui_kids_phone phone;
  enum ui_kids_sharing sharing;
  enum ui_rating_limit limit;
  struct ui_kids_bedtime bedtime;
  int channel_count;
  char channels[UI_KIDS_CHANNEL_LIMIT][UI_CHANNEL_UUID_SIZE];
  int series_count;
  char series[UI_KIDS_SERIES_LIMIT][UI_LONG_TEXT];
  int game_count;
  char games[UI_KIDS_GAME_LIMIT][UI_GAME_PATH_TEXT];
};

struct ui_kids_session {
  int open;
  int64_t extra_until;
  int64_t finish_until;
  int64_t closed_since;
  enum ui_kids_phase phase;
};

struct ui_kids_moment {
  int64_t clock;
  int clock_known;
  int64_t monotonic;
  int playing_seconds_left;
};

struct ui_kids_state {
  enum ui_kids_phase phase;
  int locked;
  enum ui_kids_warning warning;
  int finishing;
  int sunset;
  int seconds_left;
  int64_t stops_at;
  int64_t opens_at;
};

enum ui_kids_refusal {
  UI_KIDS_ALLOWED,
  UI_KIDS_CLOSED,
  UI_KIDS_NOT_CHOSEN,
  UI_KIDS_BLOCKED,
  UI_KIDS_ABOVE_LIMIT,
  UI_KIDS_UNRATED,
};

enum ui_kids_where {
  UI_KIDS_IN_MENU,
  UI_KIDS_IN_LIVE_TV,
  UI_KIDS_IN_RECORDING,
  UI_KIDS_IN_GAME,
  UI_KIDS_AT_PIN,
  UI_KIDS_AT_SHEET,
};

enum ui_kids_key {
  UI_KIDS_KEY_IGNORED,
  UI_KIDS_KEY_ALLOWED,
  UI_KIDS_KEY_TO_KIDS_MENU,
  UI_KIDS_KEY_ASKS_PIN,
  UI_KIDS_KEY_LEAVES,
};

struct ui_kids_progress {
  int count;
  int64_t at_ms;
};

struct ui_kids_presses {
  enum ui_kids_sequence wanted;
  int repeated;
  struct ui_kids_progress chosen;
  struct ui_kids_progress arrows;
};

struct ui_kids_exit {
  int repeated;
  int away;
  int returned;
  uint32_t returned_ms;
  enum ui_key key;
  uint32_t key_ms;
};

enum ui_kids_entrance { UI_KIDS_NO_ENTRANCE, UI_KIDS_WHOLE_INTRO, UI_KIDS_SHORT_INTRO };

struct ui_kids_door {
  int asleep;
  enum ui_kids_entrance owed;
};

extern const char *const ui_kids_built_in_games[UI_KIDS_BUILT_IN_GAMES];

void ui_kids_start_choices(struct ui_kids_rules *rules, const struct ui_channel *channels,
  int channel_count, const struct ui_pin_hours *hours);
void ui_kids_copy_hours(struct ui_kids_bedtime *bedtime, const struct ui_pin_hours *hours);
int ui_kids_childrens_channel(const struct ui_channel *channel);
void ui_kids_find_channels(struct ui_kids_rules *found, const struct ui_channel *channels,
  int count);
void ui_kids_find_series(struct ui_kids_rules *found, const struct ui_kids_rules *channels,
  const struct ui_recording *recordings, int count);
void ui_kids_find_games(struct ui_kids_rules *found);
void ui_kids_use_found(struct ui_kids_rules *rules, const struct ui_kids_rules *found);
void ui_kids_settle(struct ui_kids_rules *rules);
void ui_kids_keep_open_rules(struct ui_kids_rules *rules);
int ui_kids_bedtime_valid(const struct ui_kids_bedtime *bedtime);
int ui_kids_choose_channel(struct ui_kids_rules *rules, const char *uuid, int chosen);
int ui_kids_choose_series(struct ui_kids_rules *rules, const char *title, int chosen);
int ui_kids_choose_game(struct ui_kids_rules *rules, const char *game, int chosen);
int ui_kids_channel_chosen(const struct ui_kids_rules *rules, const char *uuid);
int ui_kids_series_chosen(const struct ui_kids_rules *rules, const char *title);
int ui_kids_game_chosen(const struct ui_kids_rules *rules, const char *game);

void ui_kids_session_start(struct ui_kids_session *session, const struct ui_kids_rules *rules,
  int was_open);
void ui_kids_session_standby(struct ui_kids_session *session, const struct ui_kids_rules *rules);
void ui_kids_session_open(struct ui_kids_session *session);
void ui_kids_session_leave(struct ui_kids_session *session);
int ui_kids_session_add_time(struct ui_kids_session *session, const struct ui_kids_rules *rules,
  const struct ui_kids_moment *moment, int minutes);
void ui_kids_session_note_key(struct ui_kids_session *session, int64_t monotonic);
struct ui_kids_state ui_kids_step(struct ui_kids_session *session,
  const struct ui_kids_rules *rules, int enabled, const struct ui_kids_moment *moment);
int ui_kids_controls(enum ui_kids_phase phase);
int ui_kids_standby_due(const struct ui_kids_session *session, int64_t monotonic);
int ui_kids_leave_needs_pin(const struct ui_kids_rules *rules, const struct ui_pin_hours *hours,
  int minute_of_day);

enum ui_kids_refusal ui_kids_channel_refusal(const struct ui_kids_rules *rules,
  const struct ui_parental *parental, const char *uuid, struct ui_watch_subject subject);
enum ui_kids_refusal ui_kids_live_refusal(const struct ui_kids_rules *rules,
  const struct ui_parental *parental, const char *uuid, struct ui_watch_subject subject,
  int programme_known);
int ui_kids_programme_rating(const struct ui_guide_event *events, int count, int64_t now,
  enum ui_rating *rating);
enum ui_kids_refusal ui_kids_recording_refusal(const struct ui_kids_rules *rules,
  const struct ui_parental *parental, const char *title, struct ui_watch_subject subject);
enum ui_kids_refusal ui_kids_game_refusal(const struct ui_kids_rules *rules, const char *game);
enum ui_kids_refusal ui_kids_phone_refusal(const struct ui_kids_rules *rules,
  enum ui_kids_phase phase, int chosen);

typedef int (*ui_kids_episode_fn)(const struct ui_recording *recording);
int ui_kids_pick_episode(const struct ui_recording *recordings, int count, const char *title,
  ui_kids_episode_fn allowed);

void ui_kids_door_sleep(struct ui_kids_door *door);
void ui_kids_door_wake(struct ui_kids_door *door);
enum ui_kids_entrance ui_kids_door_step(struct ui_kids_door *door, enum ui_kids_phase before,
  enum ui_kids_phase now);

void ui_kids_exit_note(struct ui_kids_exit *leaving, enum ui_kids_where where, uint32_t now_ms);
void ui_kids_exit_returned(struct ui_kids_exit *leaving, enum ui_key key, uint32_t now_ms);
enum ui_kids_key ui_kids_open_key_action(struct ui_kids_exit *leaving, enum ui_kids_where where,
  enum ui_key key, uint32_t now_ms);
void ui_kids_presses_forget(struct ui_kids_presses *presses);
enum ui_kids_key ui_kids_key_action(struct ui_kids_presses *presses, enum ui_kids_phase phase,
  enum ui_kids_where where, enum ui_key key, int64_t now_ms);

#endif
