#include "racer_damage.h"

#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include "jpeg_decode.h"
#include "sprite_sheet.h"

#define NAME_LIMIT 32
#define DAMAGED 4

struct damaged_object {
  enum racer_object object;
  const char *name;
};

struct damage_art {
  int ready;
  struct sprite_sheet sheet;
  const struct sprite_image *frames[DAMAGED][RACER_DAMAGE_FRAMES];
  struct racer_shadow shadows[DAMAGED][RACER_DAMAGE_FRAMES];
  const struct sprite_image *parts[RACER_PART_LOOKS];
  struct sprite_image dimmed_parts[RACER_PART_LOOKS];
  int parts_dim;
  struct sprite_image shown;
  int shown_slot;
  struct racer_damage_look shown_look;
};

static const struct damaged_object damaged[DAMAGED] = {
  {RACER_OBJECT_BLUE_CAR, "car-blue"}, {RACER_OBJECT_ORANGE_CAR, "car-orange"},
  {RACER_OBJECT_LOG, "log"}, {RACER_OBJECT_CONE, "cone"},
};
static struct damage_art art;

static int cut_sheet(const uint8_t *bytes, size_t size, const char *cells);
static int find_frames(void);
static void make_shadows(void);
static const struct sprite_image *part_in_light(int look, int dim);
static int slot_of(enum racer_object object);
static int frame_within(int frame);
static const struct sprite_image *lit_car(int slot, struct racer_damage_look look);

int racer_damage_load(const uint8_t *bytes, size_t size, const char *cells) {
  racer_damage_free();
  const int failed = !bytes || !cells || cut_sheet(bytes, size, cells) || find_frames();
  if (failed) {
    racer_damage_free();
    return 1;
  }
  make_shadows();
  __atomic_store_n(&art.ready, 1, __ATOMIC_RELEASE);
  return 0;
}

void racer_damage_free(void) {
  for (int slot = 0; slot < DAMAGED; slot++) {
    for (int frame = 0; frame < RACER_DAMAGE_FRAMES; frame++) {
      racer_shadow_free(&art.shadows[slot][frame]);
    }
  }
  for (int look = 0; look < RACER_PART_LOOKS; look++) sprite_image_free(&art.dimmed_parts[look]);
  sprite_image_free(&art.shown);
  sprite_sheet_free(&art.sheet);
  memset(&art, 0, sizeof art);
}

int racer_damage_ready(void) {
  return __atomic_load_n(&art.ready, __ATOMIC_ACQUIRE);
}

size_t racer_damage_bytes(void) {
  size_t pixels = 0;
  size_t bytes = 0;
  for (int i = 0; i < art.sheet.count; i++) {
    pixels += (size_t)art.sheet.images[i].width * (size_t)art.sheet.images[i].height;
  }
  for (int slot = 0; slot < DAMAGED; slot++) {
    for (int frame = 0; frame < RACER_DAMAGE_FRAMES; frame++) {
      bytes += racer_shadow_bytes(&art.shadows[slot][frame]);
    }
  }
  return bytes + pixels * sizeof(uint32_t);
}

const struct sprite_image *racer_damage_image(enum racer_object object,
  struct racer_damage_look look) {
  const int slot = slot_of(object);
  if (slot < 0 || !racer_damage_ready()) return NULL;
  look.frame = frame_within(look.frame);
  if (!racer_objects_lamps(object) || (!look.dress.paint && !look.dress.light)) {
    return art.frames[slot][look.frame];
  }
  return lit_car(slot, look);
}

const struct racer_shadow *racer_damage_shadow(enum racer_object object, int frame) {
  const int slot = slot_of(object);
  if (slot < 0 || !racer_damage_ready()) return NULL;
  const struct racer_shadow *shadow = &art.shadows[slot][frame_within(frame)];
  return shadow->cast_count ? shadow : NULL;
}

void racer_damage_draw_part(const struct sprite_frame *frame, const struct racer_part *part) {
  if (!racer_damage_ready() || part->look < 0 || part->look >= RACER_PART_LOOKS) return;
  const struct sprite_image *image = part_in_light(part->look, part->dim);
  const int longest = image->width > image->height ? image->width : image->height;
  const struct sprite_turn turn = {part->x, part->y, part->size / (float)longest, part->degrees};
  sprite_draw_turned(frame, image, turn, SPRITE_FULL_OPACITY);
}

static const struct sprite_image *part_in_light(int look, int dim) {
  if (!dim) return art.parts[look];
  if (dim != art.parts_dim) {
    for (int i = 0; i < RACER_PART_LOOKS; i++) sprite_image_free(&art.dimmed_parts[i]);
    art.parts_dim = dim;
  }
  struct sprite_image *dimmed = &art.dimmed_parts[look];
  if (!dimmed->pixels && sprite_image_shade(dimmed, art.parts[look], 0x000000, dim)) {
    sprite_image_free(dimmed);
    return art.parts[look];
  }
  return dimmed;
}

static int cut_sheet(const uint8_t *bytes, size_t size, const char *cells) {
  static struct sprite_layout layout;
  if (sprite_layout_parse(cells, &layout)) return 1;
  uint32_t *atlas = NULL;
  int width = 0;
  int height = 0;
  if (jpeg_decode(bytes, size, &atlas, &width, &height)) return 1;
  const int failed = sprite_sheet_cut(&art.sheet, atlas, width, height, &layout, 1.0f);
  free(atlas);
  return failed;
}

static int find_frames(void) {
  char name[NAME_LIMIT];
  for (int slot = 0; slot < DAMAGED; slot++) {
    for (int frame = 0; frame < RACER_DAMAGE_FRAMES; frame++) {
      snprintf(name, sizeof name, "%s-hit-%d", damaged[slot].name, frame + 1);
      art.frames[slot][frame] = sprite_sheet_find(&art.sheet, name);
      if (!art.frames[slot][frame]) return 1;
    }
  }
  for (int look = 0; look < RACER_PART_LOOKS; look++) {
    snprintf(name, sizeof name, "part-%d", look + 1);
    art.parts[look] = sprite_sheet_find(&art.sheet, name);
    if (!art.parts[look]) return 1;
  }
  return 0;
}

static void make_shadows(void) {
  static const struct racer_shadow_form log_form = {.body = RACER_SHADOW_SOLID, .wreck = 1};
  static const struct racer_shadow_form cone_form = {.body = RACER_SHADOW_THIN, .leaps = 1};
  for (int frame = 0; frame < RACER_DAMAGE_FRAMES; frame++) {
    for (int slot = 0; slot < DAMAGED; slot++) {
      if (racer_objects_lamps(damaged[slot].object)) continue;
      racer_shadow_make(&art.shadows[slot][frame], art.frames[slot][frame],
        damaged[slot].object == RACER_OBJECT_CONE ? &cone_form : &log_form);
    }
  }
}

static int slot_of(enum racer_object object) {
  for (int slot = 0; slot < DAMAGED; slot++) {
    if (damaged[slot].object == object) return slot;
  }
  return -1;
}

static int frame_within(int frame) {
  if (frame < 0) return 0;
  return frame < RACER_DAMAGE_FRAMES ? frame : RACER_DAMAGE_FRAMES - 1;
}

static const struct sprite_image *lit_car(int slot, struct racer_damage_look look) {
  const int same = art.shown.pixels && art.shown_slot == slot &&
    !memcmp(&art.shown_look, &look, sizeof look);
  if (same) return &art.shown;
  const struct sprite_image *day = art.frames[slot][look.frame];
  sprite_image_free(&art.shown);
  if (racer_objects_dress_car(&art.shown, day, damaged[slot].object, look.dress)) {
    sprite_image_free(&art.shown);
    return day;
  }
  art.shown_slot = slot;
  art.shown_look = look;
  return &art.shown;
}
