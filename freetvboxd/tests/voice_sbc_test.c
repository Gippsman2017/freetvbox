#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include "sha256.h"
#include "voice_sbc.h"

#define REPORTS_PATH "freetvboxd/tests/fixtures/voice-abc.reports"
#define REPORT_COUNT 1044
#define FRAME_COUNT (REPORT_COUNT / 2)
#define SAMPLE_COUNT (FRAME_COUNT * VOICE_SBC_FRAME_SAMPLES)
#define PCM_SHA256 "2a7ebc92ef7118c77bb66f3052887367ad346afb86326e4d4182d2083c9fc1a2"
#define WINDOW_SAMPLES (VOICE_SBC_SAMPLE_RATE / 20)
#define SILENCE_POWER (100.0 * 100.0)
#define SPEECH_POWER (2000.0 * 2000.0)

static int failures;
static uint8_t reports[REPORT_COUNT][VOICE_SBC_REPORT_BYTES];
static int16_t pcm[SAMPLE_COUNT];

static void test_capture_decodes_to_reference_pcm(void);
static void test_capture_has_three_syllables(void);
static void test_corrupt_frame_is_rejected(void);
static void test_out_of_sequence_half_is_rejected(void);
static void load_reports(void);
static int decode_all(void);
static double window_power(int start);
static void expect(int condition, const char *test, const char *what);

int main(void) {
  load_reports();
  test_capture_decodes_to_reference_pcm();
  test_capture_has_three_syllables();
  test_corrupt_frame_is_rejected();
  test_out_of_sequence_half_is_rejected();
  if (failures) {
    printf("voice_sbc_test: %d failure%s\n", failures, failures == 1 ? "" : "s");
    return 1;
  }
  printf("voice_sbc_test: all passed\n");
  return 0;
}

static void test_capture_decodes_to_reference_pcm(void) {
  const char *test = "capture decodes to reference PCM";
  expect(decode_all() == SAMPLE_COUNT, test, "every frame decodes");
  uint8_t little_endian[2 * SAMPLE_COUNT];
  for (int i = 0; i < SAMPLE_COUNT; i++) {
    little_endian[2 * i] = (uint8_t)(pcm[i] & 0xff);
    little_endian[2 * i + 1] = (uint8_t)((uint16_t)pcm[i] >> 8);
  }
  struct sha256 hash;
  uint8_t digest[SHA256_BYTES];
  char hex[2 * SHA256_BYTES + 1];
  sha256_start(&hash);
  sha256_add(&hash, little_endian, sizeof little_endian);
  sha256_finish(&hash, digest);
  sha256_hex(digest, hex);
  expect(strcmp(hex, PCM_SHA256) == 0, test, "PCM matches the ffmpeg SBC decode");
}

static void test_capture_has_three_syllables(void) {
  const char *test = "capture has three syllables";
  decode_all();
  int syllables = 0;
  int loud = 0;
  int quiet_windows = 0;
  for (int start = 0; start + WINDOW_SAMPLES <= SAMPLE_COUNT; start += WINDOW_SAMPLES) {
    const double power = window_power(start);
    if (power < SILENCE_POWER) quiet_windows++;
    if (!loud && power > SPEECH_POWER) syllables++;
    if (power > SPEECH_POWER) loud = 1;
    else if (power < SILENCE_POWER) loud = 0;
  }
  expect(syllables == 3, test, "speech bursts for A, B, C");
  expect(quiet_windows > 30, test, "silence before and between words");
}

static void test_corrupt_frame_is_rejected(void) {
  const char *test = "corrupt frame is rejected";
  struct voice_sbc_decoder decoder;
  int16_t out[VOICE_SBC_FRAME_SAMPLES];
  uint8_t first[VOICE_SBC_REPORT_BYTES];
  memcpy(first, reports[0], sizeof first);
  first[6] ^= 0x10;
  voice_sbc_start(&decoder);
  expect(voice_sbc_report(&decoder, first, VOICE_SBC_REPORT_BYTES, out) == 0, test,
    "first half waits");
  expect(voice_sbc_report(&decoder, reports[1], VOICE_SBC_REPORT_BYTES, out) == VOICE_SBC_BAD_FRAME,
    test, "scale factor flip fails CRC");
}

static void test_out_of_sequence_half_is_rejected(void) {
  const char *test = "out of sequence half is rejected";
  struct voice_sbc_decoder decoder;
  int16_t out[VOICE_SBC_FRAME_SAMPLES];
  voice_sbc_start(&decoder);
  voice_sbc_report(&decoder, reports[0], VOICE_SBC_REPORT_BYTES, out);
  expect(voice_sbc_report(&decoder, reports[3], VOICE_SBC_REPORT_BYTES, out) == VOICE_SBC_BAD_FRAME,
    test, "second half of the next frame fails");
  expect(voice_sbc_report(&decoder, reports[1], VOICE_SBC_REPORT_BYTES, out) == VOICE_SBC_BAD_FRAME,
    test, "orphan second half fails");
  const uint8_t keys[3] = {0x01, 0x44, 0x00};
  expect(voice_sbc_report(&decoder, keys, sizeof keys, out) == 0, test, "key report ignored");
}

static void load_reports(void) {
  FILE *file = fopen(REPORTS_PATH, "rb");
  if (!file || fread(reports, sizeof reports, 1, file) != 1) {
    printf("voice_sbc_test: cannot read %s\n", REPORTS_PATH);
    exit(1);
  }
  fclose(file);
}

static int decode_all(void) {
  struct voice_sbc_decoder decoder;
  int samples = 0;
  voice_sbc_start(&decoder);
  for (int i = 0; i < REPORT_COUNT; i++) {
    const int decoded = voice_sbc_report(&decoder, reports[i], VOICE_SBC_REPORT_BYTES,
      pcm + samples);
    if (decoded > 0) samples += decoded;
  }
  return samples;
}

static double window_power(int start) {
  double sum = 0;
  for (int i = start; i < start + WINDOW_SAMPLES; i++) sum += (double)pcm[i] * pcm[i];
  return sum / WINDOW_SAMPLES;
}

static void expect(int condition, const char *test, const char *what) {
  if (condition) return;
  failures++;
  printf("FAIL %s: %s\n", test, what);
}
