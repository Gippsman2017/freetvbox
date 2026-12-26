#include "ui_backtrack_rules.h"

#define SHORT_BACKTRACK_SECONDS 2
#define LONG_BACKTRACK_SECONDS 4
#define LONG_BACKTRACK_FROM_SPEED 8

int ui_backtrack_seconds(int speed) {
  if (speed < 2) return 0;
  return speed < LONG_BACKTRACK_FROM_SPEED ? SHORT_BACKTRACK_SECONDS : LONG_BACKTRACK_SECONDS;
}
