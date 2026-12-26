#ifndef FREETVBOX_MEDIA_SOUND_CONVERTER_H
#define FREETVBOX_MEDIA_SOUND_CONVERTER_H

#include <libavcodec/avcodec.h>

struct sound_converter;

typedef int (*sound_converter_packet)(void *context, AVPacket *packet);

struct sound_converter *sound_converter_open(const AVCodecParameters *from,
  AVRational time_base, int with_picture);
const AVCodecContext *sound_converter_output(const struct sound_converter *converter);
int sound_converter_take(struct sound_converter *converter, const AVPacket *packet,
  sound_converter_packet deliver, void *context);
void sound_converter_close(struct sound_converter **converter);

#endif
