#include "sound_cues.h"

#include <string.h>

static struct sound_cue_line *line_named(struct sound_cues *cues, const char *name);
static void push_announcer_gap(struct sound_cues *cues);
static int take_after(int last_take, int takes, uint32_t random);

void sound_cues_reset(struct sound_cues *cues) {
  memset(cues, 0, sizeof *cues);
  cues->waiting_clip = -1;
}

int sound_cues_pick(struct sound_cues *cues, const char *name, int takes, int64_t now_ms,
  uint32_t random, int big) {
  if (takes < 1 || !sound_pack_is_cue(name)) return -1;
  const enum sound_cue_slot slot = sound_cue_slot_of(name);
  if (!big && now_ms < cues->slot_ready_ms[slot]) return -1;
  struct sound_cue_line *line = line_named(cues, name);
  if (!line || now_ms < line->ready_ms) return -1;
  const int announcer = slot == SOUND_CUE_ANNOUNCER;
  cues->slot_ready_ms[slot] = now_ms +
    (announcer ? SOUND_CUE_VOICE_GAP_MS : SOUND_CUE_CROWD_GAP_MS);
  line->ready_ms = now_ms + (announcer ? SOUND_CUE_VOICE_LINE_MS : SOUND_CUE_CROWD_LINE_MS);
  line->last_take = take_after(line->last_take, takes, random);
  return line->last_take;
}

enum sound_cue_slot sound_cue_slot_of(const char *name) {
  return name && name[0] == 'v' ? SOUND_CUE_ANNOUNCER : SOUND_CUE_CROWD;
}

int64_t sound_cue_voice_due_ms(int64_t now_ms, int64_t effect_left_ms) {
  const int64_t effect_ms = effect_left_ms < 0 ? 0 :
    effect_left_ms > SOUND_CUE_EFFECT_WAIT_MS ? SOUND_CUE_EFFECT_WAIT_MS : effect_left_ms;
  const int64_t after_effect = now_ms + effect_ms + SOUND_CUE_AFTER_EFFECT_MS;
  const int64_t least = now_ms + SOUND_CUE_VOICE_DELAY_MS;
  return after_effect > least ? after_effect : least;
}

void sound_cues_wait(struct sound_cues *cues, int clip, int64_t now_ms, int64_t effect_left_ms) {
  cues->waiting_clip = clip;
  cues->waiting_since_ms = now_ms;
  cues->waiting_due_ms = sound_cue_voice_due_ms(now_ms, effect_left_ms);
  push_announcer_gap(cues);
}

void sound_cues_effect_started(struct sound_cues *cues, int64_t now_ms, int64_t effect_ms) {
  if (cues->waiting_clip < 0 || now_ms - cues->waiting_since_ms > SOUND_CUE_SAME_EVENT_MS) return;
  const int64_t due = sound_cue_voice_due_ms(now_ms, effect_ms);
  if (due > cues->waiting_due_ms) cues->waiting_due_ms = due;
  push_announcer_gap(cues);
}

int sound_cues_take_due(struct sound_cues *cues, int64_t now_ms) {
  if (cues->waiting_clip < 0 || now_ms < cues->waiting_due_ms) return -1;
  const int clip = cues->waiting_clip;
  cues->waiting_clip = -1;
  return clip;
}

int sound_cues_waiting(const struct sound_cues *cues) {
  return cues->waiting_clip >= 0;
}

void sound_cues_cancel(struct sound_cues *cues) {
  cues->waiting_clip = -1;
}

static struct sound_cue_line *line_named(struct sound_cues *cues, const char *name) {
  for (int i = 0; i < cues->line_count; i++) {
    if (!strcmp(cues->lines[i].name, name)) return &cues->lines[i];
  }
  if (cues->line_count >= SOUND_CUE_LINES || strlen(name) >= SOUND_PACK_NAME_BYTES) return NULL;
  struct sound_cue_line *line = &cues->lines[cues->line_count++];
  strcpy(line->name, name);
  line->last_take = -1;
  line->ready_ms = 0;
  return line;
}

static void push_announcer_gap(struct sound_cues *cues) {
  const int64_t gap_end = cues->waiting_due_ms + SOUND_CUE_VOICE_GAP_MS;
  if (cues->slot_ready_ms[SOUND_CUE_ANNOUNCER] < gap_end) {
    cues->slot_ready_ms[SOUND_CUE_ANNOUNCER] = gap_end;
  }
}

static int take_after(int last_take, int takes, uint32_t random) {
  if (takes == 1) return 0;
  if (last_take < 0 || last_take >= takes) return (int)(random % (uint32_t)takes);
  const int take = (int)(random % (uint32_t)(takes - 1));
  return take >= last_take ? take + 1 : take;
}
