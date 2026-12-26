#ifndef FREETVBOX_VOICE_ACTIONS_H
#define FREETVBOX_VOICE_ACTIONS_H

#include "ui.h"

struct voice_sources {
  const struct ui_channel *channels;
  int channel_count;
  const struct ui_guide *guide;
  const struct ui_recording *recordings;
  int recording_count;
  int prefer_audio_description;
  int clock_24_hour;
  int recording_now;
  const struct ui_scheduled *scheduled;
  int scheduled_count;
  const struct ui_series_rule *series;
  int series_count;
  const struct ui_game_file *game_files;
  int game_file_count;
};

struct voice_action_handlers {
  void (*set_subtitles)(int enabled);
  void (*record)(enum ui_guide_action action, uint32_t event_id);
  void (*set_sleep_timer)(int minutes);
  void (*add_reminder)(const struct ui_reminder *reminder);
};

void voice_actions_start(const struct voice_action_handlers *handlers);
void voice_actions_apply(const struct voice_sources *sources, int standing_by);
void voice_actions_mic_pressed(void);

#endif
