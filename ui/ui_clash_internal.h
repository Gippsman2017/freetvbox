#ifndef FREETVBOX_UI_CLASH_INTERNAL_H
#define FREETVBOX_UI_CLASH_INTERNAL_H

#include <stddef.h>
#include "ui_internal.h"

void ui_clash_set_handler(ui_schedule_fn handler);
void ui_clash_set_clock(int64_t now, int use_24_hour);
void ui_clash_sheet_open(const struct ui_clash *clash);
int ui_clash_open(void);
int ui_clash_handle_key(enum ui_key key);
void ui_clash_hide(void);
void ui_clash_skipped_names(const struct ui_clash *clash, char *out, size_t size);

#endif
