#ifndef FREETVBOX_MEDIA_CODEC_RULES_H
#define FREETVBOX_MEDIA_CODEC_RULES_H

#include <libavcodec/codec_par.h>

#define CODEC_WIDTH_LIMIT 1920
#define CODEC_HEIGHT_LIMIT 1088

enum codec_action {
  CODEC_REFUSE,
  CODEC_COPY,
  CODEC_CONVERT,
};

enum codec_proof {
  CODEC_PLAYS_ON_BOX,
  CODEC_WAITS_FOR_BOX_TEST,
};

struct codec_rule {
  enum AVCodecID codec;
  enum codec_action action;
  enum codec_proof proof;
};

const struct codec_rule *codec_rule_of(enum AVCodecID codec);
const char *codec_video_refusal(const AVCodecParameters *video);
enum codec_action codec_audio_action(const AVCodecParameters *audio, int with_picture);
int codec_waits_for_box_test(const AVCodecParameters *stream);

#endif
