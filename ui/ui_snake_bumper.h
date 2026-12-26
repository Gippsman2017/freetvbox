#ifndef FREETVBOX_UI_SNAKE_BUMPER_H
#define FREETVBOX_UI_SNAKE_BUMPER_H

#include <stdint.h>

#define SNAKE_BUMPER_COLOUR 0xff5fa2U
#define SNAKE_BUMPER_LIT_COLOUR 0xf2f5f7U
#define SNAKE_BUMPER_USED_COLOUR 0x3d4853U
#define SNAKE_BUMP_SPARK_COLOUR 0xffd166U
#define SNAKE_BUMP_FRAMES 3
#define SNAKE_BUMP_SPARKS 3
#define SNAKE_BUMP_TOUCH 0
#define SNAKE_BUMP_SQUASH 1
#define SNAKE_BUMP_STRETCH 2
#define SNAKE_BUMP_TOUCH_MS 25

struct snake_bump_frame {
  float along;
  float across;
};

struct snake_bump_spark {
  float degrees;
  float near;
  float far;
};

void snake_bumper_glyph(uint32_t *pixels, int width, int height, uint32_t colour);
struct snake_bump_frame snake_bump_frame(int frame);
const struct snake_bump_spark *snake_bump_sparks(int frame);

#endif
