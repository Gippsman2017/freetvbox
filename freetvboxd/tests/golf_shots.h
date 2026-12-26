#ifndef FREETVBOX_GOLF_SHOTS_H
#define FREETVBOX_GOLF_SHOTS_H

#include "ui_golf_rules.h"

struct golf_shot {
  int aim;
  int notch;
};

static const struct golf_shot golf_course_shots[GOLF_HOLES][GOLF_STROKE_CAP] = {
  {{33, 18}},
  {{30, 28}},
  {{0, 8}, {256, 3}},
  {{175, 35}},
  {{317, 24}},
  {{324, 13}},
  {{0, 14}},
  {{0, 24}},
  {{172, 34}},
  {{345, 32}},
  {{292, 30}},
  {{268, 9}, {158, 2}},
  {{322, 10}},
  {{73, 33}},
  {{300, 34}},
  {{12, 23}},
  {{260, 27}},
  {{36, 26}},
};

#endif
