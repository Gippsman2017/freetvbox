#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include "frame_times.h"

struct spread {
  uint32_t mean;
  uint32_t p95;
  uint32_t max;
};

enum stage { STAGE_RENDER, STAGE_COPY, STAGE_BLIT, STAGE_FRAME };

static int same_scene(const char *a, const char *b);
static int report_due(const struct frame_times *times, uint32_t now_ms);
static int format_line(const struct frame_times *times, char *line, size_t size);
static void start_window(struct frame_times *times, const char *scene, int ui_height,
  uint32_t now_ms);
static struct spread spread_of(const struct frame_times *times, enum stage stage);
static uint32_t stage_us(struct frame_sample sample, enum stage stage);
static int ascending(const void *a, const void *b);

int frame_times_add(struct frame_times *times, const char *scene, int ui_height,
  struct frame_sample sample, uint32_t now_ms, char *line, size_t size) {
  if (!same_scene(times->scene, scene)) {
    const int wrote = format_line(times, line, size);
    start_window(times, scene, ui_height, now_ms);
    return wrote;
  }
  if (!scene) return 0;
  times->samples[times->count++] = sample;
  if (!report_due(times, now_ms)) return 0;
  const int wrote = format_line(times, line, size);
  start_window(times, scene, ui_height, now_ms);
  return wrote;
}

static int same_scene(const char *a, const char *b) {
  if (!a || !b) return a == b;
  return !strcmp(a, b);
}

static int report_due(const struct frame_times *times, uint32_t now_ms) {
  if (times->count == FRAME_TIMES_CAPACITY) return 1;
  return now_ms - times->started_ms >= FRAME_TIMES_REPORT_MS;
}

static int format_line(const struct frame_times *times, char *line, size_t size) {
  if (!times->scene || !times->count) return 0;
  const struct spread render = spread_of(times, STAGE_RENDER);
  const struct spread copy = spread_of(times, STAGE_COPY);
  const struct spread blit = spread_of(times, STAGE_BLIT);
  const struct spread frame = spread_of(times, STAGE_FRAME);
  snprintf(line, size, "FREETVBOXD UI FRAME TIMES SCENE=%s UI_HEIGHT=%d FRAMES=%u "
    "RENDER_US_MEAN=%u RENDER_US_P95=%u RENDER_US_MAX=%u COPY_US_MEAN=%u COPY_US_P95=%u "
    "COPY_US_MAX=%u BLIT_US_MEAN=%u BLIT_US_P95=%u BLIT_US_MAX=%u FRAME_US_P95=%u "
    "FRAME_US_MAX=%u", times->scene, times->ui_height, times->count, render.mean, render.p95,
    render.max, copy.mean, copy.p95, copy.max, blit.mean, blit.p95, blit.max, frame.p95,
    frame.max);
  return 1;
}

static void start_window(struct frame_times *times, const char *scene, int ui_height,
  uint32_t now_ms) {
  times->scene = scene;
  times->ui_height = ui_height;
  times->started_ms = now_ms;
  times->count = 0;
}

static struct spread spread_of(const struct frame_times *times, enum stage stage) {
  static uint32_t sorted[FRAME_TIMES_CAPACITY];
  const uint32_t count = times->count;
  uint64_t total = 0;
  for (uint32_t i = 0; i < count; i++) {
    sorted[i] = stage_us(times->samples[i], stage);
    total += sorted[i];
  }
  qsort(sorted, count, sizeof sorted[0], ascending);
  const uint32_t p95_index = (count * 95 + 99) / 100 - 1;
  return (struct spread){(uint32_t)(total / count), sorted[p95_index], sorted[count - 1]};
}

static uint32_t stage_us(struct frame_sample sample, enum stage stage) {
  if (stage == STAGE_RENDER) return sample.render_us;
  if (stage == STAGE_COPY) return sample.copy_us;
  if (stage == STAGE_BLIT) return sample.blit_us;
  return sample.render_us + sample.blit_us;
}

static int ascending(const void *a, const void *b) {
  const uint32_t left = *(const uint32_t *)a;
  const uint32_t right = *(const uint32_t *)b;
  return (left > right) - (left < right);
}
