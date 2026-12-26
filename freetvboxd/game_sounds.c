#include "game_sounds.h"

#include <pthread.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

static struct game_sounds_source source;
static pthread_mutex_t lock = PTHREAD_MUTEX_INITIALIZER;
static pthread_cond_t wake = PTHREAD_COND_INITIALIZER;
static char wanted[GAME_SOUNDS_NAME_TEXT];
static unsigned wanted_generation;
static unsigned loaded_generation;

static void *load_thread(void *argument);
static void next_wanted(char *game);
static unsigned parts_wanted(const char *game);
static struct sound_pack *read_pack(const char *game, unsigned parts);
static void hand_over(struct sound_pack *pack);

void game_sounds_set_source(const struct game_sounds_source *fresh) {
  source = *fresh;
}

int game_sounds_start(void) {
  pthread_t thread;
  if (pthread_create(&thread, NULL, load_thread, NULL)) return 1;
  pthread_detach(thread);
  return 0;
}

void game_sounds_use(const char *game) {
  pthread_mutex_lock(&lock);
  snprintf(wanted, sizeof wanted, "%s", game ? game : "");
  wanted_generation++;
  pthread_cond_signal(&wake);
  pthread_mutex_unlock(&lock);
}

int game_sounds_load(const char *game) {
  const unsigned parts = parts_wanted(game);
  struct sound_pack *pack = parts ? read_pack(game, parts) : NULL;
  const int clips = pack ? pack->count : 0;
  hand_over(pack);
  return clips;
}

unsigned game_sounds_parts(int detailed, int cues_on, int american) {
  const unsigned voice = cues_on && american ? SOUND_PACK_AMERICAN : 0u;
  return (detailed ? SOUND_PACK_EFFECTS : 0u) | (cues_on ? SOUND_PACK_CUES : 0u) | voice;
}

int game_sounds_file_name(const char *game, char *out, size_t size) {
  if (!game || !game[0] || strchr(game, '/')) return 1;
  const int written = snprintf(out, size, "sounds-%s.snd", game);
  return written < 0 || (size_t)written >= size;
}

static void *load_thread(void *argument) {
  (void)argument;
  for (;;) {
    char game[GAME_SOUNDS_NAME_TEXT];
    next_wanted(game);
    const int clips = game_sounds_load(game);
    if (game[0]) printf("FREETVBOXD GAME SOUNDS GAME=%s CLIPS=%d\n", game, clips);
  }
  return NULL;
}

static void next_wanted(char *game) {
  pthread_mutex_lock(&lock);
  while (wanted_generation == loaded_generation) pthread_cond_wait(&wake, &lock);
  loaded_generation = wanted_generation;
  memcpy(game, wanted, GAME_SOUNDS_NAME_TEXT);
  pthread_mutex_unlock(&lock);
}

static unsigned parts_wanted(const char *game) {
  if (!game || !game[0] || !source.present || !source.present()) return 0;
  const int detailed = source.detailed && source.detailed();
  const int cues_on = source.cues_on && source.cues_on();
  const int american = source.american && source.american();
  return game_sounds_parts(detailed, cues_on, american);
}

static struct sound_pack *read_pack(const char *game, unsigned parts) {
  char name[GAME_SOUNDS_NAME_TEXT];
  if (game_sounds_file_name(game, name, sizeof name) || !source.read) return NULL;
  size_t size = 0;
  unsigned char *bytes = source.read(name, &size);
  const int found = bytes != NULL;
  struct sound_pack *pack = found ? sound_pack_parse(bytes, size, parts) : NULL;
  free(bytes);
  if (found && !pack) printf("FREETVBOXD GAME SOUNDS DAMAGED=%s\n", name);
  if (pack) printf("FREETVBOXD GAME SOUNDS FILE=%s BYTES=%zu\n", name, sound_pack_bytes(pack));
  return pack;
}

static void hand_over(struct sound_pack *pack) {
  if (!source.use) {
    sound_pack_free(pack);
    return;
  }
  sound_pack_free(source.use(pack));
}
