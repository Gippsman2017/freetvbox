#include <stdlib.h>
#include "ui_seek_picture_rules.h"

#define WOBBLE_SECONDS 8
#define PICTURE_STEP_SECONDS 10
#define FIRST_PICTURE_WAIT_MS 200
#define NEXT_PICTURE_WAIT_MS 400
#define PLACE_STEPS 1000

int ui_seek_steady_position(int held, int position, int speed) {
  if (held < 0) return position;
  const int back = speed > 0 ? held - position : position - held;
  return back > 0 && back <= WOBBLE_SECONDS ? held : position;
}

int ui_seek_ahead_position(int position, int speed, int step) {
  const int stride = abs(speed) > PICTURE_STEP_SECONDS ? abs(speed) : PICTURE_STEP_SECONDS;
  return position + (speed > 0 ? stride : -stride) * step;
}

int ui_seek_place(int position, int length, int width) {
  if (length <= 0 || position <= 0) return 0;
  const int inside = position > length ? length : position;
  const int steps = (int)((int64_t)inside * PLACE_STEPS / length);
  return width * steps / PLACE_STEPS;
}

int ui_seek_picture_x(int centre, int width, int margin, int screen_width) {
  const int x = centre - width / 2;
  const int last = screen_width - margin - width;
  if (x < margin) return margin;
  return x > last ? last : x;
}

enum ui_seek_view ui_seek_view_after(enum ui_seek_view shown, enum ui_seek_picture_state state,
  int waited_ms) {
  if (state == UI_SEEK_PICTURE_NONE) return UI_SEEK_VIEW_HIDDEN;
  if (state == UI_SEEK_PICTURE_READY) return UI_SEEK_VIEW_PICTURE;
  if (state == UI_SEEK_PICTURE_NOT_MADE) return UI_SEEK_VIEW_BOX;
  const int patience_ms = shown == UI_SEEK_VIEW_PICTURE
    ? NEXT_PICTURE_WAIT_MS
    : FIRST_PICTURE_WAIT_MS;
  return waited_ms < patience_ms ? shown : UI_SEEK_VIEW_BOX;
}
