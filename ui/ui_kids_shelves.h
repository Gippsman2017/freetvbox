#ifndef FREETVBOX_UI_KIDS_SHELVES_H
#define FREETVBOX_UI_KIDS_SHELVES_H

#include "ui_kids.h"
#include "ui_kids_intro_motion.h"

enum ui_kids_shelf { UI_KIDS_SHELF_TV, UI_KIDS_SHELF_RECORDINGS, UI_KIDS_SHELF_GAMES,
  UI_KIDS_SHELVES };

void ui_kids_shelves_create(lv_obj_t *layer);
void ui_kids_shelves_arrange(void);
void ui_kids_shelves_refresh(void);
void ui_kids_shelves_redraw(void);
void ui_kids_shelves_retry_pictures(void);
void ui_kids_shelves_load_pictures(void);
void ui_kids_shelves_handle_key(enum ui_key key, int held);
int ui_kids_shelves_cards_drawn(enum ui_kids_shelf shelf);
int ui_kids_shelves_card_x(enum ui_kids_shelf shelf, int column);
void ui_kids_shelves_focus_first(void);
void ui_kids_shelves_focus_playable(void);
int ui_kids_shelves_count(enum ui_kids_shelf shelf);
const char *ui_kids_shelves_focused(void);
int ui_kids_shelves_pictures_waiting(void);
unsigned ui_kids_shelves_version(void);
int ui_kids_shelves_empty(void);
void ui_kids_shelves_rest(void);
void ui_kids_shelves_ring(int shown);
void ui_kids_shelves_describe(struct ui_kids_ending *ending);

#endif
