#ifndef FREETVBOX_UI_RESET_H
#define FREETVBOX_UI_RESET_H

#include "ui.h"

enum ui_reset_answer {
  UI_RESET_STARTED,
  UI_RESET_RECORDING,
  UI_RESET_SCANNING,
  UI_RESET_UPDATING,
  UI_RESET_FAILED,
};

struct ui_reset_handlers {
  enum ui_reset_answer (*start)(void);
  enum ui_reset_answer (*answer)(void);
};

void ui_set_reset_handlers(const struct ui_reset_handlers *handlers);
struct _lv_obj_t;
void ui_reset_create(struct _lv_obj_t *page);
void ui_reset_open(void);
void ui_reset_forget(void);
void ui_reset_refresh(int focused);
int ui_reset_handle_key(enum ui_key key);
int ui_reset_running(void);

#endif
