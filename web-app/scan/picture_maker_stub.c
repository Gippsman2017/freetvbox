#include <stdio.h>
#include "picture_maker.h"

int picture_maker_main(const char *recording, const char *output, int duration_seconds,
  int from_seconds) {
  (void)output;
  (void)duration_seconds;
  (void)from_seconds;
  fprintf(stderr, "No picture maker in this build: %s\n", recording);
  return 2;
}
