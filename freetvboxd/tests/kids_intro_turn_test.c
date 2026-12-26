#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <unistd.h>
#include "durable_save.h"
#include "kids_intro_speed.h"
#include "kids_intro_turn.h"
#include "ui_kids_intro_motion.h"

#define ROUNDS 400

static int failures;
static char path[128];

static void expect(int condition, const char *test, const char *what);
static void test_rounds(int count);
static void test_order_is_mixed(void);
static void test_set_that_grows(void);
static void test_one_animation(void);
static void test_restarts(void);
static void test_damaged_file(void);
static void test_animation_that_is_gone(void);
static void test_speed_report(void);
static void write_file(const char *text);
static void read_file(char *text, size_t size);
static uint32_t chance(void);

int main(void) {
  snprintf(path, sizeof path, "/tmp/kids_intro_turn_test.%d", (int)getpid());
  for (int count = 2; count <= KIDS_INTRO_LIMIT; count += count < 12 ? 1 : 13) test_rounds(count);
  test_order_is_mixed();
  test_set_that_grows();
  test_one_animation();
  test_restarts();
  test_damaged_file();
  test_animation_that_is_gone();
  test_speed_report();
  unlink(path);
  if (!failures) printf("kids intro turn: all tests passed\n");
  return failures != 0;
}

static void test_rounds(int count) {
  struct kids_intro_turns turns = {.last = -1};
  int last = -1;
  for (int round = 0; round < ROUNDS; round++) {
    uint64_t seen = 0;
    for (int i = 0; i < count; i++) {
      const int next = kids_intro_pick(&turns, count, chance());
      expect(next >= 0 && next < count, "rounds", "the number is in the set");
      expect(next != last, "rounds", "never the same one twice in a row");
      expect(!(seen >> next & 1), "rounds", "each one plays once before any comes again");
      seen |= (uint64_t)1 << next;
      last = next;
    }
  }
}

static void test_order_is_mixed(void) {
  int firsts[5] = {0};
  for (int i = 0; i < 500; i++) {
    struct kids_intro_turns turns = {.last = -1};
    firsts[kids_intro_pick(&turns, 5, chance())]++;
  }
  for (int i = 0; i < 5; i++) expect(firsts[i] > 40, "mixed", "each one can be the first");
}

static void test_set_that_grows(void) {
  struct kids_intro_turns turns = {.last = -1};
  for (int i = 0; i < 5; i++) kids_intro_pick(&turns, 5, chance());
  const int last = turns.last;
  uint64_t fresh = 0;
  for (int i = 0; i < 4; i++) {
    const int next = kids_intro_pick(&turns, 9, chance());
    expect(next >= 5 && next != last, "growth", "the new ones play first after an update");
    fresh |= (uint64_t)1 << next;
  }
  expect(fresh == 0x1e0, "growth", "each new one plays once");
}

static void test_one_animation(void) {
  struct kids_intro_turns turns = {.last = 0, .played = 1};
  expect(kids_intro_pick(&turns, 1, 7) == 0, "one", "a set of one plays that one");
}

static void test_restarts(void) {
  unlink(path);
  const int count = ui_kids_intro_count();
  int last = -1;
  for (int round = 0; round < 6; round++) {
    uint64_t seen = 0;
    for (int i = 0; i < count; i++) {
      kids_intro_turn_load(path);
      const int next = kids_intro_turn_next();
      durable_save_flush();
      expect(next != last, "restarts", "never the same one twice over a restart");
      expect(!(seen >> next & 1), "restarts", "a restart keeps the round");
      seen |= (uint64_t)1 << next;
      last = next;
    }
  }
}

static void test_damaged_file(void) {
  static const char *const texts[] = {"", "last=", "last=peekaboo\nplayed=peekaboo\n",
    "\n\n\nplayed\nlast=leapfrog", "last=last=last=last=last=last=last=last=last=last=last=last=x",
    "played=wobbly-tower\nplayed=leapfrog\nplayed=seesaw\n"};
  for (size_t i = 0; i < sizeof texts / sizeof texts[0]; i++) {
    durable_save_flush();
    write_file(texts[i]);
    kids_intro_turn_load(path);
    const int next = kids_intro_turn_next();
    expect(next >= 0 && next < ui_kids_intro_count(), "damaged", "it still gives an animation");
    expect(i != 3 || next != ui_kids_intro_named("leapfrog"), "damaged", "the last one is known");
  }
  durable_save_flush();
}

static void test_animation_that_is_gone(void) {
  const int wanted = ui_kids_intro_named("leapfrog");
  char text[512] = "last=pass-the-parcel\nplayed=pass-the-parcel\n";
  char saved[512] = "";
  for (int i = 0; i < ui_kids_intro_count(); i++) {
    if (i == wanted) continue;
    strcat(strcat(strcat(text, "played="), ui_kids_intro_name(i)), "\n");
  }
  durable_save_flush();
  write_file(text);
  kids_intro_turn_load(path);
  expect(kids_intro_turn_next() == wanted, "gone", "the rest of the round still plays");
  durable_save_flush();
  read_file(saved, sizeof saved);
  expect(strstr(saved, "last=leapfrog") && !strstr(saved, "pass-the-parcel"), "gone",
    "the next save leaves out its name");
}

static void test_speed_report(void) {
  static struct kids_intro_speed speed;
  char line[512];
  expect(!kids_intro_speed_summary(&speed, line, sizeof line), "speed", "no frames give no line");
  for (int i = 0; i < 600; i++) {
    kids_intro_speed_note(&speed, "leapfrog", i * 20, (struct kids_intro_cost){1000,
      i == 7 ? 21000 : 5000, 2000});
  }
  expect(speed.count == KIDS_INTRO_SPEED_FRAMES, "speed", "the list has a limit");
  expect(kids_intro_speed_summary(&speed, line, sizeof line) &&
    strstr(line, "NAME=leapfrog FRAMES=512 MEAN_US=8031 LONGEST_US=24000 OVER_20_MS=1 "
    "LONGEST_AT_MS=140 "), "speed", "the line has the mean, the longest and the slow frames");
  int from = 0;
  int lines = 0;
  while (from < speed.count) {
    const int next = kids_intro_speed_frames(&speed, from, line, sizeof line);
    expect(next > from && strlen(line) < sizeof line - 1, "speed", "each line adds frames");
    from = next;
    lines++;
  }
  expect(lines > 1 && lines < 40, "speed", "the frames fit in a few lines");
}

static void write_file(const char *text) {
  FILE *file = fopen(path, "w");
  if (!file) exit(1);
  fputs(text, file);
  fclose(file);
}

static void read_file(char *text, size_t size) {
  FILE *file = fopen(path, "r");
  if (!file) exit(1);
  text[fread(text, 1, size - 1, file)] = 0;
  fclose(file);
}

static uint32_t chance(void) {
  static uint32_t seed = 20261223;
  seed = seed * 1664525 + 1013904223;
  return seed >> 7;
}

static void expect(int condition, const char *test, const char *what) {
  if (condition) return;
  fprintf(stderr, "%s: %s\n", test, what);
  failures++;
}
