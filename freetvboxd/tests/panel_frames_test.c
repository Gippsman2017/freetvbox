#include <stdio.h>
#include <string.h>
#include "panel_frames.h"

static int failures;
static struct panel_frames run;
static char line[256];

static int add(int moving, uint32_t now_ms, uint32_t refresh, uint32_t late_blits);
static void expect_line(const char *wanted, const char *what);
static void expect(int condition, const char *what);
static void test_smooth_motion(void);
static void test_missed_refresh(void);
static void test_later_frame(void);
static void test_no_motion(void);

int main(void) {
  test_smooth_motion();
  test_missed_refresh();
  test_later_frame();
  test_no_motion();
  if (failures) return 1;
  printf("panel frames: all passed\n");
  return 0;
}

static void test_smooth_motion(void) {
  for (uint32_t i = 0; i < 10; i++) expect(!add(1, 1000 + i * 20, 50 + i, 0), "no line in the motion");
  expect(add(0, 1200, 60, 0), "the last frame writes the line of a motion under a second");
  expect_line("FREETVBOXD UI PANEL FRAMES=11 FPS=50 MS=200 LONGEST_GAP_MS=20 HELD=0 LATE_BLITS=0 "
    "STALE_BUFFERS=0 UI_HEIGHT=720", "a smooth motion has 50 frames a second");
}

static void test_missed_refresh(void) {
  add(1, 2000, 100, 0);
  add(1, 2020, 101, 0);
  add(1, 2060, 103, 1);
  expect(add(0, 2080, 104, 1), "a motion with a missed refresh writes its line");
  expect_line("FREETVBOXD UI PANEL FRAMES=4 FPS=38 MS=80 LONGEST_GAP_MS=40 HELD=1 LATE_BLITS=1 "
    "STALE_BUFFERS=0 UI_HEIGHT=720", "the missed refresh and the late copy are counted");
}

static void test_later_frame(void) {
  add(1, 3000, 150, 0);
  add(1, 3020, 151, 0);
  expect(add(0, 8000, 400, 0), "a frame long after the motion writes the line");
  expect_line("FREETVBOXD UI PANEL FRAMES=2 FPS=50 MS=20 LONGEST_GAP_MS=20 HELD=0 LATE_BLITS=0 "
    "STALE_BUFFERS=0 UI_HEIGHT=720", "and is not a part of it");
}

static void test_no_motion(void) {
  expect(!add(0, 9000, 450, 0) && !add(0, 9020, 451, 0), "frames with no motion write nothing");
}

static int add(int moving, uint32_t now_ms, uint32_t refresh, uint32_t late_blits) {
  const struct panel_frame frame = {.moving = moving, .ui_height = 720, .now_ms = now_ms,
    .refresh = refresh, .late_blits = late_blits};
  return panel_frames_add(&run, &frame, line, sizeof line);
}

static void expect_line(const char *wanted, const char *what) {
  expect(!strcmp(line, wanted), what);
}

static void expect(int condition, const char *what) {
  if (condition) return;
  failures++;
  printf("FAIL %s: %s\n", what, line);
}
