#ifndef FREETVBOX_STILL_THERE_EXPERIMENT_H
#define FREETVBOX_STILL_THERE_EXPERIMENT_H

#include "ui.h"

#define STILL_THERE_EXPERIMENT_USAGE "Use /experiment/still-there?quiet=SECONDS&wait=SECONDS, " \
  "each 1 to 240. It lasts until a game closes, for 10 minutes at most\n"

int still_there_experiment_read(const char *path, struct ui_still_there_times *times);

#endif
