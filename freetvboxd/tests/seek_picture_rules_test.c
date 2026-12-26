#include <stdio.h>
#include "ui_seek_picture_rules.h"

static int failures;

static void expect(int condition, const char *name) {
  if (condition) return;
  printf("FAIL %s\n", name);
  failures++;
}

static void test_steady_position(void) {
  expect(ui_seek_steady_position(-1, 500, 8) == 500, "the first time counts as it is");
  expect(ui_seek_steady_position(500, 508, 8) == 508, "forward follows the time");
  expect(ui_seek_steady_position(500, 495, 8) == 500, "forward ignores a small step back");
  expect(ui_seek_steady_position(500, 480, 8) == 480, "forward follows a real jump back");
  expect(ui_seek_steady_position(500, 492, -8) == 492, "rewind follows the time");
  expect(ui_seek_steady_position(500, 505, -8) == 500, "rewind ignores a small step ahead");
  expect(ui_seek_steady_position(500, 540, -8) == 540, "rewind follows a real jump ahead");
}

static void test_ahead(void) {
  expect(ui_seek_ahead_position(100, 2, 1) == 110, "at 2x the next picture is 10 s ahead");
  expect(ui_seek_ahead_position(100, 16, 2) == 132, "at 16x two seconds are 32 s ahead");
  expect(ui_seek_ahead_position(100, -16, 1) == 84, "in rewind ahead is earlier");
}

static void test_places(void) {
  expect(ui_seek_place(0, 3480, 664) == 0, "the start of the bar");
  expect(ui_seek_place(3480, 3480, 664) == 664, "the end of the bar");
  expect(ui_seek_place(9000, 3480, 664) == 664, "past the end stays at the end");
  expect(ui_seek_place(1392, 3480, 664) == 265, "in between it matches the bar");
  expect(ui_seek_place(10, 0, 664) == 0, "no length gives the start");
  expect(ui_seek_place(170000, 172800, 996) == 979, "a two-day length does not overflow");
  expect(ui_seek_picture_x(574, 240, 60, 1280) == 454, "the picture is centred on the place");
  expect(ui_seek_picture_x(100, 240, 60, 1280) == 60, "it stays inside the left margin");
  expect(ui_seek_picture_x(1250, 240, 60, 1280) == 980, "it stays inside the right margin");
}

static void test_views(void) {
  const enum ui_seek_view hidden = UI_SEEK_VIEW_HIDDEN;
  const enum ui_seek_view box = UI_SEEK_VIEW_BOX;
  const enum ui_seek_view picture = UI_SEEK_VIEW_PICTURE;
  expect(ui_seek_view_after(picture, UI_SEEK_PICTURE_NONE, 0) == hidden, "no pictures, no box");
  expect(ui_seek_view_after(hidden, UI_SEEK_PICTURE_READY, 0) == picture, "a picture shows at once");
  expect(ui_seek_view_after(picture, UI_SEEK_PICTURE_NOT_MADE, 0) == box, "not made shows the box");
  expect(ui_seek_view_after(hidden, UI_SEEK_PICTURE_LOADING, 60) == hidden,
    "a short first load shows nothing");
  expect(ui_seek_view_after(picture, UI_SEEK_PICTURE_LOADING, 200) == picture,
    "a short load keeps the last picture");
  expect(ui_seek_view_after(picture, UI_SEEK_PICTURE_LOADING, 400) == box,
    "a long load does not keep an old picture");
  expect(ui_seek_view_after(box, UI_SEEK_PICTURE_LOADING, 0) == box, "the box waits for the picture");
}

int main(void) {
  test_steady_position();
  test_ahead();
  test_places();
  test_views();
  if (failures) return 1;
  printf("seek picture rules: all passed\n");
  return 0;
}
