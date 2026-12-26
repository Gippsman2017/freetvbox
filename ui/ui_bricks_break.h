#ifndef FREETVBOX_UI_BRICKS_BREAK_H
#define FREETVBOX_UI_BRICKS_BREAK_H

#define BRICKS_BREAK_MS 240
#define BRICKS_BREAK_ART_FRAMES 6
#define BRICKS_BREAK_DRAWN_FRAMES 4
#define BRICKS_BREAK_PIECES 4
#define BRICKS_BREAK_ACROSS 1.25f
#define BRICKS_BREAK_DOWN 1.4f
#define BRICKS_BREAK_FLASH_SHARE 128

struct bricks_break_piece {
  float x;
  float y;
  float width;
  float height;
};

static const struct bricks_break_piece
  bricks_break_pieces[BRICKS_BREAK_DRAWN_FRAMES][BRICKS_BREAK_PIECES] = {
  {{0.0f, 0.0f, 1.0f, 1.0f}},
  {{0.0f, 0.0f, 0.3f, 1.0f}, {0.35f, 0.0f, 0.3f, 1.0f}, {0.7f, 0.0f, 0.3f, 1.0f}},
  {{-0.06f, -0.12f, 0.22f, 0.6f}, {0.3f, 0.5f, 0.2f, 0.55f}, {0.52f, -0.15f, 0.2f, 0.55f},
    {0.84f, 0.45f, 0.22f, 0.6f}},
  {{-0.1f, -0.18f, 0.1f, 0.3f}, {0.25f, 0.85f, 0.1f, 0.3f}, {0.62f, -0.2f, 0.1f, 0.3f},
    {1.0f, 0.82f, 0.1f, 0.3f}},
};

static inline int bricks_break_frame(int left_ms, int frames) {
  const int spent = BRICKS_BREAK_MS - left_ms;
  const int frame = spent * frames / BRICKS_BREAK_MS;
  return frame < frames ? frame : frames - 1;
}

#endif
