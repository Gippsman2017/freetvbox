#ifndef FREETVBOX_VOICE_SBC_H
#define FREETVBOX_VOICE_SBC_H

#include <stddef.h>
#include <stdint.h>

#define VOICE_SBC_REPORT_BYTES 21
#define VOICE_SBC_FRAME_BYTES 33
#define VOICE_SBC_FRAME_SAMPLES 128
#define VOICE_SBC_SAMPLE_RATE 16000
#define VOICE_SBC_HISTORY 170
#define VOICE_SBC_OFFSETS 16
#define VOICE_SBC_BAD_FRAME (-1)

struct voice_sbc_decoder {
  int32_t history[VOICE_SBC_HISTORY];
  int offsets[VOICE_SBC_OFFSETS];
  uint8_t frame[VOICE_SBC_FRAME_BYTES];
  int pending_sequence;
};

void voice_sbc_start(struct voice_sbc_decoder *decoder);
int voice_sbc_report(struct voice_sbc_decoder *decoder, const uint8_t *report, size_t length,
  int16_t pcm[VOICE_SBC_FRAME_SAMPLES]);
int voice_sbc_decode_frame(struct voice_sbc_decoder *decoder,
  const uint8_t frame[VOICE_SBC_FRAME_BYTES], int16_t pcm[VOICE_SBC_FRAME_SAMPLES]);

#endif
