#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include "game_sounds.h"
#include "sound_cues.h"
#include "sound_pack.h"

#define GAMES 6

static int failures;
static const char *const games[GAMES] = {"snake", "tennis", "bricks", "runner", "golf", "racer"};
static struct sound_pack *in_use;
static int pack_present = 1;
static int detailed = 1;
static int cues_on = 1;
static int american;
static int reads;

static void expect(int condition, const char *name) {
  if (condition) return;
  printf("FAIL %s\n", name);
  failures++;
}

static unsigned char *read_bank(const char *game, size_t *size) {
  char path[96];
  snprintf(path, sizeof path, "ui/art/sounds/%s.snd", game);
  FILE *file = fopen(path, "rb");
  if (!file) return NULL;
  fseek(file, 0, SEEK_END);
  const long length = ftell(file);
  fseek(file, 0, SEEK_SET);
  unsigned char *bytes = malloc((size_t)length);
  *size = bytes ? fread(bytes, 1, (size_t)length, file) : 0;
  fclose(file);
  return bytes;
}

static unsigned char *fake_read(const char *name, size_t *size) {
  reads++;
  char game[32] = "";
  if (sscanf(name, "sounds-%31[a-z].snd", game) != 1) return NULL;
  return read_bank(game, size);
}

static int fake_present(void) {
  return pack_present;
}

static int fake_detailed(void) {
  return detailed;
}

static int fake_cues_on(void) {
  return cues_on;
}

static int fake_american(void) {
  return american;
}

static struct sound_pack *fake_use(struct sound_pack *pack) {
  struct sound_pack *previous = in_use;
  in_use = pack;
  return previous;
}

static void put_u16(unsigned char *at, unsigned value) {
  at[0] = (unsigned char)value;
  at[1] = (unsigned char)(value >> 8);
}

static void put_u32(unsigned char *at, uint32_t value) {
  for (int i = 0; i < 4; i++) at[i] = (unsigned char)(value >> (8 * i));
}

static size_t small_bank(unsigned char *bank) {
  memset(bank, 0, 82);
  memcpy(bank, "FTSB", 4);
  put_u16(bank + 4, 1);
  put_u16(bank + 6, 2);
  put_u32(bank + 8, 24000);
  strcpy((char *)bank + 12, "hit");
  put_u32(bank + 12 + 24, 76);
  put_u32(bank + 12 + 28, 4);
  strcpy((char *)bank + 44, "v-nice");
  put_u32(bank + 44 + 24, 76);
  put_u32(bank + 44 + 28, 4);
  put_u16(bank + 76, 1000);
  return 82;
}

static void test_small_bank(void) {
  unsigned char bank[82];
  const size_t size = small_bank(bank);
  struct sound_pack *pack = sound_pack_parse(bank, size, SOUND_PACK_EFFECTS | SOUND_PACK_CUES);
  expect(pack && pack->count == 2, "a bank with two clips parses");
  expect(pack && pack->clips[0].rate == 24000 && pack->clips[0].length == 4,
    "a clip keeps its rate and length");
  int16_t decoded[4] = {0};
  if (pack) sound_pack_decode(&pack->clips[0], decoded);
  expect(decoded[0] == 1000, "the first sample is the stored start");
  expect(pack && pack->clips[0].adpcm && !pack->clips[0].samples,
    "a pack clip stays compressed in memory");
  expect(pack && sound_pack_effect(pack, "hit") == &pack->clips[0], "an effect is found by name");
  expect(pack && !sound_pack_effect(pack, "v-nice"), "a voice line is never an effect");
  sound_pack_free(pack);
  pack = sound_pack_parse(bank, size, SOUND_PACK_CUES);
  expect(pack && pack->count == 1 && !strcmp(pack->names[0], "v-nice"),
    "cues only skips the effects");
  sound_pack_free(pack);
  expect(!sound_pack_parse(bank, size, 0), "no parts wanted gives no pack");
  expect(!sound_pack_parse(bank, size - 1, SOUND_PACK_CUES), "a short clip is rejected");
  bank[0] = 'X';
  expect(!sound_pack_parse(bank, size, SOUND_PACK_CUES), "a wrong magic is rejected");
  small_bank(bank);
  put_u32(bank + 12 + 24, 0);
  expect(!sound_pack_parse(bank, size, SOUND_PACK_EFFECTS), "an offset inside the index fails");
  small_bank(bank);
  memset(bank + 12, 'a', 24);
  expect(!sound_pack_parse(bank, size, SOUND_PACK_EFFECTS), "an unended name fails");
  small_bank(bank);
  put_u32(bank + 12 + 28, 0x7fffffff);
  expect(!sound_pack_parse(bank, size, SOUND_PACK_EFFECTS), "a huge clip length fails");
  small_bank(bank);
  put_u16(bank + 6, 400);
  expect(!sound_pack_parse(bank, size, SOUND_PACK_EFFECTS), "a huge clip count fails");
  expect(!sound_pack_parse(NULL, 0, SOUND_PACK_EFFECTS), "no bytes gives no pack");
}

static void test_shipped_banks(void) {
  size_t largest = 0;
  for (int g = 0; g < GAMES; g++) {
    size_t size = 0;
    unsigned char *bytes = read_bank(games[g], &size);
    struct sound_pack *pack = sound_pack_parse(bytes, size, SOUND_PACK_EFFECTS | SOUND_PACK_CUES);
    char name[64];
    snprintf(name, sizeof name, "the %s bank parses", games[g]);
    expect(pack != NULL, name);
    if (pack && sound_pack_bytes(pack) > largest) largest = sound_pack_bytes(pack);
    for (int i = 0; pack && i < pack->count; i++) {
      const struct sound_clip *clip = &pack->clips[i];
      int16_t *samples = malloc(clip->length * sizeof samples[0]);
      sound_pack_decode(clip, samples);
      int peak = 0;
      for (uint32_t s = 0; s < clip->length; s++) {
        const int value = abs(samples[s]);
        if (value > peak) peak = value;
      }
      free(samples);
      snprintf(name, sizeof name, "%s %s stays under the effect ceiling", games[g], clip->name);
      expect(peak > 1000 && peak < 13000, name);
    }
    sound_pack_free(pack);
    free(bytes);
  }
  expect(largest > 0 && largest < 512u * 1024u, "every game keeps under 512 KB in memory");
}

static void test_cues(void) {
  struct sound_cues cues;
  sound_cues_reset(&cues);
  expect(sound_cues_pick(&cues, "v-birdie", 3, 1000, 2, 0) == 2, "the first take is random");
  expect(sound_cues_pick(&cues, "v-par", 3, 2000, 0, 0) < 0, "a second line waits for the gap");
  expect(sound_cues_pick(&cues, "c-clap", 2, 2000, 0, 0) == 0, "the crowd has its own gap");
  expect(sound_cues_pick(&cues, "v-par", 3, 1000 + SOUND_CUE_VOICE_GAP_MS, 0, 0) == 0,
    "a line plays once the gap passes");
  const int64_t later = 1000 + SOUND_CUE_VOICE_GAP_MS * 2;
  expect(sound_cues_pick(&cues, "v-birdie", 3, later, 0, 0) < 0, "a line waits for its cooldown");
  const int64_t cooled = 1000 + SOUND_CUE_VOICE_LINE_MS;
  for (uint32_t random = 0; random < 6; random++) {
    struct sound_cues copy = cues;
    expect(sound_cues_pick(&copy, "v-birdie", 3, cooled, random, 0) != 2,
      "a take never repeats at once");
  }
  int last = -1;
  int64_t now = 100000;
  for (int i = 0; i < 40; i++) {
    const int take = sound_cues_pick(&cues, "c-cheer", 2, now, (uint32_t)i * 7919u, 0);
    expect(take >= 0 && take != last, "two takes alternate");
    last = take;
    now += SOUND_CUE_CROWD_LINE_MS;
  }
  expect(sound_cues_pick(&cues, "v-one", 1, now, 5, 0) == 0, "one take always plays");
  expect(sound_cues_pick(&cues, "hit", 1, now + 99999, 5, 0) < 0, "an effect is not a cue");
  expect(sound_cues_pick(&cues, "v-none", 0, now + 99999, 5, 0) < 0, "a missing line is skipped");
  struct sound_cues busy;
  sound_cues_reset(&busy);
  expect(sound_cues_pick(&busy, "v-great-shot", 4, 5000, 0, 0) >= 0, "a small line plays");
  expect(sound_cues_pick(&busy, "v-birdie", 3, 5500, 0, 0) < 0, "a small line waits for the gap");
  expect(sound_cues_pick(&busy, "v-hole-in-one", 3, 5500, 0, 1) >= 0,
    "a big line skips the gap");
  expect(sound_cues_pick(&busy, "v-hole-in-one", 3, 6000, 0, 1) < 0,
    "a big line keeps its own cooldown");
  expect(sound_cue_slot_of("v-shield") == SOUND_CUE_ANNOUNCER, "v- lines use the announcer");
  expect(sound_cue_slot_of("c-roar") == SOUND_CUE_CROWD, "c- lines use the crowd slot");
}

static void test_waiting_lines(void) {
  expect(sound_cue_voice_due_ms(1000, 0) == 1000 + SOUND_CUE_VOICE_DELAY_MS,
    "a line waits a beat after the event");
  expect(sound_cue_voice_due_ms(1000, 900) == 1000 + 900 + SOUND_CUE_AFTER_EFFECT_MS,
    "a line waits for a long effect to end");
  expect(sound_cue_voice_due_ms(1000, 99999) ==
    1000 + SOUND_CUE_EFFECT_WAIT_MS + SOUND_CUE_AFTER_EFFECT_MS,
    "the wait for an effect is capped");
  struct sound_cues cues;
  sound_cues_reset(&cues);
  expect(!sound_cues_waiting(&cues) && sound_cues_take_due(&cues, 99999) < 0,
    "a fresh picker has nothing waiting");
  sound_cues_wait(&cues, 4, 1000, 0);
  expect(sound_cues_waiting(&cues), "the line waits");
  expect(sound_cues_take_due(&cues, 1000 + SOUND_CUE_VOICE_DELAY_MS - 1) < 0,
    "the line never plays on top of the event");
  expect(sound_cues_take_due(&cues, 1000 + SOUND_CUE_VOICE_DELAY_MS) == 4,
    "the line plays when due");
  expect(!sound_cues_waiting(&cues), "a played line stops waiting");
  sound_cues_wait(&cues, 5, 2000, 0);
  sound_cues_effect_started(&cues, 2010, 800);
  expect(sound_cues_take_due(&cues, 2000 + SOUND_CUE_VOICE_DELAY_MS) < 0,
    "an effect of the same event pushes the line back");
  expect(sound_cues_take_due(&cues, 2010 + 800 + SOUND_CUE_AFTER_EFFECT_MS) == 5,
    "the line follows the effect");
  sound_cues_wait(&cues, 6, 3000, 0);
  sound_cues_effect_started(&cues, 3000 + SOUND_CUE_SAME_EVENT_MS + 1, 800);
  expect(sound_cues_take_due(&cues, 3000 + SOUND_CUE_VOICE_DELAY_MS) == 6,
    "a later bounce never delays the line");
  sound_cues_wait(&cues, 7, 4000, 0);
  sound_cues_cancel(&cues);
  expect(sound_cues_take_due(&cues, 99999) < 0, "pause or exit cancels a waiting line");
  sound_cues_reset(&cues);
  const int first = sound_cues_pick(&cues, "v-great-shot", 3, 5000, 0, 0);
  sound_cues_wait(&cues, 10 + first, 5000, 0);
  expect(sound_cues_pick(&cues, "v-nice", 3, 5000 + SOUND_CUE_VOICE_GAP_MS, 0, 0) < 0,
    "the gap counts from when the line plays");
  const int big = sound_cues_pick(&cues, "v-hole-in-one", 3, 5100, 0, 1);
  sound_cues_wait(&cues, 20 + big, 5100, 0);
  expect(sound_cues_take_due(&cues, 5100 + SOUND_CUE_VOICE_DELAY_MS) == 20 + big,
    "a big line replaces the line still waiting");
}

static void test_loader(void) {
  const struct game_sounds_source source = {fake_present, fake_detailed, fake_cues_on,
    fake_american, fake_read, fake_use};
  game_sounds_set_source(&source);
  expect(game_sounds_load("golf") > 10 && in_use, "golf loads its sounds");
  expect(in_use && sound_pack_effect(in_use, "hit"), "detailed golf has its effects");
  int first = 0;
  expect(in_use && sound_pack_takes(in_use, "v-birdie", &first) == 3, "birdie has three takes");
  detailed = 0;
  game_sounds_load("tennis");
  expect(in_use && !sound_pack_effect(in_use, "hit"), "simple keeps the synth effects");
  expect(in_use && sound_pack_takes(in_use, "v-out", &first) == 3,
    "simple still has voice and crowd");
  cues_on = 0;
  reads = 0;
  expect(game_sounds_load("tennis") == 0 && !in_use && !reads,
    "simple with cues off reads nothing");
  detailed = 1;
  game_sounds_load("racer");
  expect(in_use && sound_pack_effect(in_use, "crash") && !sound_pack_takes(in_use, "v-lets-go",
    &first), "cues off keeps only the effects");
  game_sounds_load(NULL);
  expect(!in_use, "leaving a game frees its sounds");
  cues_on = 1;
  pack_present = 0;
  reads = 0;
  expect(game_sounds_load("snake") == 0 && !reads, "no pack falls back to synth sounds");
  pack_present = 1;
  expect(game_sounds_load("chess") == 0 && !in_use, "an unknown game has no sounds");
  expect(game_sounds_load("../golf") == 0, "a path is never a game");
  char name[32];
  expect(!game_sounds_file_name("golf", name, sizeof name) && !strcmp(name, "sounds-golf.snd"),
    "the pack file name follows the game");
  expect(game_sounds_parts(1, 0, 0) == SOUND_PACK_EFFECTS, "detailed alone gives effects");
  expect(game_sounds_parts(0, 1, 0) == SOUND_PACK_CUES, "cues alone give voice and crowd");
  expect(game_sounds_parts(0, 0, 1) == 0, "the American voice needs cues on");
  expect(game_sounds_parts(0, 1, 1) == (SOUND_PACK_CUES | SOUND_PACK_AMERICAN),
    "the American voice picks its own lines");
  american = 1;
  game_sounds_load("golf");
  int first_take = 0;
  expect(in_use && sound_pack_takes(in_use, "v-birdie", &first_take) == 3,
    "the American voice loads its lines under the same names");
  const int american_bytes = in_use ? (int)sound_pack_bytes(in_use) : 0;
  american = 0;
  game_sounds_load("golf");
  expect(in_use && (int)sound_pack_bytes(in_use) < american_bytes * 2,
    "only one voice loads at a time");
  game_sounds_load(NULL);
}

int main(void) {
  test_small_bank();
  test_shipped_banks();
  test_cues();
  test_waiting_lines();
  test_loader();
  if (failures) {
    printf("game_sounds_test: %d failures\n", failures);
    return 1;
  }
  printf("game_sounds_test: ok\n");
  return 0;
}
