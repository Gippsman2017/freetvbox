#include "kids_gate.h"

enum kids_way kids_gate_from_outside(const struct ui_kids_state *state,
  enum ui_kids_refusal refusal) {
  if (!ui_kids_controls(state->phase)) return KIDS_PLAYS;
  if (!state->locked) return KIDS_LEAVES_FIRST;
  return refusal == UI_KIDS_ALLOWED ? KIDS_PLAYS : KIDS_REFUSES;
}

enum ui_kids_refusal kids_gate_media(const struct kids_gate *gate, enum ui_media media,
  int index) {
  if (media == UI_MEDIA_CHANNEL) return gate->channel(index);
  return media == UI_MEDIA_RECORDING ? gate->recording(index) : UI_KIDS_NOT_CHOSEN;
}

enum ui_kids_refusal kids_gate_watch(const struct kids_gate *gate, enum watch_kind kind,
  int index) {
  if (kind == WATCH_CHANNEL) return gate->channel(index);
  return kind == WATCH_RECORDING ? gate->recording(index) : UI_KIDS_NOT_CHOSEN;
}
