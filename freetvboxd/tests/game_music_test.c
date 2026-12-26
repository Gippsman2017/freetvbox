#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <time.h>
#include "sound_mix.h"

#define CHECK_TOLERANCE 4
#define PEAK_TOLERANCE_PERCENT 2
#define ENERGY_TOLERANCE_PERCENT 1

struct music_check {
  const char *song;
  uint32_t frame;
  int16_t value;
  int16_t peak;
  uint64_t energy;
};

extern const struct music_check music_checks[];
extern const int music_check_count;

struct loop_summary {
  uint64_t hash;
  int16_t first;
  int16_t last;
  int peak;
  int largest_jump;
  uint64_t energy;
};

static int failures;
static struct sound_music music;
static struct sound_mixer mixer;

static void expect(int condition, const char *name) {
  if (condition) return;
  printf("FAIL %s\n", name);
  failures++;
}

static uint32_t loop_frames(const struct music_song *song) {
  return song->loop_steps * song->step_frames;
}

static struct loop_summary render_loop(const struct music_song *song, int checked) {
  struct loop_summary summary = {1469598103934665603ull, 0, 0, 0, 0, 0};
  int16_t previous = 0;
  for (uint32_t frame = 0; frame < loop_frames(song); frame++) {
    const int16_t value = sound_music_next(&music);
    if (frame == 0) summary.first = value;
    if (frame > 0 && abs(value - previous) > summary.largest_jump) {
      summary.largest_jump = abs(value - previous);
    }
    if (abs(value) > summary.peak) summary.peak = abs(value);
    summary.energy += (uint64_t)abs(value);
    summary.hash = (summary.hash ^ (uint16_t)value) * 1099511628211ull;
    previous = value;
    for (int i = 0; checked && i < music_check_count; i++) {
      const struct music_check *check = &music_checks[i];
      if (strcmp(check->song, song->name) || check->frame != frame) continue;
      if (abs(value - check->value) > CHECK_TOLERANCE) {
        printf("FAIL %s frame %u: %d, reference %d\n", song->name, frame, value, check->value);
        failures++;
      }
    }
  }
  summary.last = previous;
  return summary;
}

static const struct music_check *reference_of(const char *name) {
  for (int i = 0; i < music_check_count; i++) {
    if (!strcmp(music_checks[i].song, name)) return &music_checks[i];
  }
  return NULL;
}

static void test_song(const struct music_song *song) {
  char name[96];
  sound_music_start(&music, song);
  const clock_t started = clock();
  render_loop(song, 0);
  const double seconds = (double)(clock() - started) / CLOCKS_PER_SEC;
  const struct loop_summary second = render_loop(song, 1);
  const struct loop_summary third = render_loop(song, 0);
  printf("GAME_MUSIC_TIME SONG=%s NS_PER_FRAME=%.1f CORE_SHARE_PERCENT=%.3f\n", song->name,
    seconds * 1e9 / loop_frames(song), seconds * 100.0 * MUSIC_RATE / loop_frames(song));
  snprintf(name, sizeof name, "%s repeats sample for sample", song->name);
  expect(second.hash == third.hash, name);
  snprintf(name, sizeof name, "%s seam is no larger than a step inside the loop", song->name);
  expect(abs(third.first - second.last) <= second.largest_jump, name);
  const struct music_check *reference = reference_of(song->name);
  const int peak = reference ? reference->peak : 0;
  snprintf(name, sizeof name, "%s peak matches the reference", song->name);
  expect(abs(second.peak - peak) * 100 <= peak * PEAK_TOLERANCE_PERCENT, name);
  const uint64_t energy = reference ? reference->energy : 0;
  const uint64_t gap = second.energy > energy ? second.energy - energy : energy - second.energy;
  snprintf(name, sizeof name, "%s loudness matches the reference", song->name);
  expect(gap * 100 <= energy * ENERGY_TOLERANCE_PERCENT, name);
  snprintf(name, sizeof name, "%s stays below full scale", song->name);
  expect(second.peak < INT16_MAX, name);
}

static void test_pause(void) {
  sound_music_start(&music, &music_songs[0]);
  for (int i = 0; i < 48000; i++) sound_music_next(&music);
  sound_music_pause(&music, 1);
  for (uint32_t i = 0; i < MUSIC_PAUSE_FADE_FRAMES + 1; i++) sound_music_next(&music);
  const uint32_t frozen = music.frame;
  expect(!sound_music_active(&music), "paused music is inactive after the fade");
  expect(sound_music_next(&music) == 0 && music.frame == frozen, "paused music holds its place");
  sound_music_pause(&music, 0);
  expect(sound_music_active(&music), "resumed music is active");
  sound_music_next(&music);
  expect(music.frame == frozen + 1, "resumed music continues from its place");
}

static void test_stop(void) {
  sound_music_start(&music, &music_songs[0]);
  sound_music_stop(&music);
  for (uint32_t i = 0; i < MUSIC_STOP_FADE_FRAMES + 1; i++) sound_music_next(&music);
  expect(!music.song, "stopped music ends after the fade");
  sound_music_start(&music, &music_songs[0]);
  sound_music_pause(&music, 1);
  for (uint32_t i = 0; i < MUSIC_PAUSE_FADE_FRAMES + 1; i++) sound_music_next(&music);
  sound_music_stop(&music);
  expect(!music.song, "stopping paused music ends it at once");
}

static void test_same_song(void) {
  sound_music_start(&music, &music_songs[0]);
  for (int i = 0; i < 48000; i++) sound_music_next(&music);
  const uint32_t reached = music.frame;
  sound_music_play(&music, &music_songs[0]);
  expect(music.frame == reached, "the same song carries on from its place");
  sound_music_play(&music, &music_songs[1]);
  expect(music.song == &music_songs[1] && music.frame == 0, "another song starts at bar 1");
  sound_music_stop(&music);
  sound_music_play(&music, &music_songs[1]);
  expect(!music.stopping && music.frame == 0, "the same song during its stop fade starts again");
}

static void test_mixer(void) {
  int16_t out[512 * 2];
  memset(&mixer, 0, sizeof mixer);
  expect(!sound_mixer_active(&mixer), "an empty mixer is idle");
  sound_music_start(&mixer.music, &music_songs[0]);
  expect(sound_mixer_active(&mixer), "music keeps the mixer active");
  int loudest = 0;
  for (int block = 0; block < 200; block++) {
    sound_mixer_render(&mixer, out, 512);
    for (int i = 0; i < 512; i++) {
      expect(out[i * 2] == out[i * 2 + 1], "music is the same in both channels");
      if (abs(out[i * 2]) > loudest) loudest = abs(out[i * 2]);
    }
  }
  expect(loudest > 0, "the mixer plays music");
}

static void test_bad_song(void) {
  struct music_song song = music_songs[0];
  song.echo_frames = MUSIC_ECHO_LIMIT + 1;
  sound_music_start(&music, &song);
  expect(!music.song, "a song with too long an echo is refused");
}

int main(void) {
  expect(music_song_count == 6, "six songs");
  for (int i = 0; i < music_song_count; i++) test_song(&music_songs[i]);
  test_pause();
  test_stop();
  test_same_song();
  test_mixer();
  test_bad_song();
  if (failures) {
    printf("game_music_test: %d failures\n", failures);
    return 1;
  }
  printf("game_music_test: ok\n");
  return 0;
}
