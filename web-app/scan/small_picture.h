#ifndef FREETVBOX_WEB_SMALL_PICTURE_H
#define FREETVBOX_WEB_SMALL_PICTURE_H

#include <stdint.h>
#include <libavutil/frame.h>

struct small_picture_encoder;

struct small_picture_encoder *small_picture_encoder_open(void);
int small_picture_encode(struct small_picture_encoder *encoder, const AVFrame *frame,
  uint8_t *bytes, int limit);

#endif
