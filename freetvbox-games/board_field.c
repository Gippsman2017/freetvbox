#include "board_field.h"

#include <stdlib.h>
#include <string.h>
#ifdef __linux__
#include <sys/resource.h>
#include <sys/syscall.h>
#include <unistd.h>
#endif
#include "jpeg_decode.h"

#define LOADER_NICE 19
#define NO_FIELD (-1)

static void settle_loader(struct board_field_shelf *shelf);
static int slot_holding(const struct board_field_shelf *shelf, int field);
static void load_later(struct board_field_shelf *shelf, int field);
static void *load_in_thread(void *argument);
static void lower_loader_priority(void);
static int load_field(struct board_field_shelf *shelf, int slot, int field);
static int next_field(const struct board_field_shelf *shelf, int field);

int board_field_start(struct board_field_shelf *shelf, const uint8_t *const *bytes,
  const size_t *sizes, int count, int width, int height, int wraps) {
  memset(shelf, 0, sizeof *shelf);
  shelf->slot_fields[0] = NO_FIELD;
  shelf->slot_fields[1] = NO_FIELD;
  shelf->shown_slot = NO_FIELD;
  if (count <= 0 || count > BOARD_FIELD_LIMIT) return 1;
  shelf->count = count;
  shelf->width = width;
  shelf->height = height;
  shelf->wraps = wraps;
  for (int i = 0; i < count; i++) {
    shelf->bytes[i] = bytes[i];
    shelf->sizes[i] = sizes[i];
  }
  if (load_field(shelf, 0, 0)) return 1;
  shelf->slot_fields[0] = 0;
  shelf->shown_slot = 0;
  return 0;
}

const struct sprite_image *board_field_show(struct board_field_shelf *shelf, int field) {
  settle_loader(shelf);
  if (field < 0 || field >= shelf->count) return NULL;
  const int held = slot_holding(shelf, field);
  if (held != NO_FIELD) {
    shelf->shown_slot = held;
    const int next = next_field(shelf, field);
    if (next != NO_FIELD && slot_holding(shelf, next) == NO_FIELD) load_later(shelf, next);
  } else {
    load_later(shelf, field);
  }
  return shelf->shown_slot == NO_FIELD ? NULL : &shelf->slots[shelf->shown_slot];
}

void board_field_wait(struct board_field_shelf *shelf) {
  if (!shelf->loading) return;
  pthread_join(shelf->loader, NULL);
  shelf->loading = 0;
  __atomic_store_n(&shelf->loaded, 1, __ATOMIC_RELEASE);
  settle_loader(shelf);
}

void board_field_stop(struct board_field_shelf *shelf) {
  if (shelf->loading) pthread_join(shelf->loader, NULL);
  for (int slot = 0; slot < BOARD_FIELD_SLOTS; slot++) sprite_image_free(&shelf->slots[slot]);
  for (int i = 0; i < shelf->count; i++) free((void *)shelf->bytes[i]);
  memset(shelf, 0, sizeof *shelf);
}

static void settle_loader(struct board_field_shelf *shelf) {
  if (!__atomic_load_n(&shelf->loaded, __ATOMIC_ACQUIRE)) return;
  if (shelf->loading) pthread_join(shelf->loader, NULL);
  shelf->loading = 0;
  shelf->loaded = 0;
  if (!shelf->load_failed) shelf->slot_fields[shelf->loading_slot] = shelf->loading_field;
}

static int slot_holding(const struct board_field_shelf *shelf, int field) {
  for (int slot = 0; slot < BOARD_FIELD_SLOTS; slot++) {
    if (shelf->slot_fields[slot] == field) return slot;
  }
  return NO_FIELD;
}

static void load_later(struct board_field_shelf *shelf, int field) {
  if (shelf->loading || shelf->load_failed) return;
  const int slot = shelf->shown_slot == 0 ? 1 : 0;
  shelf->slot_fields[slot] = NO_FIELD;
  sprite_image_free(&shelf->slots[slot]);
  shelf->loading_slot = slot;
  shelf->loading_field = field;
  shelf->loaded = 0;
  shelf->loading = !pthread_create(&shelf->loader, NULL, load_in_thread, shelf);
  if (shelf->loading) return;
  shelf->load_failed = load_field(shelf, slot, field);
  __atomic_store_n(&shelf->loaded, 1, __ATOMIC_RELEASE);
  settle_loader(shelf);
}

static void *load_in_thread(void *argument) {
  struct board_field_shelf *shelf = argument;
  lower_loader_priority();
  shelf->load_failed = load_field(shelf, shelf->loading_slot, shelf->loading_field);
  __atomic_store_n(&shelf->loaded, 1, __ATOMIC_RELEASE);
  return NULL;
}

static void lower_loader_priority(void) {
#ifdef __linux__
  setpriority(PRIO_PROCESS, (id_t)syscall(SYS_gettid), LOADER_NICE);
#endif
}

static int load_field(struct board_field_shelf *shelf, int slot, int field) {
  uint32_t *pixels = NULL;
  int width = 0;
  int height = 0;
  if (!shelf->bytes[field] || jpeg_decode(shelf->bytes[field], shelf->sizes[field], &pixels,
    &width, &height)) return 1;
  struct sprite_image *image = &shelf->slots[slot];
  int failed = 0;
  if (width == shelf->width && height == shelf->height) {
    *image = (struct sprite_image){pixels, width, height, 1, NULL, NULL};
    const size_t count = (size_t)width * (size_t)height;
    for (size_t i = 0; i < count; i++) pixels[i] |= SPRITE_OPAQUE;
    pixels = NULL;
  } else {
    failed = sprite_image_make(image, shelf->width, shelf->height);
    if (!failed) {
      sprite_scale(pixels, width, height, width, image->pixels, image->width, image->height);
      const size_t count = (size_t)image->width * (size_t)image->height;
      for (size_t i = 0; i < count; i++) image->pixels[i] |= SPRITE_OPAQUE;
      image->opaque = 1;
    }
  }
  free(pixels);
  return failed;
}

static int next_field(const struct board_field_shelf *shelf, int field) {
  if (field + 1 < shelf->count) return field + 1;
  return shelf->wraps && shelf->count > 1 ? 0 : NO_FIELD;
}
