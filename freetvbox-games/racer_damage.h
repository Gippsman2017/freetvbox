#ifndef FREETVBOX_RACER_DAMAGE_H
#define FREETVBOX_RACER_DAMAGE_H

#include <stddef.h>
#include <stdint.h>
#include "racer_objects.h"
#include "racer_shadow.h"
#include "sprite_core.h"

#define RACER_DAMAGE_FRAMES 3

enum racer_part_look {
  RACER_PART_PANEL_1, RACER_PART_PANEL_2, RACER_PART_PANEL_3, RACER_PART_PANEL_4,
  RACER_PART_GLASS_1, RACER_PART_GLASS_2, RACER_PART_GLASS_3, RACER_PART_GLASS_4,
  RACER_PART_TRIM, RACER_PART_BUMPER, RACER_PART_STRIP, RACER_PART_BRACKET,
  RACER_PART_LAMP, RACER_PART_TWIST, RACER_PART_GLASS_5, RACER_PART_SCRAP, RACER_PART_LOOKS,
};

struct racer_part {
  int look;
  float x;
  float y;
  float size;
  float degrees;
  int dim;
};

struct racer_damage_look {
  int frame;
  struct racer_car_dress dress;
};

int racer_damage_load(const uint8_t *bytes, size_t size, const char *cells);
void racer_damage_free(void);
int racer_damage_ready(void);
size_t racer_damage_bytes(void);
const struct sprite_image *racer_damage_image(enum racer_object object,
  struct racer_damage_look look);
void racer_damage_draw_part(const struct sprite_frame *frame, const struct racer_part *part);
const struct racer_shadow *racer_damage_shadow(enum racer_object object, int frame);

#endif
