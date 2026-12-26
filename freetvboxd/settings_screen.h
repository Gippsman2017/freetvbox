#ifndef FREETVBOX_SETTINGS_SCREEN_H
#define FREETVBOX_SETTINGS_SCREEN_H

#include "button_capture.h"
#include "parental_api.h"
#include "settings_api.h"

enum settings_screen_answer {
  SETTINGS_SCREEN_APPLIED,
  SETTINGS_SCREEN_NO_FAVOURITES,
  SETTINGS_SCREEN_NO_TITLE_NAME,
};

void settings_screen_start(void);
void settings_screen_poll(void);
void settings_screen_show_learning(int working_remote_pressed);
void settings_screen_cancel_remote_setup(const char *cause);
int settings_screen_capturing_button(void);
void settings_screen_capture_button(const struct button_press *press);
void settings_screen_forget_reused_buttons(void);
void settings_screen_values(struct settings_values *out);
enum settings_screen_answer settings_screen_apply(const struct settings_patch *patch);
int settings_screen_apply_parental(const struct parental_patch *patch);

#endif
