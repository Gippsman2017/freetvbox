#ifndef FREETVBOX_VOLUME_H
#define FREETVBOX_VOLUME_H

#include "ui.h"

void volume_load(const char *path);
void volume_apply(void);
void volume_silence(int silent);
void volume_read(int *level, int *muted, int *silenced);
int volume_handles(enum ui_key key);
void volume_press(enum ui_key key, int *level, int *muted);

#endif
