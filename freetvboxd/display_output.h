#ifndef FREETVBOX_DISPLAY_OUTPUT_H
#define FREETVBOX_DISPLAY_OUTPUT_H

#include <stddef.h>
#include "ui.h"

void display_output_choose(enum ui_resolution resolution, enum ui_picture_rate rate);
void display_output_start(void);
int display_output_wants_sharp_ui(void);
void display_output_note_hotplug(void);
void display_output_poll(void);
void display_output_rest(int resting);
void display_output_try(enum ui_resolution setting);
void display_output_try_rate(enum ui_picture_rate rate);
void display_output_answer(int keep);
void display_output_cancel_trial(void);
void display_output_set_game_rate(int sixty_hertz);
void display_output_describe_json(char *out, size_t size);

#endif
