/*
 * Fetch voice remote SBC decoder for Freetvbox.
 * The bit allocation, synthesis tables, and synthesis filter are ported from
 * the BlueZ SBC library (https://git.kernel.org/pub/scm/bluetooth/sbc.git):
 * Copyright (C) 2004-2010  Marcel Holtmann <marcel@holtmann.org>
 * Copyright (C) 2004-2005  Henryk Ploetz <henryk@ploetzli.ch>
 * Copyright (C) 2005-2008  Brad Midgley <bmidgley@xmission.com>
 * Copyright (C) 2008-2010  Nokia Corporation
 * Copyright (C) 2012-2013  Intel Corporation
 *
 * SPDX-License-Identifier: LGPL-2.1-or-later
 */
#include <string.h>
#include "voice_sbc.h"

#define REPORT_ID 0x1e
#define FIRST_HALF_BYTES 16
#define SECOND_HALF_BYTES 17
#define NO_SEQUENCE (-1)
#define SUBBANDS 8
#define BLOCKS 16
#define BITPOOL 14
#define CONFIG_BYTE 0x31
#define MAX_BITS 16
#define EXTRA_PRECISION_BITS 2
#define STAGE_SHIFT 15
#define PROTO_TAPS 5

static const int loudness_offsets[SUBBANDS] = {-2, 0, 0, 0, 0, 0, 0, 1};
static const int32_t proto_even[SUBBANDS * PROTO_TAPS] = {
  0, -1484, -17826, 17825, 1483, -42, -2105, -21754, 13942, 916,
  -90, -2742, -25579, 10243, 432, -146, -3342, -29150, 6844, 46,
  -216, -3842, -32314, 3837, -237, -299, -4170, -34935, 1288, -424,
  -388, -4253, -36898, -767, -523, -468, -4016, -38114, -2322, -552,
};
static const int32_t proto_odd[SUBBANDS * PROTO_TAPS] = {
  -528, -3392, -38524, -3392, -528, -552, -2322, -38114, -4016, -468,
  -523, -767, -36898, -4253, -388, -424, 1288, -34935, -4170, -299,
  -237, 3837, -32314, -3842, -216, 46, 6844, -29150, -3342, -146,
  432, 10243, -25579, -2742, -90, 916, 13942, -21754, -2105, -42,
};
static const int32_t synthesis_matrix[2 * SUBBANDS][SUBBANDS] = {
  {5792, -5793, -5793, 5792, 5792, -5793, -5793, 5792},
  {4551, -8035, 1598, 6811, -6812, -1599, 8034, -4552},
  {3134, -7569, 7568, -3135, -3135, 7568, -7569, 3134},
  {1598, -4552, 6811, -8035, 8034, -6812, 4551, -1599},
  {0, 0, 0, 0, 0, 0, 0, 0},
  {-1599, 4551, -6812, 8034, -8035, 6811, -4552, 1598},
  {-3135, 7568, -7569, 3134, 3134, -7569, 7568, -3135},
  {-4552, 8034, -1599, -6812, 6811, 1598, -8035, 4551},
  {-5793, 5792, 5792, -5793, -5793, 5792, 5792, -5793},
  {-6812, 1598, 8034, 4551, -4552, -8035, -1599, 6811},
  {-7569, -3135, 3134, 7568, 7568, 3134, -3135, -7569},
  {-8035, -6812, -4552, -1599, 1598, 4551, 6811, 8034},
  {-8192, -8192, -8192, -8192, -8192, -8192, -8192, -8192},
  {-8035, -6812, -4552, -1599, 1598, 4551, 6811, 8034},
  {-7569, -3135, 3134, 7568, 7568, 3134, -3135, -7569},
  {-6812, 1598, 8034, 4551, -4552, -8035, -1599, 6811},
};

struct bit_reader {
  const uint8_t *data;
  int position;
};

static int first_half(const uint8_t *report);
static int second_half(const uint8_t *report);
static uint8_t frame_crc(const uint8_t *frame);
static void allocate_bits(const int scale_factors[SUBBANDS], int bits[SUBBANDS]);
static int bit_need(int scale_factor, int offset);
static int32_t reconstruct(uint32_t level, int bit_count, int scale_factor);
static void synthesise(struct voice_sbc_decoder *decoder, const int32_t samples[SUBBANDS],
  int16_t *pcm);
static uint32_t read_bits(struct bit_reader *reader, int count);
static int16_t clamp16(int64_t sample);

void voice_sbc_start(struct voice_sbc_decoder *decoder) {
  memset(decoder, 0, sizeof *decoder);
  for (int i = 0; i < VOICE_SBC_OFFSETS; i++) decoder->offsets[i] = 10 * i + 10;
  decoder->pending_sequence = NO_SEQUENCE;
}

int voice_sbc_report(struct voice_sbc_decoder *decoder, const uint8_t *report, size_t length,
  int16_t pcm[VOICE_SBC_FRAME_SAMPLES]) {
  if (length != VOICE_SBC_REPORT_BYTES || report[0] != REPORT_ID) return 0;
  if (first_half(report)) {
    decoder->pending_sequence = report[3];
    memcpy(decoder->frame, report + 5, FIRST_HALF_BYTES);
    return 0;
  }
  if (!second_half(report)) return 0;
  const int expected = decoder->pending_sequence;
  decoder->pending_sequence = NO_SEQUENCE;
  if (report[2] != expected) return VOICE_SBC_BAD_FRAME;
  memcpy(decoder->frame + FIRST_HALF_BYTES, report + 4, SECOND_HALF_BYTES);
  return voice_sbc_decode_frame(decoder, decoder->frame, pcm);
}

int voice_sbc_decode_frame(struct voice_sbc_decoder *decoder,
  const uint8_t frame[VOICE_SBC_FRAME_BYTES], int16_t pcm[VOICE_SBC_FRAME_SAMPLES]) {
  if (frame_crc(frame) != frame[0]) return VOICE_SBC_BAD_FRAME;
  struct bit_reader reader = {frame + 1, 0};
  int scale_factors[SUBBANDS];
  int bits[SUBBANDS];
  for (int sb = 0; sb < SUBBANDS; sb++) scale_factors[sb] = (int)read_bits(&reader, 4);
  allocate_bits(scale_factors, bits);
  for (int block = 0; block < BLOCKS; block++) {
    int32_t samples[SUBBANDS];
    for (int sb = 0; sb < SUBBANDS; sb++) {
      samples[sb] = bits[sb]
        ? reconstruct(read_bits(&reader, bits[sb]), bits[sb], scale_factors[sb])
        : 0;
    }
    synthesise(decoder, samples, pcm + block * SUBBANDS);
  }
  return VOICE_SBC_FRAME_SAMPLES;
}

static int first_half(const uint8_t *report) {
  return report[1] == 0xaa && report[2] == 0x55 && report[4] == 0x00;
}

static int second_half(const uint8_t *report) {
  return report[1] == 0x55 && report[3] == 0x01;
}

static uint8_t frame_crc(const uint8_t *frame) {
  const uint8_t covered[6] = {CONFIG_BYTE, BITPOOL, frame[1], frame[2], frame[3], frame[4]};
  uint8_t crc = 0x0f;
  for (int i = 0; i < 8 * (int)sizeof covered; i++) {
    const int bit = (covered[i / 8] >> (7 - i % 8)) & 1;
    const int feedback = ((crc >> 7) & 1) ^ bit;
    crc = (uint8_t)(crc << 1);
    if (feedback) crc ^= 0x1d;
  }
  return crc;
}

static void allocate_bits(const int scale_factors[SUBBANDS], int bits[SUBBANDS]) {
  int need[SUBBANDS];
  int most = -5;
  for (int sb = 0; sb < SUBBANDS; sb++) {
    need[sb] = bit_need(scale_factors[sb], loudness_offsets[sb]);
    if (need[sb] > most) most = need[sb];
  }
  int bit_slice = most + 1;
  int bit_count = 0;
  int slice_count = 0;
  do {
    bit_slice--;
    bit_count += slice_count;
    slice_count = 0;
    for (int sb = 0; sb < SUBBANDS; sb++) {
      if (need[sb] > bit_slice + 1 && need[sb] < bit_slice + MAX_BITS) slice_count++;
      else if (need[sb] == bit_slice + 1) slice_count += 2;
    }
  } while (bit_count + slice_count < BITPOOL);
  if (bit_count + slice_count == BITPOOL) {
    bit_count += slice_count;
    bit_slice--;
  }
  for (int sb = 0; sb < SUBBANDS; sb++) {
    const int wanted = need[sb] - bit_slice;
    bits[sb] = need[sb] < bit_slice + 2 ? 0 : wanted < MAX_BITS ? wanted : MAX_BITS;
  }
  for (int sb = 0; sb < SUBBANDS && bit_count < BITPOOL; sb++) {
    if (bits[sb] >= 2 && bits[sb] < MAX_BITS) {
      bits[sb]++;
      bit_count++;
    } else if (need[sb] == bit_slice + 1 && BITPOOL > bit_count + 1) {
      bits[sb] = 2;
      bit_count += 2;
    }
  }
  for (int sb = 0; sb < SUBBANDS && bit_count < BITPOOL; sb++) {
    if (bits[sb] < MAX_BITS) {
      bits[sb]++;
      bit_count++;
    }
  }
}

static int bit_need(int scale_factor, int offset) {
  if (scale_factor == 0) return -5;
  const int loudness = scale_factor - offset;
  return loudness > 0 ? loudness / 2 : loudness;
}

static int32_t reconstruct(uint32_t level, int bit_count, int scale_factor) {
  const int shift = scale_factor + 1 + EXTRA_PRECISION_BITS;
  const uint64_t levels = (1u << bit_count) - 1;
  return (int32_t)(((((uint64_t)level << 1) | 1) << shift) / levels) - (1 << shift);
}

static void synthesise(struct voice_sbc_decoder *decoder, const int32_t samples[SUBBANDS],
  int16_t *pcm) {
  int32_t *history = decoder->history;
  int *offsets = decoder->offsets;
  for (int i = 0; i < 2 * SUBBANDS; i++) {
    if (--offsets[i] < 0) {
      offsets[i] = 159;
      memcpy(history + 160, history, 9 * sizeof *history);
    }
    int64_t mixed = 0;
    for (int sb = 0; sb < SUBBANDS; sb++) mixed += (int64_t)synthesis_matrix[i][sb] * samples[sb];
    history[offsets[i]] = (int32_t)(mixed >> STAGE_SHIFT);
  }
  for (int i = 0; i < SUBBANDS; i++) {
    const int even = offsets[i];
    const int odd = offsets[(i + SUBBANDS) & 0xf];
    int64_t total = 0;
    for (int tap = 0; tap < PROTO_TAPS; tap++) {
      total += (int64_t)history[even + 2 * tap] * proto_even[PROTO_TAPS * i + tap];
      total += (int64_t)history[odd + 2 * tap + 1] * proto_odd[PROTO_TAPS * i + tap];
    }
    pcm[i] = clamp16(total >> STAGE_SHIFT);
  }
}

static uint32_t read_bits(struct bit_reader *reader, int count) {
  uint32_t value = 0;
  for (int i = 0; i < count; i++, reader->position++) {
    const int bit = (reader->data[reader->position / 8] >> (7 - reader->position % 8)) & 1;
    value = (value << 1) | (uint32_t)bit;
  }
  return value;
}

static int16_t clamp16(int64_t sample) {
  if (sample > INT16_MAX) return INT16_MAX;
  if (sample < INT16_MIN) return INT16_MIN;
  return (int16_t)sample;
}
