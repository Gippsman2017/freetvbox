#include <stdio.h>
#include "still_there_experiment.h"

#define LONGEST_SECONDS 240

static int in_range(int seconds);

int still_there_experiment_read(const char *path, struct ui_still_there_times *times) {
  struct ui_still_there_times read = {0};
  char end = 0;
  const int fields = sscanf(path, "/experiment/still-there?quiet=%4d&wait=%4d%c",
    &read.quiet_seconds, &read.wait_seconds, &end);
  if (fields != 3 || end != ' ') return 1;
  if (!in_range(read.quiet_seconds) || !in_range(read.wait_seconds)) return 1;
  *times = read;
  return 0;
}

static int in_range(int seconds) {
  return seconds >= 1 && seconds <= LONGEST_SECONDS;
}
