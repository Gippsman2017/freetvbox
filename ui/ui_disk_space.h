#ifndef FREETVBOX_UI_DISK_SPACE_H
#define FREETVBOX_UI_DISK_SPACE_H

#include "ui_internal.h"

void ui_disk_space_create(lv_obj_t *page, lv_obj_t *note);
void ui_disk_space_refresh(void);
void ui_disk_space_describe(char *out, size_t size);
const char *ui_disk_space_summary(void);
const char *ui_disk_space_note(void);
void ui_disk_space_ask_delete_all(int keep_deleted);

#endif
