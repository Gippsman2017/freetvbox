#ifndef FREETVBOX_SURROUND_SOUND_H
#define FREETVBOX_SURROUND_SOUND_H

#include "ui.h"

enum hdmi_audio_mode {
  HDMI_AUDIO_COMPRESSED = 0,
  HDMI_AUDIO_PCM = 1,
};

enum spdif_audio_mode {
  SPDIF_AUDIO_PASSTHROUGH = 1,
  SPDIF_AUDIO_DOWNMIX = 2,
};

struct surround_sound_modes {
  enum hdmi_audio_mode hdmi;
  enum spdif_audio_mode spdif;
};

struct surround_sound_modes surround_sound_modes(enum ui_surround_sound choice);
const char *surround_sound_name(enum ui_surround_sound choice);

#endif
