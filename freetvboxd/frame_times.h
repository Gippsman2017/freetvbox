#ifndef FREETVBOX_FRAME_TIMES_H
#define FREETVBOX_FRAME_TIMES_H

#include <stddef.h>
#include <stdint.h>

#define FRAME_TIMES_CAPACITY 1024
#define FRAME_TIMES_REPORT_MS 10000

struct frame_sample {
  uint32_t render_us;
  uint32_t copy_us;
  uint32_t blit_us;
};

struct frame_times {
  const char *scene;
  int ui_height;
  uint32_t started_ms;
  uint32_t count;
  struct frame_sample samples[FRAME_TIMES_CAPACITY];
};

int frame_times_add(struct frame_times *times, const char *scene, int ui_height,
  struct frame_sample sample, uint32_t now_ms, char *line, size_t size);

#endif
