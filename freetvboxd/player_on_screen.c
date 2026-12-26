#include <string.h>
#include "player_on_screen.h"

static struct ui_subtitle_tracks subtitles_shown;
static struct ui_stream_now stream_shown;

void player_on_screen_tell_choices(const struct player_view *view) {
  ui_player_set_audio_choices(&view->choices);
  if (memcmp(&view->subtitles, &subtitles_shown, sizeof subtitles_shown)) {
    subtitles_shown = view->subtitles;
    ui_player_set_subtitle_tracks(&view->subtitles);
  }
  if (memcmp(&view->stream, &stream_shown, sizeof stream_shown)) {
    stream_shown = view->stream;
    ui_player_set_stream(&view->stream);
  }
}

void player_on_screen_tell_live_pause(const struct player_view *view) {
  ui_player_set_timeshift(&view->timeshift);
  ui_player_set_wishes(view->wanted_paused, view->wanted_speed);
  ui_player_set_picture_waits(view->picture_waits);
  ui_player_set_recording_no_signal(view->recording_no_signal);
}
