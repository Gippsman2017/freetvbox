#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <time.h>
#include <unistd.h>
#include "durable_save.h"

#define BURST_DELAY_MS 300
#define BURST_GAP_MS 100
#define BURST_PRESSES 5
#define WAIT_LIMIT_MS 3000
#define LONG_DELAY_MS 60000

static int failures;
static int volume_level;
static int volume_fills;
static int score;
static int score_fills;

static void test_burst_writes_once_with_the_last_value(const char *folder);
static void test_flush_writes_at_once(const char *folder);
static void test_soon_writes_without_the_delay(const char *folder);
static void test_paths_save_apart(const char *folder);
static void test_full_slots_never_write_on_the_caller(const char *folder);
static void fill_volume(FILE *file);
static void fill_score(FILE *file);
static int wait_for_text(const char *path, const char *text);
static void write_text(const char *path, const char *text);
static void read_text(const char *path, char *text, size_t size);
static int text_is(const char *path, const char *text);
static void pause_ms(int ms);
static void expect(int condition, const char *test, const char *what);

int main(void) {
  char folder[] = "/tmp/durable_save_test.XXXXXX";
  if (!mkdtemp(folder)) return 1;
  test_burst_writes_once_with_the_last_value(folder);
  test_flush_writes_at_once(folder);
  test_soon_writes_without_the_delay(folder);
  test_paths_save_apart(folder);
  test_full_slots_never_write_on_the_caller(folder);
  if (failures) {
    printf("durable_save_test: %d failure%s\n", failures, failures == 1 ? "" : "s");
    return 1;
  }
  printf("durable_save_test: all passed\n");
  return 0;
}

static void test_burst_writes_once_with_the_last_value(const char *folder) {
  const char *test = "burst";
  char path[256];
  snprintf(path, sizeof path, "%s/volume", folder);
  write_text(path, "50\n");
  volume_fills = 0;
  int unchanged = 1;
  for (int press = 1; press <= BURST_PRESSES; press++) {
    volume_level = 50 + press * 5;
    durable_save_later(path, fill_volume, BURST_DELAY_MS);
    unchanged = unchanged && text_is(path, "50\n");
    pause_ms(BURST_GAP_MS);
  }
  expect(unchanged, test, "the file stays unchanged while keys repeat");
  expect(volume_fills == 0, test, "no write during the burst");
  expect(wait_for_text(path, "75\n"), test, "the last value is written after the delay");
  pause_ms(BURST_DELAY_MS);
  expect(volume_fills == 1, test, "the burst writes once");
}

static void test_flush_writes_at_once(const char *folder) {
  const char *test = "flush";
  char path[256];
  snprintf(path, sizeof path, "%s/volume-flush", folder);
  write_text(path, "50\n");
  volume_fills = 0;
  volume_level = 30;
  durable_save_later(path, fill_volume, LONG_DELAY_MS);
  expect(text_is(path, "50\n"), test, "the file waits for the delay");
  durable_save_flush();
  expect(text_is(path, "30\n"), test, "flush writes the pending value");
  expect(volume_fills == 1, test, "flush writes once");
  durable_save_flush();
  expect(volume_fills == 1, test, "a second flush has nothing to write");
}

static void test_soon_writes_without_the_delay(const char *folder) {
  const char *test = "soon";
  char path[256];
  snprintf(path, sizeof path, "%s/volume-soon", folder);
  volume_level = 40;
  durable_save_later(path, fill_volume, LONG_DELAY_MS);
  durable_save_soon();
  expect(wait_for_text(path, "40\n"), test, "standby writes without the delay");
}

static void test_paths_save_apart(const char *folder) {
  const char *test = "paths";
  char volume_path[256], score_path[256];
  snprintf(volume_path, sizeof volume_path, "%s/volume-pair", folder);
  snprintf(score_path, sizeof score_path, "%s/scores.txt", folder);
  volume_level = 20;
  score = 900;
  score_fills = 0;
  durable_save_later(volume_path, fill_volume, LONG_DELAY_MS);
  durable_save_later(score_path, fill_score, LONG_DELAY_MS);
  durable_save_flush();
  expect(text_is(volume_path, "20\n"), test, "volume is written");
  expect(text_is(score_path, "score=900\n"), test, "scores are written");
  expect(score_fills == 1, test, "each path writes once");
}

static void test_full_slots_never_write_on_the_caller(const char *folder) {
  const char *test = "full slots";
  char paths[DURABLE_SAVE_SLOTS + 1][256];
  volume_level = 7;
  for (int i = 0; i <= DURABLE_SAVE_SLOTS; i++) {
    snprintf(paths[i], sizeof paths[i], "%s/slot-%d", folder, i);
    durable_save_later(paths[i], fill_volume, LONG_DELAY_MS);
  }
  expect(!text_is(paths[DURABLE_SAVE_SLOTS], "7\n"), test, "the extra save is not written inline");
  durable_save_flush();
  expect(text_is(paths[0], "7\n"), test, "the queued saves are written on flush");
  expect(text_is(paths[DURABLE_SAVE_SLOTS - 1], "7\n"), test, "the last queued save is written");
}

static void fill_volume(FILE *file) {
  volume_fills++;
  fprintf(file, "%d\n", volume_level);
}

static void fill_score(FILE *file) {
  score_fills++;
  fprintf(file, "score=%d\n", score);
}

static int wait_for_text(const char *path, const char *text) {
  for (int waited = 0; waited < WAIT_LIMIT_MS; waited += 20) {
    if (text_is(path, text)) return 1;
    pause_ms(20);
  }
  return 0;
}

static void write_text(const char *path, const char *text) {
  FILE *file = fopen(path, "w");
  if (!file) return;
  fputs(text, file);
  fclose(file);
}

static void read_text(const char *path, char *text, size_t size) {
  text[0] = 0;
  FILE *file = fopen(path, "r");
  if (!file) return;
  const size_t got = fread(text, 1, size - 1, file);
  text[got] = 0;
  fclose(file);
}

static int text_is(const char *path, const char *text) {
  char found[64];
  read_text(path, found, sizeof found);
  return !strcmp(found, text);
}

static void pause_ms(int ms) {
  struct timespec wait = {ms / 1000, (ms % 1000) * 1000000L};
  nanosleep(&wait, NULL);
}

static void expect(int condition, const char *test, const char *what) {
  if (condition) return;
  failures++;
  printf("FAIL %s: %s\n", test, what);
}
