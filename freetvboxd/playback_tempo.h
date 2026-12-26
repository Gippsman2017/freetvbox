#ifndef FREETVBOX_PLAYBACK_TEMPO_H
#define FREETVBOX_PLAYBACK_TEMPO_H

#include "playback_tempo_rules.h"

#ifndef PLAYBACK_TEMPO_SWITCHED_ON
#define PLAYBACK_TEMPO_SWITCHED_ON 1
#endif

int playback_tempo(void);
void playback_tempo_use(int percent);
unsigned playback_tempo_sound_rate(void);

#endif
