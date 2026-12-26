#ifndef FREETVBOX_RACER_SHADOW_H
#define FREETVBOX_RACER_SHADOW_H

#include <stddef.h>
#include <stdint.h>
#include "sprite_core.h"

#define RACER_SHADOW_SOFT_STEPS 6
#define RACER_SHADOW_LEVELS 5

enum racer_shadow_body { RACER_SHADOW_THIN, RACER_SHADOW_SOLID };

struct racer_shadow_form {
  enum racer_shadow_body body;
  int leaps;
  int wreck;
  int painted_contact;
  float foot;
  float lift;
};

struct racer_shadow_mask {
  uint8_t *cover;
  uint16_t *spans;
  int width;
  int height;
};

struct racer_shadow_shape {
  struct racer_shadow_mask levels[RACER_SHADOW_LEVELS];
  int level_count;
  float left;
  float above;
  float reach;
};

struct racer_shadow {
  struct racer_shadow_shape contact;
  struct racer_shadow_shape cast[RACER_SHADOW_SOFT_STEPS];
  int cast_count;
  float image_width;
  float drift;
};

struct racer_shadow_place {
  float centre;
  float ground;
  float width;
  float lift;
};

struct racer_shadow_light {
  float drift;
  int strength;
};

int racer_shadow_make(struct racer_shadow *shadow, const struct sprite_image *image,
  const struct racer_shadow_form *form);
void racer_shadow_free(struct racer_shadow *shadow);
size_t racer_shadow_bytes(const struct racer_shadow *shadow);
int racer_shadow_open(int width, int height);
void racer_shadow_close(void);
void racer_shadow_cast(const struct racer_shadow *shadow, const struct racer_shadow_place *place,
  const struct racer_shadow_light *light);
void racer_shadow_cast_bar(struct sprite_rect bar, int radius, int strength);
void racer_shadow_clear_rows(int from, int to);
void racer_shadow_lay(const struct sprite_frame *frame);
size_t racer_shadow_take_pixel_count(void);

#endif
