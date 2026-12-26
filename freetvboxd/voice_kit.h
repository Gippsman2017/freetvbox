#ifndef FREETVBOX_VOICE_KIT_H
#define FREETVBOX_VOICE_KIT_H

#include "kit.h"

#define VOICE_KIT_DIRECTORY "/tmp/sda1/freetvbox/voice-kit"
#define VOICE_KIT_PROGRAM "freetvbox-voice"
#define VOICE_KIT_LOADER "ld-linux-armhf.so.3"

void voice_kit_start(void);
void voice_kit_request(void);
enum kit_state voice_kit_state(void);
int voice_kit_percent(void);

#endif
