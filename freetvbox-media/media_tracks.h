#ifndef FREETVBOX_MEDIA_TRACKS_H
#define FREETVBOX_MEDIA_TRACKS_H

#include <libavformat/avformat.h>

#define MEDIA_TRACK_LIMIT 16
#define MEDIA_SUBTITLE_LIMIT 32

struct media_tracks {
  int video;
  const char *video_refusal;
  int audio[MEDIA_TRACK_LIMIT];
  int audio_count;
  int subtitles[MEDIA_SUBTITLE_LIMIT];
  int subtitle_count;
};

void media_tracks_read(const AVFormatContext *input, struct media_tracks *tracks);
int media_tracks_first_audio(const AVFormatContext *input, const struct media_tracks *tracks);
int64_t media_tracks_origin(const AVFormatContext *input);
int media_tracks_subtitle_fields(enum AVCodecID codec);

#endif
