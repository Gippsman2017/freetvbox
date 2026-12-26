#include "timeshift_rules.h"

static const int choices[] = TIMESHIFT_HOUR_CHOICES;

static int fits_again(const struct timeshift_length *length, const struct timeshift_space *space);

int timeshift_hours_choice(int hours) {
  for (int i = 0; i < (int)(sizeof choices / sizeof choices[0]); i++) {
    if (choices[i] == hours) return hours;
  }
  return TIMESHIFT_DEFAULT_HOURS;
}

void timeshift_length_decide(struct timeshift_length *length, int chosen,
  const struct timeshift_space *space) {
  if (chosen != length->chosen) length->room_when_shortened = TIMESHIFT_NOT_SHORTENED;
  length->chosen = chosen;
  const int sizes_known = space->bytes_per_hour > 0 && space->wanted_free_bytes > 0;
  if (!sizes_known || (length->hours < chosen && fits_again(length, space))) {
    length->hours = chosen;
    length->room_when_shortened = TIMESHIFT_NOT_SHORTENED;
  }
  if (length->hours > chosen) length->hours = chosen;
  const int short_of_space = sizes_known && space->free_bytes < space->wanted_free_bytes;
  if (!short_of_space || length->hours == TIMESHIFT_SHORTEST_HOURS) return;
  length->hours = TIMESHIFT_SHORTEST_HOURS;
  length->room_when_shortened = space->free_bytes + space->held_bytes;
}

uint32_t timeshift_place_pts(const struct timeshift_stream_view *view) {
  const int new_picture = view->shown_pts && view->shown_pts != view->pts_before_open;
  const int went_back = view->shown_found &&
    view->shown_at_ms + TIMESHIFT_WENT_BACK_MS < view->position_ms;
  return new_picture && !went_back ? view->shown_pts : view->kept_pts;
}

static int fits_again(const struct timeshift_length *length, const struct timeshift_space *space) {
  const int64_t room = space->free_bytes + space->held_bytes;
  const int64_t needed = space->wanted_free_bytes + length->chosen * space->bytes_per_hour;
  const int gained = length->room_when_shortened == TIMESHIFT_NOT_SHORTENED ||
    room >= length->room_when_shortened + space->bytes_per_hour;
  return gained && room >= needed;
}
