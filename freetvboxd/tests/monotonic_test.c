#include <stdio.h>
#include <time.h>
#include <unistd.h>
#include "monotonic.h"
#include "wrap_points.h"

#define STEP_MS 20
#define SLACK_MS 500

static int failures;

static void test_real_clock(void);
static void test_crossing(const struct wrap_point *point);
static void test_start_after(const struct wrap_point *point);
static void expect(int condition, const char *test, const char *what);

int main(void) {
  test_real_clock();
  for (int i = 0; i < WRAP_POINT_COUNT; i++) {
    test_crossing(&wrap_points[i]);
    test_start_after(&wrap_points[i]);
  }
  if (failures) {
    printf("monotonic_test: %d failure%s\n", failures, failures == 1 ? "" : "s");
    return 1;
  }
  printf("monotonic_test: all passed\n");
  return 0;
}

static void test_real_clock(void) {
  struct timespec now;
  clock_gettime(CLOCK_MONOTONIC, &now);
  const int64_t uptime_ms = (int64_t)now.tv_sec * 1000 + now.tv_nsec / 1000000;
  const int64_t ms = monotonic_ms();
  expect(ms >= uptime_ms && ms - uptime_ms < SLACK_MS, "real clock", "matches uptime");
}

static void test_crossing(const struct wrap_point *point) {
  const char *name = point->name;
  monotonic_start_at_ms(point->ms - STEP_MS / 2);
  const int64_t before = monotonic_ms();
  const uint32_t tick_before = monotonic_lvgl_tick();
  usleep(STEP_MS * 1000);
  const int64_t after = monotonic_ms();
  const uint32_t tick_after = monotonic_lvgl_tick();
  expect(before < point->ms && before >= point->ms - STEP_MS / 2, "crossing", name);
  expect(after > point->ms, "crossing, after the wrap", name);
  expect(after - before >= STEP_MS && after - before < STEP_MS + SLACK_MS,
    "crossing, positive difference", name);
  expect(monotonic_us() / 1000 >= after, "crossing, microseconds agree", name);
  expect((int64_t)(uint32_t)(tick_after - tick_before) >= after - before - 1,
    "crossing, LVGL tick difference", name);
  expect((uint32_t)((uint32_t)monotonic_ms() - tick_after) < SLACK_MS,
    "crossing, LVGL tick is the low 32 bits", name);
}

static void test_start_after(const struct wrap_point *point) {
  const char *name = point->name;
  monotonic_start_at_ms(point->ms + 1000);
  const int64_t deadline = monotonic_ms() + STEP_MS;
  expect(monotonic_ms() < deadline, "late start, deadline ahead", name);
  usleep(STEP_MS * 2 * 1000);
  expect(monotonic_ms() >= deadline, "late start, deadline reached", name);
}

static void expect(int condition, const char *test, const char *what) {
  if (condition) return;
  failures++;
  printf("FAIL %s: %s\n", test, what);
}
