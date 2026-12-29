#include <math.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <unistd.h>
#include "sound_decimator.h"
#include "sound_mix.h"

#define PI 3.14159265358979323846
#define MEGA_DRIVE_NTSC 223721u
#define MEGA_DRIVE_PAL 221681u
#define LEVEL 8000
#define SECOND_LIMIT 230000u
#define OUTPUT_FRAMES 800u
#define LOG_FILE_LIMIT 512

struct core_rate {
  const char *name;
  uint32_t rate;
  double pictures;
};

static const struct core_rate core_rates[] = {
  {"NES", 48000, 60.0998}, {"Game Boy", 48000, 59.7275}, {"Super Nintendo", 32044, 60.0988},
  {"Super Nintendo with MSU-1", 64089, 60.0988}, {"Game Boy Advance", 65536, 59.7275},
  {"Mega Drive NTSC", MEGA_DRIVE_NTSC, 59.94}, {"Mega Drive PAL", MEGA_DRIVE_PAL, 50},
  {"Sega 8-bit", 44100, 59.9227}, {"PlayStation", 44100, 60}, {"Atari 2600", 31400, 60},
};

static int failures;
static struct sound_ring ring;
static struct sound_decimator decimator;
static int16_t input[SECOND_LIMIT * 2];
static int16_t output[SECOND_LIMIT * 2];

static void test_rates(void);
static void test_levels(uint32_t rate);
static void test_smaller_factor(void);
static void test_block_sizes(void);
static void test_kept_state(void);
static void test_full_scale(void);
static void test_cores_through_the_mixer(void);
static void test_refused_rate_is_logged(void);
static void play_core(const struct core_rate *core);
static int log_lines_after(struct sound_mixer *mixer, uint32_t rate, int renders);
static double level_of(uint32_t rate, double hertz);
static void write_tone(uint32_t rate, double hertz);
static double decibels(double level);
static void fresh(uint32_t rate);
static void expect(int condition, const char *test, const char *name);

int main(void) {
  test_rates();
  test_levels(MEGA_DRIVE_NTSC);
  test_levels(MEGA_DRIVE_PAL);
  test_smaller_factor();
  test_block_sizes();
  test_kept_state();
  test_full_scale();
  test_cores_through_the_mixer();
  test_refused_rate_is_logged();
  if (failures) printf("game_rates_test: %d failures\n", failures);
  else printf("game_rates_test: ok\n");
  return failures != 0;
}

static void test_rates(void) {
  expect(sound_decimator_set_rate(&decimator, MEGA_DRIVE_NTSC) == 55930, "rates", "NTSC");
  expect(sound_decimator_set_rate(&decimator, MEGA_DRIVE_PAL) == 55420, "rates", "PAL");
  expect(sound_decimator_set_rate(&decimator, 96000) == 96000, "rates", "the limit stays");
  expect(sound_decimator_set_rate(&decimator, 96001) == 48001, "rates", "above the limit halves");
  expect(sound_decimator_set_rate(&decimator, 0) == 0, "rates", "no rate stays none");
}

static void test_levels(uint32_t rate) {
  char test[32];
  snprintf(test, sizeof test, "levels at %u", rate);
  expect(fabs(decibels(level_of(rate, 1000))) < 1, test, "1 kHz stays");
  expect(fabs(decibels(level_of(rate, 10000))) < 1, test, "10 kHz stays");
  expect(decibels(level_of(rate, 40000)) < -40, test, "40 kHz goes");
  expect(decibels(level_of(rate, 57000)) < -40, test, "57 kHz does not fold back");
}

static void test_smaller_factor(void) {
  expect(fabs(decibels(level_of(192000, 20000))) < 1, "half of 192 kHz", "20 kHz stays");
  expect(decibels(level_of(192000, 57000)) < -40, "half of 192 kHz", "57 kHz does not fold back");
}

static void test_block_sizes(void) {
  static int16_t in_pieces[SECOND_LIMIT * 2];
  write_tone(MEGA_DRIVE_NTSC, 3000);
  fresh(MEGA_DRIVE_NTSC);
  const uint32_t whole = sound_decimator_run(&decimator, input, MEGA_DRIVE_NTSC, output);
  fresh(MEGA_DRIVE_NTSC);
  uint32_t made = 0;
  for (uint32_t at = 0, piece = 1; at < MEGA_DRIVE_NTSC; at += piece, piece = piece % 997 + 1) {
    if (piece > MEGA_DRIVE_NTSC - at) piece = MEGA_DRIVE_NTSC - at;
    made += sound_decimator_run(&decimator, input + at * 2, piece, in_pieces + made * 2);
  }
  expect(whole == MEGA_DRIVE_NTSC / 4 && made == whole, "blocks", "one frame of every four");
  expect(!memcmp(output, in_pieces, whole * 4), "blocks", "any block size gives the same sound");
}

static void test_kept_state(void) {
  fresh(MEGA_DRIVE_NTSC);
  for (uint32_t i = 0; i < 4000 * 2; i++) input[i] = LEVEL;
  sound_decimator_run(&decimator, input, 2001, output);
  sound_decimator_set_rate(&decimator, MEGA_DRIVE_PAL);
  const uint32_t made = sound_decimator_run(&decimator, input, 2001, output);
  int smooth = 1;
  for (uint32_t i = 0; i < made * 2; i++) smooth &= abs(output[i] - LEVEL) < LEVEL / 200;
  expect(smooth, "state", "a change between NTSC and PAL makes no click");
}

static void test_full_scale(void) {
  fresh(MEGA_DRIVE_NTSC);
  for (uint32_t i = 0; i < 20000; i++) {
    input[i * 2] = i / 100 % 2 ? 32767 : -32768;
    input[i * 2 + 1] = (int16_t)-(input[i * 2] + 1);
  }
  const uint32_t made = sound_decimator_run(&decimator, input, 20000, output);
  int same_sign = 1;
  for (uint32_t i = 0; i < made; i++) {
    const uint32_t middle = i * 4 + 3 - 32;
    const uint32_t into = middle % 100;
    if (i < 32 || into < 40 || into > 60) continue;
    same_sign &= (output[i * 2] > 0) == (input[middle * 2] > 0);
  }
  expect(same_sign, "full scale", "loud sound does not wrap round");
}

static void test_cores_through_the_mixer(void) {
  for (size_t i = 0; i < sizeof core_rates / sizeof core_rates[0]; i++) play_core(&core_rates[i]);
}

static void test_refused_rate_is_logged(void) {
  struct sound_mixer mixer = {0};
  sound_ring_reset(&ring);
  sound_mixer_attach(&mixer, &ring);
  expect(!log_lines_after(&mixer, 0, 5), "log", "no line before the game gives a rate");
  expect(!log_lines_after(&mixer, 48000, 5), "log", "no line for a rate that plays");
  expect(log_lines_after(&mixer, MEGA_DRIVE_NTSC, 5) == 1, "log", "one line for a refused rate");
  expect(log_lines_after(&mixer, 100, 5) == 1, "log", "one line for another refused rate");
  sound_mixer_attach(&mixer, &ring);
  expect(log_lines_after(&mixer, 100, 5) == 1, "log", "one line again for the next game");
}

static void play_core(const struct core_rate *core) {
  struct sound_mixer mixer = {0};
  int16_t heard[OUTPUT_FRAMES * 2];
  sound_ring_reset(&ring);
  sound_mixer_attach(&mixer, &ring);
  fresh(core->rate);
  ring.rate = sound_decimator_set_rate(&decimator, core->rate);
  write_tone(core->rate, 1000);
  double sent = 0;
  double wanted = 0;
  double energy = 0;
  uint32_t measured = 0;
  for (int block = 0; block < 60 * 60; block++) {
    for (wanted += core->pictures / 60; wanted >= 1; wanted--) {
      const double due = sent + core->rate / core->pictures;
      const uint32_t frames = (uint32_t)due - (uint32_t)sent;
      sent = due;
      sound_ring_write(&ring, output, sound_decimator_run(&decimator, input, frames, output));
    }
    sound_mixer_render(&mixer, heard, OUTPUT_FRAMES);
    if (block < 60) mixer.stream.underruns = 0;
    for (uint32_t i = 0; block >= 60 && i < OUTPUT_FRAMES; i++, measured++) {
      energy += (double)heard[i * 2] * heard[i * 2];
    }
  }
  expect(sound_ring_rate(&ring) > 0, core->name, "the mixer takes the rate");
  expect(sqrt(energy / measured) > LEVEL / 8.0, core->name, "the sound is heard");
  expect(!mixer.stream.underruns, core->name, "no gap in a minute");
  expect(!mixer.stream.drops, core->name, "no drop in a minute");
}

static int log_lines_after(struct sound_mixer *mixer, uint32_t rate, int renders) {
  FILE *log = tmpfile();
  fflush(stdout);
  const int real = dup(STDOUT_FILENO);
  dup2(fileno(log), STDOUT_FILENO);
  ring.rate = rate;
  for (int i = 0; i < renders; i++) sound_mixer_render(mixer, output, 256);
  fflush(stdout);
  dup2(real, STDOUT_FILENO);
  close(real);
  rewind(log);
  char line[LOG_FILE_LIMIT];
  int lines = 0;
  while (fgets(line, sizeof line, log)) lines += strstr(line, "GAME_RATE_REFUSED RATE=") != NULL;
  fclose(log);
  return lines;
}

static double level_of(uint32_t rate, double hertz) {
  fresh(rate);
  write_tone(rate, hertz);
  const uint32_t made = sound_decimator_run(&decimator, input, rate, output);
  double energy = 0;
  for (uint32_t i = 100; i < made; i++) energy += (double)output[i * 2] * output[i * 2];
  return sqrt(energy / (made - 100) * 2) / LEVEL;
}

static void write_tone(uint32_t rate, double hertz) {
  for (uint32_t i = 0; i < rate; i++) {
    input[i * 2] = (int16_t)lrint(LEVEL * sin(2 * PI * hertz * i / rate));
    input[i * 2 + 1] = input[i * 2];
  }
}

static double decibels(double level) {
  return 20 * log10(level > 0 ? level : 1e-9);
}

static void fresh(uint32_t rate) {
  memset(&decimator, 0, sizeof decimator);
  sound_decimator_set_rate(&decimator, rate);
}

static void expect(int condition, const char *test, const char *name) {
  if (condition) return;
  printf("FAIL %s: %s\n", test, name);
  failures++;
}
