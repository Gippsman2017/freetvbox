#ifndef FREETVBOX_WRAP_POINTS_H
#define FREETVBOX_WRAP_POINTS_H

#include <stdint.h>

#define WRAP_DAY_MS (24LL * 60 * 60 * 1000)
#define WRAP_POINT_COUNT 5

struct wrap_point {
  const char *name;
  int64_t ms;
};

static const struct wrap_point wrap_points[WRAP_POINT_COUNT] = {
  {"2^31 ms (24.8 days)", INT64_C(1) << 31},
  {"2^32 ms (49.7 days)", INT64_C(1) << 32},
  {"30 days", 30 * WRAP_DAY_MS},
  {"50 days", 50 * WRAP_DAY_MS},
  {"100 days", 100 * WRAP_DAY_MS},
};

#endif
