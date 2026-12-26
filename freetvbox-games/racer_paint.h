#ifndef FREETVBOX_RACER_PAINT_H
#define FREETVBOX_RACER_PAINT_H

#include "sprite_core.h"

#define RACER_PAINTS 4

enum racer_painted_car { RACER_PAINTED_BLUE_CAR, RACER_PAINTED_ORANGE_CAR, RACER_PAINTED_CARS };

void racer_paint_body(struct sprite_image *image, enum racer_painted_car car, int paint,
  struct sprite_area body);

#endif
