#include <stdio.h>
#include "kids_intro_sound.h"
#include "monotonic.h"
#include "sound_output.h"
#include "sound_pack.h"

static int prepare(const char *animation);
static enum ui_kids_sound state(int *starts_in_ms);
static void stop(void);

const struct ui_kids_intro_sound kids_intro_sound = {prepare, sound_output_intro_start, state, stop};

static struct sound_clip clip;
static int waiting;
static int64_t prepared_ms;

void kids_intro_sound_note_frame(int film_ms) {
  int starts_in_ms = 0;
  if (!waiting || state(&starts_in_ms) != UI_KIDS_SOUND_PLAYS) return;
  waiting = 0;
  printf("FREETVBOXD KIDS INTRO SOUND NAME=%s WAITED_MS=%lld FIRST_FRAME_AFTER_SOUND_MS=%d "
    "FILM_MS=%d PICTURE_LATE_MS=%d\n", clip.name,
    (long long)(monotonic_ms() - prepared_ms + starts_in_ms), -starts_in_ms, film_ms,
    -starts_in_ms - film_ms);
}

static int prepare(const char *animation) {
  struct sound_clip found;
  if (!sound_pack_find(kids_intro_clips, kids_intro_clips_size, animation, &found)) return 0;
  clip = found;
  prepared_ms = monotonic_ms();
  waiting = sound_output_intro_prepare(&clip);
  if (!waiting) printf("FREETVBOXD KIDS INTRO SOUND NAME=%s SILENT=1\n", animation);
  return waiting;
}

static enum ui_kids_sound state(int *starts_in_ms) {
  static const enum ui_kids_sound states[] = {
    [SOUND_INTRO_SILENT] = UI_KIDS_SOUND_NONE, [SOUND_INTRO_OPENING] = UI_KIDS_SOUND_OPENS,
    [SOUND_INTRO_READY] = UI_KIDS_SOUND_READY, [SOUND_INTRO_PLAYING] = UI_KIDS_SOUND_PLAYS,
  };
  return states[sound_output_intro_state(starts_in_ms)];
}

static void stop(void) {
  int starts_in_ms = 0;
  const enum ui_kids_sound last = state(&starts_in_ms);
  sound_output_intro_stop();
  if (!waiting) return;
  waiting = 0;
  printf("FREETVBOXD KIDS INTRO SOUND NAME=%s SILENT=1 STATE=%d WAITED_MS=%lld\n", clip.name,
    (int)last, (long long)(monotonic_ms() - prepared_ms));
}
