#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include "sound_pack.h"
#include "ui_kids_intro_motion.h"

#define BANK "freetvboxd/sounds/kids-intros.snd"
#define BANK_LIMIT (1200 * 1000)
#define RATE 48000
#define QUIET 40
#define PEAK_LIMIT 8600
#define PEAK_LEAST 5000

static int failures;
static unsigned char bank[BANK_LIMIT];
static size_t bank_size;

static struct sound_pack *read_bank(void);
static void test_clip(const struct sound_pack *pack, int animation);
static int loudest(const int16_t *samples, uint32_t from, uint32_t to);
static void expect(int condition, const char *test, const char *what);

int main(void) {
  struct sound_pack *pack = read_bank();
  expect(pack != NULL, "bank", "the bank is read");
  if (!pack) return 1;
  expect(pack->count == ui_kids_intro_count(), "bank", "each clip has an intro");
  for (int i = 0; i < ui_kids_intro_count(); i++) test_clip(pack, i);
  struct sound_clip none;
  expect(!sound_pack_find(bank, bank_size, "peekaboo", &none) &&
    !sound_pack_find(bank, 40, "kite", &none) && !sound_pack_find(NULL, 0, "kite", &none), "bank",
    "an unknown name or a damaged bank gives no clip");
  sound_pack_free(pack);
  if (!failures) printf("kids intro sounds: all tests passed\n");
  return failures != 0;
}

static struct sound_pack *read_bank(void) {
  FILE *file = fopen(BANK, "rb");
  if (!file) return NULL;
  bank_size = fread(bank, 1, sizeof bank, file);
  fclose(file);
  expect(bank_size < sizeof bank, "bank", "the bank is under 1.2 MB");
  return sound_pack_parse(bank, bank_size, SOUND_PACK_EFFECTS);
}

static void test_clip(const struct sound_pack *pack, int animation) {
  const char *name = ui_kids_intro_name(animation);
  const struct sound_clip *clip = sound_pack_effect(pack, name);
  expect(clip != NULL, name, "the intro has a clip");
  if (!clip) return;
  expect(clip->rate == RATE, name, "the rate is 48 kHz");
  struct sound_clip found;
  expect(sound_pack_find(bank, bank_size, name, &found) && found.length == clip->length &&
    found.rate == RATE && !memcmp(found.adpcm, clip->adpcm, sound_adpcm_bytes(found.length)),
    name, "the clip is found in the bank with no copy");
  const uint32_t name_gone = (uint32_t)ui_kids_intro_blank_ms(animation) * (RATE / 1000);
  expect(clip->length > name_gone, name, "the last note rings past the word");
  int16_t *samples = malloc(clip->length * sizeof samples[0]);
  if (!samples) exit(1);
  sound_pack_decode(clip, samples);
  const int peak = loudest(samples, 0, clip->length);
  expect(peak > PEAK_LEAST && peak < PEAK_LIMIT, name, "the level fits the game sounds");
  expect(loudest(samples, 0, RATE / 50) < QUIET, name, "it starts from silence");
  expect(loudest(samples, clip->length - RATE / 100, clip->length) < QUIET, name,
    "it ends in silence");
  free(samples);
}

static int loudest(const int16_t *samples, uint32_t from, uint32_t to) {
  int most = 0;
  for (uint32_t i = from; i < to; i++) if (abs(samples[i]) > most) most = abs(samples[i]);
  return most;
}

static void expect(int condition, const char *test, const char *what) {
  if (condition) return;
  fprintf(stderr, "%s: %s\n", test, what);
  failures++;
}
