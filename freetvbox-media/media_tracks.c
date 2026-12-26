#include "codec_rules.h"
#include "media_tracks.h"

#define ASS_FIELDS_BEFORE_TEXT 8

static int better_video(const AVFormatContext *input, int candidate, int current);
static int text_subtitles(enum AVCodecID codec);
static void add_track(int *list, int *count, int limit, int index);

void media_tracks_read(const AVFormatContext *input, struct media_tracks *tracks) {
  *tracks = (struct media_tracks){.video = -1};
  for (unsigned i = 0; i < input->nb_streams; i++) {
    const AVStream *stream = input->streams[i];
    const AVCodecParameters *codec = stream->codecpar;
    const int cover = stream->disposition & (AV_DISPOSITION_ATTACHED_PIC |
      AV_DISPOSITION_TIMED_THUMBNAILS);
    if (codec->codec_type == AVMEDIA_TYPE_VIDEO && !cover) {
      if (better_video(input, (int)i, tracks->video)) tracks->video = (int)i;
    } else if (codec->codec_type == AVMEDIA_TYPE_AUDIO) {
      add_track(tracks->audio, &tracks->audio_count, MEDIA_TRACK_LIMIT, (int)i);
    } else if (codec->codec_type == AVMEDIA_TYPE_SUBTITLE && text_subtitles(codec->codec_id)) {
      add_track(tracks->subtitles, &tracks->subtitle_count, MEDIA_SUBTITLE_LIMIT, (int)i);
    }
  }
  if (tracks->video >= 0) {
    tracks->video_refusal = codec_video_refusal(input->streams[tracks->video]->codecpar);
  }
}

int media_tracks_first_audio(const AVFormatContext *input, const struct media_tracks *tracks) {
  int first = -1;
  for (int i = 0; i < tracks->audio_count; i++) {
    const AVStream *stream = input->streams[tracks->audio[i]];
    if (codec_audio_action(stream->codecpar, tracks->video >= 0) == CODEC_REFUSE) continue;
    if (stream->disposition & AV_DISPOSITION_DEFAULT) return i;
    if (first < 0) first = i;
  }
  return first;
}

int64_t media_tracks_origin(const AVFormatContext *input) {
  const int counts_from_zero = !(input->iformat->flags & AVFMT_TS_DISCONT);
  return counts_from_zero || input->start_time == AV_NOPTS_VALUE ? 0 : input->start_time;
}

int media_tracks_subtitle_fields(enum AVCodecID codec) {
  return codec == AV_CODEC_ID_ASS ? ASS_FIELDS_BEFORE_TEXT : 0;
}

static int better_video(const AVFormatContext *input, int candidate, int current) {
  if (current < 0) return 1;
  const AVCodecParameters *next = input->streams[candidate]->codecpar;
  const AVCodecParameters *best = input->streams[current]->codecpar;
  const int next_plays = !codec_video_refusal(next);
  const int best_plays = !codec_video_refusal(best);
  if (next_plays != best_plays) return next_plays;
  return (int64_t)next->width * next->height > (int64_t)best->width * best->height;
}

static int text_subtitles(enum AVCodecID codec) {
  return codec == AV_CODEC_ID_SUBRIP || codec == AV_CODEC_ID_TEXT || codec == AV_CODEC_ID_ASS ||
    codec == AV_CODEC_ID_WEBVTT || codec == AV_CODEC_ID_MOV_TEXT;
}

static void add_track(int *list, int *count, int limit, int index) {
  if (*count < limit) list[(*count)++] = index;
}
