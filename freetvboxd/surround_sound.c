#include "surround_sound.h"

struct surround_sound_modes surround_sound_modes(enum ui_surround_sound choice) {
  if (choice == UI_SURROUND_STEREO_ONLY) {
    return (struct surround_sound_modes){HDMI_AUDIO_PCM, SPDIF_AUDIO_DOWNMIX};
  }
  return (struct surround_sound_modes){HDMI_AUDIO_COMPRESSED, SPDIF_AUDIO_PASSTHROUGH};
}

const char *surround_sound_name(enum ui_surround_sound choice) {
  return choice == UI_SURROUND_STEREO_ONLY ? "stereo_only" : "automatic";
}
