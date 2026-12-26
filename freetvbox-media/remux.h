#ifndef FREETVBOX_MEDIA_REMUX_H
#define FREETVBOX_MEDIA_REMUX_H

#include <stdint.h>
#include <libavformat/avformat.h>

#define REMUX_LEAD_MS 2000
#define REMUX_STUCK_SECONDS 30
#define REMUX_CHOOSE_AUDIO (-1)
#define REMUX_NO_SUBTITLES (-1)

struct remux_choice {
  int64_t from_ms;
  int64_t after_ms;
  int64_t at_byte;
  int audio;
  int subtitle;
  int live;
  int names_kind;
  int sound_only;
};

int remux_run(AVFormatContext *input, const struct remux_choice *choice, int stream_file,
  int lines_file);

#endif
