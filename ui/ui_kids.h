#ifndef FREETVBOX_UI_KIDS_H
#define FREETVBOX_UI_KIDS_H

#include "ui_kids_rules.h"
#include "ui_internal.h"
#include "ui_kids_intro_sound.h"

#ifndef UI_KIDS_READY
#define UI_KIDS_READY 1
#endif
#define UI_KIDS_NOTHING_CHOSEN "Nothing is chosen"
#define UI_KIDS_WHERE_TO_CHOOSE "Go to Settings › Kids"

struct ui_kids_picture_request {
  int game;
  const char *title;
  uint32_t *pixels;
  int width;
  int height;
};

struct ui_kids_handlers {
  void (*read_rules)(struct ui_kids_rules *out);
  void (*read_saved)(struct ui_kids_rules *out);
  int (*save_rules)(const struct ui_kids_rules *rules);
  void (*peek)(struct ui_kids_state *out);
  int (*open)(void);
  int (*leave)(void);
  int (*add_time)(int minutes);
  int (*leave_needs_pin)(void);
  int (*load_picture)(const struct ui_kids_picture_request *request);
  int (*next_intro)(void);
  void (*save_intro)(int plays, int music);
  const struct ui_kids_intro_sound *intro_sound;
};

int ui_kids_ready(void);
void ui_set_kids_available(int available);
int ui_kids_available(void);
void ui_set_kids_handlers(const struct ui_kids_handlers *handlers);
void ui_kids_rules_changed(void);
void ui_kids_pictures_changed(void);
void ui_kids_show(const struct ui_kids_state *state);
void ui_kids_hide(void);
int ui_kids_take_key(enum ui_key key, int64_t now_ms, int repeated);
void ui_kids_stop(void);
void ui_kids_stop_refused(enum ui_kids_refusal refusal);
void ui_kids_close_questions(void);
void ui_kids_set_standby(int standing_by);
int ui_kids_try_intro(int animation);
void ui_set_kids_intro(int plays, int music);

lv_obj_t *ui_kids_create(lv_obj_t *menu);
void ui_kids_content_changed(void);
void ui_kids_logos_changed(void);
void ui_kids_open(void);
void ui_kids_finish_still(void);
int ui_kids_in_use(void);
int ui_kids_over_menu(void);
enum ui_kids_where ui_kids_where(void);
const struct ui_kids_rules *ui_kids_rules(void);
const struct ui_kids_rules *ui_kids_saved_rules(void);
int ui_kids_intro_plays(void);
int ui_kids_intro_music(void);
void ui_kids_save_intro(int plays, int music);
int ui_kids_save(const struct ui_kids_rules *rules);
enum ui_kids_refusal ui_kids_refusal_at(int channel);
int ui_kids_channel_locked(int channel);
void ui_kids_say_why(enum ui_kids_refusal refusal, int waiting);
void ui_kids_say_not_started(void);
int ui_kids_episode_of(const char *title);
void ui_kids_play_series(const char *title);
int ui_kids_built_in_game(const char *game);
int ui_kids_load_picture(const struct ui_kids_picture_request *request);

#endif
