#ifndef FREETVBOX_UI_TEMPO_H
#define FREETVBOX_UI_TEMPO_H

#include <stddef.h>

int ui_tempo_offered(void);
void ui_tempo_start_recording(void);
const char *ui_tempo_press(void);
const char *ui_tempo_banner_detail(const char *channel, char *out, size_t size);

#endif
