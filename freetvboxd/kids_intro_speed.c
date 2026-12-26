#include <stdio.h>
#include "kids_intro_speed.h"

#define FRAME_TEXT 48

static uint32_t whole_cost(const struct kids_intro_speed *speed, int frame);

void kids_intro_speed_note(struct kids_intro_speed *speed, const char *name, int at_ms,
  struct kids_intro_cost cost) {
  if (speed->count == KIDS_INTRO_SPEED_FRAMES) return;
  speed->name = name;
  speed->at_ms[speed->count] = at_ms;
  speed->costs[speed->count++] = cost;
}

int kids_intro_speed_summary(const struct kids_intro_speed *speed, char *line, size_t size) {
  if (!speed->count) return 0;
  uint64_t total = 0;
  int longest = 0;
  int over = 0;
  for (int i = 0; i < speed->count; i++) {
    const uint32_t cost = whole_cost(speed, i);
    total += cost;
    over += cost > KIDS_INTRO_SPEED_LIMIT_US;
    if (cost > whole_cost(speed, longest)) longest = i;
  }
  const struct kids_intro_cost *worst = &speed->costs[longest];
  snprintf(line, size, "FREETVBOXD KIDS INTRO SPEED NAME=%s FRAMES=%d MEAN_US=%u LONGEST_US=%u "
    "OVER_20_MS=%d LONGEST_AT_MS=%d STEP_US=%u RENDER_US=%u BLIT_US=%u", speed->name,
    speed->count, (uint32_t)(total / (uint64_t)speed->count), whole_cost(speed, longest), over,
    speed->at_ms[longest], worst->step_us, worst->render_us, worst->blit_us);
  return 1;
}

int kids_intro_speed_frames(const struct kids_intro_speed *speed, int from, char *line,
  size_t size) {
  size_t used = (size_t)snprintf(line, size, "FREETVBOXD KIDS INTRO FRAMES_MS_US");
  int frame = from;
  for (; frame < speed->count && used + FRAME_TEXT < size; frame++) {
    used += (size_t)snprintf(line + used, size - used, " %d:%u", speed->at_ms[frame],
      whole_cost(speed, frame));
  }
  return frame;
}

static uint32_t whole_cost(const struct kids_intro_speed *speed, int frame) {
  const struct kids_intro_cost *cost = &speed->costs[frame];
  return cost->step_us + cost->render_us + cost->blit_us;
}
