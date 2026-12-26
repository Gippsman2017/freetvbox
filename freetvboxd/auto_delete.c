#include <stdio.h>
#include <string.h>
#include "auto_delete.h"

#define CANDIDATE_LIMIT 1024

static int disk_known(const struct auto_delete_inputs *inputs);
static int still_freeing(const struct auto_delete_state *state,
  const struct auto_delete_inputs *inputs);
static int oldest_first(const struct auto_delete_inputs *inputs, int *order);
static const struct ui_recording *oldest_deleted(const struct auto_delete_state *state,
  const struct auto_delete_inputs *inputs);
static int purgeable(const struct ui_recording *recording, const char *playing_uuid);
static int refused_lately(const struct auto_delete_state *state, const char *uuid, int64_t now);
static int wants_room(struct auto_delete_state *state, const struct auto_delete_inputs *inputs,
  int deleted_left);
static void start_round(struct auto_delete_state *state, const struct auto_delete_inputs *inputs,
  int64_t freed);
static void judge_last_round(struct auto_delete_state *state,
  const struct auto_delete_inputs *inputs);
static int64_t recorded_since_start(const struct auto_delete_state *state,
  const struct auto_delete_inputs *inputs);

int auto_delete_eligible(const struct ui_recording *recording, const char *playing_uuid,
  int64_t now) {
  const int playing = playing_uuid && playing_uuid[0] && !strcmp(playing_uuid, recording->uuid);
  const int rewatch_over = recording->watched_at > 0 &&
    now - recording->watched_at >= AUTO_DELETE_REWATCH_SECONDS;
  return recording->watched && rewatch_over && !recording->protected &&
    !recording->recording_now && !playing && recording->position_seconds == 0 &&
    recording->uuid[0] && recording->size_bytes > 0;
}

int64_t auto_delete_room_bytes(const struct auto_delete_inputs *inputs) {
  if (!disk_known(inputs)) return -1;
  int64_t room = inputs->free_bytes;
  if (!inputs->clock_set) return room;
  for (int i = 0; i < inputs->deleted_count; i++) {
    if (purgeable(&inputs->deleted[i], inputs->playing_uuid)) room += inputs->deleted[i].size_bytes;
  }
  if (!inputs->make_room) return room;
  for (int i = 0; i < inputs->recording_count; i++) {
    const struct ui_recording *recording = &inputs->recordings[i];
    if (!auto_delete_eligible(recording, inputs->playing_uuid, inputs->now)) continue;
    room += recording->size_bytes;
  }
  return room;
}

int auto_delete_plan(struct auto_delete_state *state, const struct auto_delete_inputs *inputs,
  char (*out)[UI_TEXT], int limit) {
  if (!inputs->clock_set || limit < 1) return 0;
  if (!disk_known(inputs) || inputs->bytes_per_hour <= 0) return 0;
  if (still_freeing(state, inputs)) return 0;
  judge_last_round(state, inputs);
  if (state->stalled) return 0;
  const struct ui_recording *deleted = oldest_deleted(state, inputs);
  if (!wants_room(state, inputs, deleted != NULL)) return 0;
  if (deleted) {
    snprintf(out[0], UI_TEXT, "%s", deleted->uuid);
    snprintf(state->picked, sizeof state->picked, "%s", deleted->uuid);
    start_round(state, inputs, deleted->size_bytes);
    return 1;
  }
  if (!inputs->make_room) return 0;
  const int64_t shortfall = AUTO_DELETE_STOP_HOURS * inputs->bytes_per_hour - inputs->free_bytes;
  static int order[CANDIDATE_LIMIT];
  const int candidates = oldest_first(inputs, order);
  int64_t freed = 0;
  int chosen = 0;
  for (int i = 0; i < candidates && chosen < limit && freed < shortfall; i++) {
    const struct ui_recording *recording = &inputs->recordings[order[i]];
    snprintf(out[chosen++], UI_TEXT, "%s", recording->uuid);
    freed += recording->size_bytes;
  }
  if (!chosen) return 0;
  state->picked[0] = 0;
  start_round(state, inputs, freed);
  return chosen;
}

void auto_delete_refused(struct auto_delete_state *state, int64_t now) {
  if (!state->picked[0]) return;
  const int slot = state->refused_next;
  snprintf(state->refused[slot], sizeof state->refused[slot], "%s", state->picked);
  state->refused_until[slot] = now + AUTO_DELETE_REFUSED_SECONDS;
  state->refused_next = (slot + 1) % AUTO_DELETE_REFUSED_LIMIT;
  state->picked[0] = 0;
  state->waiting_until = 0;
}

int auto_delete_expired(const struct auto_delete_inputs *inputs, char (*out)[UI_TEXT], int limit) {
  if (!inputs->clock_set) return 0;
  int chosen = 0;
  for (int i = 0; i < inputs->recording_count && chosen < limit; i++) {
    const struct ui_recording *recording = &inputs->recordings[i];
    if (!auto_delete_eligible(recording, inputs->playing_uuid, inputs->now)) continue;
    snprintf(out[chosen++], UI_TEXT, "%s", recording->uuid);
  }
  return chosen;
}

static int disk_known(const struct auto_delete_inputs *inputs) {
  return inputs->total_bytes > 0 && inputs->free_bytes >= 0 &&
    inputs->free_bytes <= inputs->total_bytes;
}

static int still_freeing(const struct auto_delete_state *state,
  const struct auto_delete_inputs *inputs) {
  return inputs->now < state->waiting_until && inputs->free_bytes < state->expected_free_bytes;
}

static void judge_last_round(struct auto_delete_state *state,
  const struct auto_delete_inputs *inputs) {
  if (state->stalled && inputs->free_bytes > state->free_before_bytes) state->stalled = 0;
  if (!state->waiting_until) return;
  const int64_t half_expected = (state->expected_free_bytes - state->free_before_bytes) / 2;
  const int64_t most_free = inputs->free_bytes + recorded_since_start(state, inputs);
  state->stalled = most_free < state->free_before_bytes + half_expected;
  state->waiting_until = 0;
}

static int64_t recorded_since_start(const struct auto_delete_state *state,
  const struct auto_delete_inputs *inputs) {
  const int64_t started = state->waiting_until - AUTO_DELETE_WAIT_SECONDS;
  int written = 0;
  for (int i = 0; i < inputs->recording_count; i++) {
    const struct ui_recording *recording = &inputs->recordings[i];
    written += recording->recording_now || recording->stop_time >= started;
  }
  const int streams = written < UI_TUNERS ? written : UI_TUNERS;
  return streams * inputs->bytes_per_hour * (inputs->now - started) / 3600;
}

static const struct ui_recording *oldest_deleted(const struct auto_delete_state *state,
  const struct auto_delete_inputs *inputs) {
  const struct ui_recording *oldest = NULL;
  for (int i = 0; i < inputs->deleted_count; i++) {
    const struct ui_recording *recording = &inputs->deleted[i];
    if (!purgeable(recording, inputs->playing_uuid)) continue;
    if (refused_lately(state, recording->uuid, inputs->now)) continue;
    if (!oldest || recording->deleted_at < oldest->deleted_at) oldest = recording;
  }
  return oldest;
}

static int purgeable(const struct ui_recording *recording, const char *playing_uuid) {
  const int playing = playing_uuid && playing_uuid[0] && !strcmp(playing_uuid, recording->uuid);
  return recording->uuid[0] && recording->size_bytes > 0 && !recording->protected &&
    !recording->recording_now && !playing;
}

static int refused_lately(const struct auto_delete_state *state, const char *uuid, int64_t now) {
  for (int i = 0; i < AUTO_DELETE_REFUSED_LIMIT; i++) {
    if (now < state->refused_until[i] && !strcmp(state->refused[i], uuid)) return 1;
  }
  return 0;
}

static int wants_room(struct auto_delete_state *state, const struct auto_delete_inputs *inputs,
  int deleted_left) {
  const int below_start =
    inputs->free_bytes < AUTO_DELETE_START_HOURS * inputs->bytes_per_hour;
  const int below_stop = inputs->free_bytes < AUTO_DELETE_STOP_HOURS * inputs->bytes_per_hour;
  state->emptying = deleted_left && (below_start || (state->emptying && below_stop));
  return below_start || state->emptying;
}

static void start_round(struct auto_delete_state *state, const struct auto_delete_inputs *inputs,
  int64_t freed) {
  state->waiting_until = inputs->now + AUTO_DELETE_WAIT_SECONDS;
  state->free_before_bytes = inputs->free_bytes;
  state->expected_free_bytes = inputs->free_bytes + freed;
}

static int oldest_first(const struct auto_delete_inputs *inputs, int *order) {
  int listed = 0;
  for (int i = 0; i < inputs->recording_count && listed < CANDIDATE_LIMIT; i++) {
    const struct ui_recording *recording = &inputs->recordings[i];
    if (!auto_delete_eligible(recording, inputs->playing_uuid, inputs->now)) continue;
    int at = listed++;
    while (at > 0 && inputs->recordings[order[at - 1]].start_time > recording->start_time) {
      order[at] = order[at - 1];
      at--;
    }
    order[at] = i;
  }
  return listed;
}
