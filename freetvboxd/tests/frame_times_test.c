#include <stdio.h>
#include <string.h>
#include "frame_times.h"

static int failures;
static struct frame_times times;
static char line[512];

static void test_entry_frame_dropped(void);
static void test_scene_change_reports(void);
static void test_interval_reports(void);
static void test_spread(void);
static void test_full_window_reports(void);
static int add(const char *scene, uint32_t render_us, uint32_t blit_us, uint32_t now_ms);
static int has(const char *field);
static void expect(int condition, const char *test, const char *what);

int main(void) {
  test_entry_frame_dropped();
  test_scene_change_reports();
  test_interval_reports();
  test_spread();
  test_full_window_reports();
  if (failures) {
    fprintf(stderr, "frame_times_test: %d failure%s\n", failures, failures == 1 ? "" : "s");
    return 1;
  }
  printf("frame_times_test: ok\n");
  return 0;
}

static void test_entry_frame_dropped(void) {
  const char *test = "entry frame";
  memset(&times, 0, sizeof times);
  expect(!add("game:runner", 15000, 4500, 0), test, "no line on entry");
  expect(times.count == 0, test, "the full redraw on entry is not counted");
  expect(!add("game:runner", 4000, 4500, 20), test, "no line mid window");
  expect(times.count == 1, test, "the next frame is counted");
}

static void test_scene_change_reports(void) {
  const char *test = "scene change";
  memset(&times, 0, sizeof times);
  add("cover", 9000, 4500, 0);
  add("cover", 9000, 4500, 20);
  expect(add("game:golf", 15000, 4500, 40), test, "leaving the cover writes its line");
  expect(has("SCENE=cover ") && has("FRAMES=1 "), test, "the line names the cover");
  expect(!add(NULL, 0, 0, 60) && !times.scene, test, "a game with no frames writes nothing");
  expect(!add(NULL, 0, 0, 80), test, "no scene writes nothing");
}

static void test_interval_reports(void) {
  const char *test = "interval";
  memset(&times, 0, sizeof times);
  add("game:snake", 1000, 4000, 0);
  int lines = 0;
  for (uint32_t now = 20; now <= FRAME_TIMES_REPORT_MS; now += 20) {
    lines += add("game:snake", 1000, 4000, now);
  }
  expect(lines == 1, test, "one line after the interval");
  expect(has("SCENE=game:snake UI_HEIGHT=720 FRAMES=500 "), test, "the line counts 500 frames");
  expect(times.count == 0, test, "the window restarts");
}

static void test_spread(void) {
  const char *test = "spread";
  memset(&times, 0, sizeof times);
  add("game:racer", 0, 0, 0);
  for (uint32_t i = 1; i <= 100; i++) add("game:racer", i * 100, 4000 + i, i);
  add("screensaver", 0, 0, 200);
  expect(has("RENDER_US_MEAN=5050 RENDER_US_P95=9500 RENDER_US_MAX=10000 "), test,
    "render mean, p95 and max");
  expect(has("BLIT_US_MEAN=4050 BLIT_US_P95=4095 BLIT_US_MAX=4100 "), test, "blit mean, p95, max");
  expect(has("FRAME_US_P95=13595 FRAME_US_MAX=14100"), test, "frame is render plus blit");
}

static void test_full_window_reports(void) {
  const char *test = "full window";
  memset(&times, 0, sizeof times);
  add("game:bricks", 1000, 4000, 0);
  int lines = 0;
  for (uint32_t i = 0; i < FRAME_TIMES_CAPACITY; i++) lines += add("game:bricks", 1000, 4000, 1);
  expect(lines == 1 && has("FRAMES=1024 "), test, "a full window writes its line early");
}

static int add(const char *scene, uint32_t render_us, uint32_t blit_us, uint32_t now_ms) {
  const struct frame_sample sample = {render_us, render_us / 4, blit_us};
  return frame_times_add(&times, scene, 720, sample, now_ms, line, sizeof line);
}

static int has(const char *field) {
  return strstr(line, field) != NULL;
}

static void expect(int condition, const char *test, const char *what) {
  if (condition) return;
  fprintf(stderr, "frame_times_test %s: %s\n  %s\n", test, what, line);
  failures++;
}
