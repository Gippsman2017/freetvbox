#include <pthread.h>
#include <stdio.h>
#include <string.h>
#include "durable_save.h"
#include "kids_intro_turn.h"
#include "monotonic.h"
#include "ui_kids_intro_motion.h"

#define NAME_LINE 64
#define LAST_KEY "last="
#define PLAYED_KEY "played="
#define SPREAD 2654435761U

static pthread_mutex_t turn_lock = PTHREAD_MUTEX_INITIALIZER;
static const char *turn_path;
static struct kids_intro_turns turns = {.last = -1};

static uint64_t bit_of(int animation);
static int waiting(const struct kids_intro_turns *from, int count);
static int may_play(const struct kids_intro_turns *from, int animation);
static int known_name(const char *line, const char *key);
static void fill_turns(FILE *file);

int kids_intro_pick(struct kids_intro_turns *from, int count, uint32_t chance) {
  if (count > KIDS_INTRO_LIMIT) count = KIDS_INTRO_LIMIT;
  if (count <= 1) return 0;
  if (!waiting(from, count)) from->played = 0;
  int skip = (int)(chance % (uint32_t)waiting(from, count));
  int picked = 0;
  while (!may_play(from, picked) || skip--) picked++;
  from->played |= bit_of(picked);
  from->last = picked;
  return picked;
}

void kids_intro_turn_load(const char *path) {
  struct kids_intro_turns read = {.last = -1};
  char line[NAME_LINE];
  FILE *file = fopen(path, "r");
  while (file && fgets(line, sizeof line, file)) {
    line[strcspn(line, "\r\n")] = 0;
    const int last = known_name(line, LAST_KEY);
    const int played = known_name(line, PLAYED_KEY);
    if (last >= 0) read.last = last;
    if (played >= 0) read.played |= bit_of(played);
  }
  if (file) fclose(file);
  pthread_mutex_lock(&turn_lock);
  turn_path = path;
  turns = read;
  pthread_mutex_unlock(&turn_lock);
}

int kids_intro_turn_next(void) {
  const uint32_t chance = (uint32_t)monotonic_us() * SPREAD >> 8;
  pthread_mutex_lock(&turn_lock);
  const int picked = kids_intro_pick(&turns, ui_kids_intro_count(), chance);
  pthread_mutex_unlock(&turn_lock);
  if (turn_path) durable_save_later(turn_path, fill_turns, 0);
  return picked;
}

static uint64_t bit_of(int animation) {
  return (uint64_t)1 << animation;
}

static int waiting(const struct kids_intro_turns *from, int count) {
  int found = 0;
  for (int i = 0; i < count; i++) found += may_play(from, i);
  return found;
}

static int may_play(const struct kids_intro_turns *from, int animation) {
  return animation != from->last && !(from->played & bit_of(animation));
}

static int known_name(const char *line, const char *key) {
  const size_t length = strlen(key);
  return strncmp(line, key, length) ? -1 : ui_kids_intro_named(line + length);
}

static void fill_turns(FILE *file) {
  pthread_mutex_lock(&turn_lock);
  const struct kids_intro_turns now = turns;
  pthread_mutex_unlock(&turn_lock);
  if (now.last >= 0) fprintf(file, LAST_KEY "%s\n", ui_kids_intro_name(now.last));
  for (int i = 0; i < ui_kids_intro_count(); i++) {
    if (now.played & bit_of(i)) fprintf(file, PLAYED_KEY "%s\n", ui_kids_intro_name(i));
  }
}
