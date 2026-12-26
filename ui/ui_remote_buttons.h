#ifndef FREETVBOX_UI_REMOTE_BUTTONS_H
#define FREETVBOX_UI_REMOTE_BUTTONS_H

#include "ui_internal.h"

#define UI_BUTTON_CHANNEL_PAGE_ROWS 5
#define UI_BUTTON_PAGE_ROWS 5

enum ui_button_place_step { UI_BUTTON_PLACE_SAVED, UI_BUTTON_PLACE_CHANNELS, UI_BUTTON_PLACE_UNREADY };

struct ui_button_pages {
  lv_obj_t *buttons;
  lv_obj_t *places;
  lv_obj_t *channels;
  lv_obj_t *remove;
};

struct ui_button_focus {
  int button;
  int place;
  int channel;
  int remove;
};

int ui_remote_button_key(enum ui_key key);
void ui_remote_button_press(enum ui_key key);
void ui_remote_buttons_create(const struct ui_button_pages *pages);
void ui_remote_buttons_refresh(const struct ui_button_focus *focus);
const char *ui_remote_buttons_summary(void);
int ui_remote_button_rows(void);
int ui_remote_button_row_of(int button);
int ui_remote_buttons_room(void);
int ui_remote_button_removable(int row);
void ui_remote_button_open(int row);
void ui_remote_button_remove(void);
uint32_t ui_remote_button_colour(enum ui_key key);
void ui_remote_button_in_use_text(enum ui_key key, char *out, size_t size);
const char *ui_remote_button_title(void);
int ui_remote_button_place_row(void);
enum ui_button_place_step ui_remote_button_choose_place(int row);
int ui_remote_button_channel_count(void);
int ui_remote_button_channel_row(void);
void ui_remote_button_choose_channel(int row);
lv_obj_t *ui_remote_buttons_list(void);
lv_obj_t *ui_remote_button_places_list(void);
lv_obj_t *ui_remote_button_channels_list(void);

#endif
