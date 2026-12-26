#include <stddef.h>
#include <libavutil/pixdesc.h>
#include "codec_rules.h"

static const struct codec_rule rules[] = {
  {AV_CODEC_ID_H264, CODEC_COPY, CODEC_PLAYS_ON_BOX},
  {AV_CODEC_ID_MPEG2VIDEO, CODEC_COPY, CODEC_PLAYS_ON_BOX},
  {AV_CODEC_ID_HEVC, CODEC_COPY, CODEC_PLAYS_ON_BOX},
  {AV_CODEC_ID_MPEG4, CODEC_COPY, CODEC_PLAYS_ON_BOX},
  {AV_CODEC_ID_MPEG1VIDEO, CODEC_COPY, CODEC_PLAYS_ON_BOX},
  {AV_CODEC_ID_MP2, CODEC_COPY, CODEC_PLAYS_ON_BOX},
  {AV_CODEC_ID_AC3, CODEC_COPY, CODEC_PLAYS_ON_BOX},
  {AV_CODEC_ID_AAC, CODEC_COPY, CODEC_PLAYS_ON_BOX},
  {AV_CODEC_ID_MP3, CODEC_COPY, CODEC_PLAYS_ON_BOX},
  {AV_CODEC_ID_EAC3, CODEC_COPY, CODEC_PLAYS_ON_BOX},
  {AV_CODEC_ID_FLAC, CODEC_CONVERT, CODEC_PLAYS_ON_BOX},
  {AV_CODEC_ID_ALAC, CODEC_CONVERT, CODEC_WAITS_FOR_BOX_TEST},
  {AV_CODEC_ID_VORBIS, CODEC_CONVERT, CODEC_WAITS_FOR_BOX_TEST},
  {AV_CODEC_ID_OPUS, CODEC_CONVERT, CODEC_WAITS_FOR_BOX_TEST},
  {AV_CODEC_ID_DTS, CODEC_CONVERT, CODEC_PLAYS_ON_BOX},
  {AV_CODEC_ID_TRUEHD, CODEC_CONVERT, CODEC_WAITS_FOR_BOX_TEST},
  {AV_CODEC_ID_WMAV2, CODEC_CONVERT, CODEC_WAITS_FOR_BOX_TEST},
  {AV_CODEC_ID_PCM_S16LE, CODEC_CONVERT, CODEC_WAITS_FOR_BOX_TEST},
  {AV_CODEC_ID_PCM_S24LE, CODEC_CONVERT, CODEC_WAITS_FOR_BOX_TEST},
  {AV_CODEC_ID_PCM_S32LE, CODEC_CONVERT, CODEC_WAITS_FOR_BOX_TEST},
  {AV_CODEC_ID_PCM_F32LE, CODEC_CONVERT, CODEC_WAITS_FOR_BOX_TEST},
  {AV_CODEC_ID_PCM_S16BE, CODEC_CONVERT, CODEC_WAITS_FOR_BOX_TEST},
};
#define RULE_COUNT (sizeof rules / sizeof rules[0])

static const enum codec_action hevc_ten_bit = CODEC_COPY;

const struct codec_rule *codec_rule_of(enum AVCodecID codec) {
  for (size_t i = 0; i < RULE_COUNT; i++) if (rules[i].codec == codec) return &rules[i];
  return NULL;
}

const char *codec_video_refusal(const AVCodecParameters *video) {
  const struct codec_rule *rule = codec_rule_of(video->codec_id);
  if (!rule || rule->action != CODEC_COPY) return "video_codec";
  if (!video->width || !video->height) return "unreadable";
  if (video->width > CODEC_WIDTH_LIMIT || video->height > CODEC_HEIGHT_LIMIT) return "video_size";
  if (video->format == AV_PIX_FMT_YUV420P || video->format == AV_PIX_FMT_YUVJ420P) return NULL;
  const int ten_bit = video->codec_id == AV_CODEC_ID_HEVC &&
    video->format == AV_PIX_FMT_YUV420P10LE;
  return ten_bit && hevc_ten_bit == CODEC_COPY ? NULL : "video_colour";
}

enum codec_action codec_audio_action(const AVCodecParameters *audio, int with_picture) {
  const struct codec_rule *rule = codec_rule_of(audio->codec_id);
  const int needs_picture = audio->codec_id == AV_CODEC_ID_AC3 ||
    audio->codec_id == AV_CODEC_ID_EAC3;
  if (!rule || audio->ch_layout.nb_channels <= 0 || audio->sample_rate <= 0) return CODEC_REFUSE;
  return needs_picture && !with_picture ? CODEC_CONVERT : rule->action;
}

int codec_waits_for_box_test(const AVCodecParameters *stream) {
  const struct codec_rule *rule = codec_rule_of(stream->codec_id);
  return rule && rule->proof == CODEC_WAITS_FOR_BOX_TEST;
}
