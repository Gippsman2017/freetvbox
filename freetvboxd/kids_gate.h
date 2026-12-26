#ifndef FREETVBOX_KIDS_GATE_H
#define FREETVBOX_KIDS_GATE_H

#include "box_control.h"
#include "ui_kids_rules.h"

struct kids_gate {
  enum ui_kids_refusal (*channel)(int index);
  enum ui_kids_refusal (*recording)(int index);
};

enum kids_way {
  KIDS_PLAYS,
  KIDS_LEAVES_FIRST,
  KIDS_REFUSES,
};

enum kids_way kids_gate_from_outside(const struct ui_kids_state *state,
  enum ui_kids_refusal refusal);
enum ui_kids_refusal kids_gate_media(const struct kids_gate *gate, enum ui_media media, int index);
enum ui_kids_refusal kids_gate_watch(const struct kids_gate *gate, enum watch_kind kind, int index);

#endif
