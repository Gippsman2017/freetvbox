#ifndef FREETVBOX_KIDS_INTRO_SOUND_H
#define FREETVBOX_KIDS_INTRO_SOUND_H

#include <stddef.h>
#include "ui_kids_intro_sound.h"

extern const struct ui_kids_intro_sound kids_intro_sound;
extern const unsigned char kids_intro_clips[];
extern const size_t kids_intro_clips_size;

void kids_intro_sound_note_frame(int film_ms);

#endif
