#ifndef FREETVBOX_MEDIA_SUBTITLES_H
#define FREETVBOX_MEDIA_SUBTITLES_H

#include "media_session.h"
#include "ui.h"

void media_subtitles_describe(const struct media_session_view *view,
  struct ui_subtitle_tracks *out);

#endif
