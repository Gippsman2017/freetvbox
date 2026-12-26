#ifndef FREETVBOX_PACE_H
#define FREETVBOX_PACE_H

#include <stdint.h>

struct pace {
  int started;
  int64_t started_ms;
};

int pace_allows(struct pace *pace, int64_t now_ms, int64_t gap_ms);

#endif
