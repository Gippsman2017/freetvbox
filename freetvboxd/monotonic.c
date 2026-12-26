#include <time.h>
#include "monotonic.h"

static int64_t offset_us;

static int64_t clock_us(void);

int64_t monotonic_ms(void) {
  return monotonic_us() / 1000;
}

int64_t monotonic_us(void) {
  return clock_us() + offset_us;
}

uint32_t monotonic_lvgl_tick(void) {
  return (uint32_t)monotonic_ms();
}

void monotonic_start_at_ms(int64_t ms) {
  offset_us = ms * 1000 - clock_us();
}

static int64_t clock_us(void) {
  struct timespec now;
  clock_gettime(CLOCK_MONOTONIC, &now);
  return (int64_t)now.tv_sec * 1000000 + now.tv_nsec / 1000;
}
