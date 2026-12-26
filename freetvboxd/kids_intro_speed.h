#ifndef FREETVBOX_KIDS_INTRO_SPEED_H
#define FREETVBOX_KIDS_INTRO_SPEED_H

#include <stddef.h>
#include <stdint.h>

#define KIDS_INTRO_SPEED_FRAMES 512
#define KIDS_INTRO_SPEED_LIMIT_US 20000

struct kids_intro_cost {
  uint32_t step_us;
  uint32_t render_us;
  uint32_t blit_us;
};

struct kids_intro_speed {
  const char *name;
  int count;
  int at_ms[KIDS_INTRO_SPEED_FRAMES];
  struct kids_intro_cost costs[KIDS_INTRO_SPEED_FRAMES];
};

void kids_intro_speed_note(struct kids_intro_speed *speed, const char *name, int at_ms,
  struct kids_intro_cost cost);
int kids_intro_speed_summary(const struct kids_intro_speed *speed, char *line, size_t size);
int kids_intro_speed_frames(const struct kids_intro_speed *speed, int from, char *line,
  size_t size);

#endif
