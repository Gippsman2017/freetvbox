#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include "sound_clips.h"
#include "sound_cues.h"
#include "sound_mix.h"
#include "sound_pack.h"

#define CHUNK 240u

static unsigned char *read_all(const char *path, size_t *size) {
  FILE *file = fopen(path, "rb");
  if (!file) return NULL;
  fseek(file, 0, SEEK_END);
  const long length = ftell(file);
  fseek(file, 0, SEEK_SET);
  unsigned char *bytes = malloc((size_t)length);
  *size = fread(bytes, 1, (size_t)length, file);
  fclose(file);
  return bytes;
}

static const struct sound_clip *synth(const char *name) {
  for (int i = 0; i < sound_clip_count; i++) {
    if (!strcmp(sound_clips[i].name, name)) return &sound_clips[i];
  }
  return NULL;
}

static void put32(FILE *file, uint32_t value) {
  fwrite(&value, 4, 1, file);
}

static void put16(FILE *file, uint16_t value) {
  fwrite(&value, 2, 1, file);
}

int main(int argc, char **argv) {
  if (argc < 5) return 2;
  size_t size = 0;
  unsigned char *bytes = read_all(argv[1], &size);
  struct sound_pack *pack = sound_pack_parse(bytes, size, SOUND_PACK_EFFECTS | SOUND_PACK_CUES);
  if (!pack) return 3;
  FILE *script = fopen(argv[2], "r");
  FILE *out = fopen(argv[3], "wb");
  const char *song = argv[4];
  static struct sound_mixer mixer;
  for (int i = 0; i < music_song_count && strcmp(song, "none"); i++) {
    if (!strcmp(music_songs[i].name, song)) sound_music_play(&mixer.music, &music_songs[i]);
  }
  fwrite("RIFF\0\0\0\0WAVEfmt ", 16, 1, out);
  put32(out, 16);
  put16(out, 1);
  put16(out, 2);
  put32(out, SOUND_OUTPUT_RATE);
  put32(out, SOUND_OUTPUT_RATE * 4);
  put16(out, 4);
  put16(out, 16);
  fwrite("data\0\0\0\0", 8, 1, out);
  uint64_t frame = 0;
  uint32_t total = 0;
  int ms = 0;
  char kind[8];
  char name[32];
  int take = 0;
  int16_t chunk[CHUNK * 2];
  static struct sound_cues cues;
  sound_cues_reset(&cues);
  while (fscanf(script, "%d %7s %31s %d", &ms, kind, name, &take) == 4) {
    const uint64_t due = (uint64_t)ms * SOUND_OUTPUT_RATE / 1000;
    while (frame < due) {
      const int waited = sound_cues_take_due(&cues, (int64_t)(frame * 1000 / SOUND_OUTPUT_RATE));
      if (waited >= 0) sound_mixer_play_cue(&mixer, &pack->clips[waited], SOUND_CUE_ANNOUNCER);
      sound_mixer_render(&mixer, chunk, CHUNK);
      fwrite(chunk, 4, CHUNK, out);
      frame += CHUNK;
      total += CHUNK;
    }
    if (!strcmp(kind, "end")) break;
    if (!strcmp(kind, "e")) {
      const struct sound_clip *clip = sound_pack_effect(pack, name);
      const struct sound_clip *played = clip ? clip : synth(name);
      sound_mixer_play(&mixer, played);
      if (played) sound_cues_effect_started(&cues, ms, sound_clip_ms(played));
    }
    if (!strcmp(kind, "s")) sound_mixer_play(&mixer, synth(name));
    if (!strcmp(kind, "v")) {
      int first = 0;
      const int takes = sound_pack_takes(pack, name, &first);
      const int clip = first + take % (takes ? takes : 1);
      if (takes && sound_cue_slot_of(name) == SOUND_CUE_ANNOUNCER) {
        sound_cues_wait(&cues, clip, ms, sound_mixer_effects_left_ms(&mixer));
      } else if (takes) {
        sound_mixer_play_cue(&mixer, &pack->clips[clip], SOUND_CUE_CROWD);
      }
    }
  }
  fseek(out, 4, SEEK_SET);
  put32(out, 36 + total * 4);
  fseek(out, 40, SEEK_SET);
  put32(out, total * 4);
  fclose(out);
  return 0;
}
