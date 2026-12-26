#ifndef FREETVBOX_TIMESHIFT_RULES_H
#define FREETVBOX_TIMESHIFT_RULES_H

#include <stdint.h>

#define TIMESHIFT_HOUR_CHOICES {1, 2, 4}
#define TIMESHIFT_SHORTEST_HOURS 1
#define TIMESHIFT_NOT_SHORTENED -1
#define TIMESHIFT_DEFAULT_HOURS 2
#define TIMESHIFT_WENT_BACK_MS 2000

struct timeshift_length {
  int chosen;
  int hours;
  int64_t room_when_shortened;
};

struct timeshift_space {
  int64_t free_bytes;
  int64_t held_bytes;
  int64_t bytes_per_hour;
  int64_t wanted_free_bytes;
};

struct timeshift_stream_view {
  uint32_t shown_pts;
  uint32_t pts_before_open;
  uint32_t kept_pts;
  int shown_found;
  int64_t shown_at_ms;
  int64_t position_ms;
};

int timeshift_hours_choice(int hours);
void timeshift_length_decide(struct timeshift_length *length, int chosen,
  const struct timeshift_space *space);
uint32_t timeshift_place_pts(const struct timeshift_stream_view *view);

#endif
