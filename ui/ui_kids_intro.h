#ifndef FREETVBOX_UI_KIDS_INTRO_H
#define FREETVBOX_UI_KIDS_INTRO_H

#include "ui_internal.h"
#include "ui_kids_intro_motion.h"
#include "ui_kids_intro_sound.h"

struct ui_kids_intro_host {
  lv_obj_t *menu;
  int (*allowed)(void);
  int (*menu_ready)(void);
  void (*describe)(struct ui_kids_ending *ending);
  void (*ended)(void);
  const struct ui_kids_intro_sound *sound;
};

void ui_kids_intro_play(const struct ui_kids_intro_host *host, int animation, int hold_ms);
void ui_kids_intro_end(void);
int ui_kids_intro_showing(void);
int ui_kids_intro_moving(void);
const char *ui_kids_intro_playing_name(void);
int ui_kids_intro_at_ms(void);
int ui_kids_intro_drawn_ms(void);

#endif
