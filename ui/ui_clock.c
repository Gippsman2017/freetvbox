#include "lvgl.h"
#include "ui_clock.h"

#define COUNT_EVERY_MS (60 * 60 * 1000)

static lv_timer_t *counter;
static uint32_t counted_tick;
static int64_t counted_ms;

static void keep_counting(lv_timer_t *timer);

int64_t ui_clock_ms(void) {
  const uint32_t tick = lv_tick_get();
  if (!counter) {
    counter = lv_timer_create(keep_counting, COUNT_EVERY_MS, NULL);
    counted_tick = tick;
    counted_ms = tick;
  }
  counted_ms += lv_tick_diff(tick, counted_tick);
  counted_tick = tick;
  return counted_ms;
}

void ui_clock_catch_up(void) {
  ui_clock_ms();
}

static void keep_counting(lv_timer_t *timer) {
  (void)timer;
  ui_clock_catch_up();
}
