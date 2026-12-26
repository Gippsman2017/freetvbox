#include <math.h>
#include <stdlib.h>
#include <string.h>
#include "fonts.h"
#include "ui_kids_intro.h"
#include "ui_kids_intro_paint.h"

#define MENU_WAIT_MS 600
#define SOUND_START_MS 120
#define CLOCK_ROUND_MS 60000
#define LETTER_SPACING_EM -0.02f
#define NAME_LENGTH 14
#define CORE_LEAST 24
#define DIRTY_LIMIT 48
#define JOIN_WASTE ui_px(48)

struct placed {
  int id;
  enum ui_kids_shape_kind kind;
  int letter;
  int shift;
  float scale;
  struct ui_kids_box box;
  struct ui_kids_area area;
};

struct picture_of_frame {
  uint32_t background;
  int count;
  struct placed shapes[UI_KIDS_INTRO_SHAPES];
};

struct letter_mask {
  struct ui_kids_mask mask;
  uint8_t *shades;
  int left;
  int up;
};

static struct ui_kids_intro_host host;
static lv_obj_t *overlay;
static int animation;
static int hold_ms;
static int moving;
static int drawn_ms;
static int sound_wanted;
static uint32_t begun;
static struct ui_kids_word word;
static struct letter_mask letters[UI_KIDS_INTRO_LETTERS];
static struct ui_kids_ending ending;
static uint32_t *photo_pixels;
static struct ui_kids_photo photo;
static struct picture_of_frame shown;
static struct ui_kids_area dirty[DIRTY_LIMIT];
static int dirty_count;

static void build_overlay(void);
static void cover_all(lv_event_t *event);
static int32_t each_millisecond(const lv_anim_t *clock);
static void step(void *variable, int32_t value);
static void wait_for_menu(int elapsed_ms);
static int music_started_ago(int may_wait);
static void stop_music(void);
static void start_moving(int begun_ago_ms);
static void show_moment(int elapsed_ms);
static int take_photo(void);
static void show_frame(const struct ui_kids_frame *frame);
static struct placed place(const struct ui_kids_shape *shape);
static struct ui_kids_area rounded_area(const struct ui_kids_box *box);
static void mark_changes(const struct picture_of_frame *before,
  const struct picture_of_frame *after);
static int same_order(const struct picture_of_frame *before,
  const struct picture_of_frame *after);
static const struct placed *find_shape(const struct picture_of_frame *frame, int id);
static int same_shape(const struct placed *a, const struct placed *b);
static void mark_move(const struct placed *before, const struct placed *after);
static int shared_core(const struct placed *a, const struct placed *b, struct ui_kids_area *core);
static void mark_around(struct ui_kids_area whole, struct ui_kids_area core);
static void mark(struct ui_kids_area area);
static int join_waste(struct ui_kids_area a, struct ui_kids_area b);
static struct ui_kids_area joined(struct ui_kids_area a, struct ui_kids_area b);
static int pixels_in(struct ui_kids_area area);
static void redraw_marked(void);
static void paint(lv_event_t *event);
static void paint_shape(const struct ui_kids_canvas *canvas, const struct placed *shape);
static void draw_letters(void);
static void keep_letter(struct letter_mask *kept, lv_font_glyph_dsc_t *glyph);
static void free_pictures(void);
static float unit(void);
static int whole_px(float design);

void ui_kids_intro_play(const struct ui_kids_intro_host *wanted, int which, int black_ms) {
  ui_kids_intro_end();
  host = *wanted;
  animation = which;
  hold_ms = black_ms > 0 ? black_ms : 0;
  moving = 0;
  shown = (struct picture_of_frame){.count = 0};
  sound_wanted = animation >= 0 && host.sound &&
    host.sound->prepare(ui_kids_intro_name(animation));
  build_overlay();
  if (animation >= 0) draw_letters();
  begun = lv_tick_get();
  lv_anim_t clock;
  lv_anim_init(&clock);
  lv_anim_set_var(&clock, overlay);
  lv_anim_set_values(&clock, 0, CLOCK_ROUND_MS);
  lv_anim_set_duration(&clock, CLOCK_ROUND_MS);
  lv_anim_set_repeat_count(&clock, LV_ANIM_REPEAT_INFINITE);
  lv_anim_set_path_cb(&clock, each_millisecond);
  lv_anim_set_exec_cb(&clock, step);
  lv_anim_start(&clock);
}

void ui_kids_intro_end(void) {
  if (!overlay) return;
  stop_music();
  lv_anim_delete(overlay, step);
  lv_obj_delete(overlay);
  overlay = NULL;
  moving = 0;
  free_pictures();
  host.ended();
}

int ui_kids_intro_showing(void) {
  return overlay != NULL;
}

int ui_kids_intro_moving(void) {
  return moving;
}

const char *ui_kids_intro_playing_name(void) {
  return animation >= 0 ? ui_kids_intro_name(animation) : "ending";
}

int ui_kids_intro_at_ms(void) {
  return moving ? (int)lv_tick_elaps(begun) : 0;
}

int ui_kids_intro_drawn_ms(void) {
  return drawn_ms;
}

static void build_overlay(void) {
  overlay = lv_obj_create(lv_obj_get_parent(host.menu));
  lv_obj_remove_style_all(overlay);
  lv_obj_set_size(overlay, SCREEN_WIDTH, SCREEN_HEIGHT);
  lv_obj_remove_flag(overlay, LV_OBJ_FLAG_SCROLLABLE);
  lv_obj_add_event_cb(overlay, cover_all, LV_EVENT_COVER_CHECK | LV_EVENT_PREPROCESS, NULL);
  lv_obj_add_event_cb(overlay, paint, LV_EVENT_DRAW_MAIN, NULL);
  lv_obj_move_to_index(overlay, lv_obj_get_index(host.menu) + 1);
}

static void cover_all(lv_event_t *event) {
  lv_event_set_cover_res(event, LV_COVER_RES_COVER);
  lv_event_stop_processing(event);
}

static int32_t each_millisecond(const lv_anim_t *clock) {
  return clock->act_time;
}

static void step(void *variable, int32_t value) {
  (void)variable;
  (void)value;
  const int elapsed_ms = (int)lv_tick_elaps(begun);
  if (!host.allowed()) ui_kids_intro_end();
  else if (moving) show_moment(elapsed_ms);
  else wait_for_menu(elapsed_ms);
}

static void wait_for_menu(int elapsed_ms) {
  const int ready = host.menu_ready();
  const int last_ms = hold_ms + MENU_WAIT_MS;
  const int menu_last_ms = sound_wanted ? last_ms - SOUND_START_MS : last_ms;
  if (elapsed_ms < hold_ms || (!ready && elapsed_ms < menu_last_ms)) return;
  const int begun_ago_ms = music_started_ago(elapsed_ms < last_ms);
  if (begun_ago_ms >= 0) start_moving(begun_ago_ms);
}

static int music_started_ago(int may_wait) {
  if (!sound_wanted) return 0;
  int starts_in_ms = 0;
  const enum ui_kids_sound state = host.sound->state(&starts_in_ms);
  if (state == UI_KIDS_SOUND_PLAYS && starts_in_ms <= 0) return -starts_in_ms;
  if (state == UI_KIDS_SOUND_READY) host.sound->start();
  if (may_wait && state != UI_KIDS_SOUND_NONE) return -1;
  stop_music();
  return 0;
}

static void stop_music(void) {
  if (sound_wanted) host.sound->stop();
  sound_wanted = 0;
}

static void start_moving(int begun_ago_ms) {
  const int needs_menu_now = animation == UI_KIDS_INTRO_ENDING_ONLY;
  if (needs_menu_now && !take_photo()) {
    ui_kids_intro_end();
    return;
  }
  moving = 1;
  begun = lv_tick_get() - (uint32_t)begun_ago_ms;
  show_moment(begun_ago_ms);
}

static void show_moment(int elapsed_ms) {
  drawn_ms = elapsed_ms;
  const int film_ms = animation >= 0 ? ui_kids_intro_film_ms(animation) : 0;
  const int blank = animation >= 0 && elapsed_ms >= ui_kids_intro_blank_ms(animation);
  struct ui_kids_frame frame = {.background = 0, .count = 0};
  if (blank && !photo_pixels) {
    show_frame(&frame);
    if (!take_photo()) ui_kids_intro_end();
    return;
  }
  if (elapsed_ms >= film_ms && elapsed_ms - film_ms >= ui_kids_intro_ending_ms(&ending)) {
    ui_kids_intro_end();
    return;
  }
  if (elapsed_ms < film_ms) ui_kids_intro_film(animation, elapsed_ms, &word, &frame);
  else ui_kids_intro_ending(&ending, elapsed_ms - film_ms, &frame);
  show_frame(&frame);
}

static int take_photo(void) {
  host.menu_ready();
  host.describe(&ending);
  if (!ui_kids_intro_ending_ms(&ending)) return 0;
  const uint32_t row_bytes = (uint32_t)SCREEN_WIDTH * sizeof *photo_pixels;
  const uint32_t size = row_bytes * (uint32_t)SCREEN_HEIGHT;
  photo_pixels = malloc(size);
  if (!photo_pixels) return 0;
  lv_draw_buf_t buffer;
  lv_draw_buf_init(&buffer, (uint32_t)SCREEN_WIDTH, (uint32_t)SCREEN_HEIGHT,
    LV_COLOR_FORMAT_ARGB8888, row_bytes, photo_pixels, size);
  photo = (struct ui_kids_photo){photo_pixels, SCREEN_WIDTH, SCREEN_HEIGHT};
  return lv_snapshot_take_to_draw_buf(host.menu, LV_COLOR_FORMAT_ARGB8888, &buffer) ==
    LV_RESULT_OK;
}

static void show_frame(const struct ui_kids_frame *frame) {
  static struct picture_of_frame next;
  next.background = frame->background;
  next.count = 0;
  for (int i = 0; i < frame->count; i++) {
    const struct placed placed = place(&frame->shapes[i]);
    if (!ui_kids_area_empty(placed.area)) next.shapes[next.count++] = placed;
  }
  mark_changes(&shown, &next);
  shown = next;
}

static struct placed place(const struct ui_kids_shape *shape) {
  struct placed placed = {.id = shape->id, .kind = shape->kind, .letter = shape->letter,
    .shift = whole_px(shape->shift), .scale = shape->scale};
  placed.box = (struct ui_kids_box){shape->x * unit(), shape->y * unit(), shape->width * unit(),
    shape->height * unit(), shape->corner * unit(), shape->degrees, shape->colour};
  if (shape->kind == UI_KIDS_SHAPE_LETTER) {
    const struct letter_mask *letter = &letters[shape->letter];
    const int left = whole_px(shape->x) + letter->left;
    const int top = whole_px(shape->y) - letter->up;
    placed.box.x = 0;
    placed.box.y = 0;
    placed.area = ui_kids_area_shared((struct ui_kids_area){left, top, left + letter->mask.width,
      top + letter->mask.height},
      (struct ui_kids_area){0, 0, SCREEN_WIDTH, whole_px(UI_KIDS_INTRO_LETTER_FLOOR)});
  } else if (shape->kind == UI_KIDS_SHAPE_PIECE) {
    placed.area = rounded_area(&placed.box);
    placed.area.top += placed.shift;
  } else {
    placed.area = ui_kids_area_of(&placed.box);
  }
  placed.area = ui_kids_area_shared(placed.area,
    (struct ui_kids_area){0, 0, SCREEN_WIDTH, SCREEN_HEIGHT});
  return placed;
}

static struct ui_kids_area rounded_area(const struct ui_kids_box *box) {
  return (struct ui_kids_area){(int)lroundf(box->x - box->width / 2),
    (int)lroundf(box->y - box->height / 2), (int)lroundf(box->x + box->width / 2),
    (int)lroundf(box->y + box->height / 2)};
}

static void mark_changes(const struct picture_of_frame *before,
  const struct picture_of_frame *after) {
  if (before->background != after->background) {
    lv_obj_invalidate(overlay);
    return;
  }
  const int ordered = same_order(before, after);
  for (int i = 0; i < before->count; i++) {
    if (!find_shape(after, before->shapes[i].id)) mark(before->shapes[i].area);
  }
  for (int i = 0; i < after->count; i++) {
    const struct placed *now = &after->shapes[i];
    const struct placed *old = find_shape(before, now->id);
    if (!old || !ordered) mark(now->area);
    if (old && !ordered) mark(old->area);
    if (old && ordered && !same_shape(old, now)) mark_move(old, now);
  }
  redraw_marked();
}

static int same_order(const struct picture_of_frame *before,
  const struct picture_of_frame *after) {
  const struct placed *last = before->shapes;
  for (int i = 0; i < after->count; i++) {
    const struct placed *old = find_shape(before, after->shapes[i].id);
    if (!old) continue;
    if (old < last) return 0;
    last = old;
  }
  return 1;
}

static const struct placed *find_shape(const struct picture_of_frame *frame, int id) {
  for (int i = 0; i < frame->count; i++) if (frame->shapes[i].id == id) return &frame->shapes[i];
  return NULL;
}

static int same_shape(const struct placed *a, const struct placed *b) {
  return a->shift == b->shift && a->scale == b->scale && !memcmp(&a->box, &b->box, sizeof a->box) &&
    !memcmp(&a->area, &b->area, sizeof a->area);
}

static void mark_move(const struct placed *before, const struct placed *after) {
  struct ui_kids_area core;
  if (shared_core(before, after, &core)) {
    mark_around(before->area, core);
    mark_around(after->area, core);
    return;
  }
  mark(before->area);
  mark(after->area);
}

static int shared_core(const struct placed *a, const struct placed *b,
  struct ui_kids_area *core) {
  const int level = a->kind == UI_KIDS_SHAPE_BOX && a->box.degrees == 0 && b->box.degrees == 0;
  if (!level || a->box.colour != b->box.colour) return 0;
  const int inset = (int)ceilf(fmaxf(a->box.corner, b->box.corner)) + 1;
  *core = ui_kids_area_shared(a->area, b->area);
  core->left += inset;
  core->top += inset;
  core->right -= inset;
  core->bottom -= inset;
  return core->right - core->left >= CORE_LEAST && core->bottom - core->top >= CORE_LEAST;
}

static void mark_around(struct ui_kids_area whole, struct ui_kids_area core) {
  mark((struct ui_kids_area){whole.left, whole.top, whole.right, core.top});
  mark((struct ui_kids_area){whole.left, core.bottom, whole.right, whole.bottom});
  mark((struct ui_kids_area){whole.left, core.top, core.left, core.bottom});
  mark((struct ui_kids_area){core.right, core.top, whole.right, core.bottom});
}

static void mark(struct ui_kids_area area) {
  if (ui_kids_area_empty(area)) return;
  int nearest = -1;
  int least = JOIN_WASTE * JOIN_WASTE;
  for (int i = 0; i < dirty_count; i++) {
    const int waste = join_waste(dirty[i], area);
    if (waste > least && !(dirty_count == DIRTY_LIMIT && nearest < 0)) continue;
    nearest = i;
    least = waste;
  }
  if (nearest < 0) {
    dirty[dirty_count++] = area;
    return;
  }
  const struct ui_kids_area whole = joined(dirty[nearest], area);
  dirty[nearest] = dirty[--dirty_count];
  mark(whole);
}

static int join_waste(struct ui_kids_area a, struct ui_kids_area b) {
  return pixels_in(joined(a, b)) - pixels_in(a) - pixels_in(b);
}

static struct ui_kids_area joined(struct ui_kids_area a, struct ui_kids_area b) {
  return (struct ui_kids_area){LV_MIN(a.left, b.left), LV_MIN(a.top, b.top),
    LV_MAX(a.right, b.right), LV_MAX(a.bottom, b.bottom)};
}

static int pixels_in(struct ui_kids_area area) {
  return (area.right - area.left) * (area.bottom - area.top);
}

static void redraw_marked(void) {
  for (int i = 0; i < dirty_count; i++) {
    const lv_area_t changed = {dirty[i].left, dirty[i].top, dirty[i].right - 1,
      dirty[i].bottom - 1};
    lv_obj_invalidate_area(overlay, &changed);
  }
  dirty_count = 0;
}

static void paint(lv_event_t *event) {
  const lv_layer_t *layer = lv_event_get_layer(event);
  const lv_area_t *clip = &layer->_clip_area;
  const struct ui_kids_canvas canvas = {
    .pixels = (uint32_t *)(void *)layer->draw_buf->data,
    .row_pixels = (int)(layer->draw_buf->header.stride / sizeof(uint32_t)),
    .left = layer->buf_area.x1, .top = layer->buf_area.y1,
    .clip = {clip->x1, clip->y1, clip->x2 + 1, clip->y2 + 1},
  };
  ui_kids_paint_ground(&canvas, shown.background);
  for (int i = 0; i < shown.count; i++) paint_shape(&canvas, &shown.shapes[i]);
}

static void paint_shape(const struct ui_kids_canvas *canvas, const struct placed *shape) {
  struct ui_kids_canvas part = *canvas;
  part.clip = ui_kids_area_shared(canvas->clip, shape->area);
  if (ui_kids_area_empty(part.clip)) return;
  if (shape->kind == UI_KIDS_SHAPE_BOX) ui_kids_paint_box(&part, &shape->box);
  if (shape->kind == UI_KIDS_SHAPE_LETTER) {
    ui_kids_paint_mask(&part, &letters[shape->letter].mask, shape->area.left, shape->area.top,
      shape->box.colour);
  }
  if (shape->kind == UI_KIDS_SHAPE_PIECE) {
    ui_kids_paint_piece(&part, &photo, rounded_area(&shape->box), shape->shift,
      (int)shape->box.corner);
  }
  if (shape->kind == UI_KIDS_SHAPE_ICON) {
    ui_kids_paint_zoomed(&part, &photo, &shape->box, shape->scale);
  }
}

static void draw_letters(void) {
  const int size = ui_px(UI_KIDS_INTRO_LETTER_SIZE);
  const int spacing = (int)(LETTER_SPACING_EM * (float)size);
  lv_font_t *font = lv_tiny_ttf_create_data(figtree_extrabold, figtree_extrabold_size, size);
  int x = 0;
  int count = 0;
  for (int i = 0; i < NAME_LENGTH; i++) {
    lv_font_glyph_dsc_t glyph;
    const uint32_t next = i + 1 < NAME_LENGTH ? (uint32_t)UI_KIDS_INTRO_NAME[i + 1] : 0;
    if (!lv_font_get_glyph_dsc(font, &glyph, (uint32_t)UI_KIDS_INTRO_NAME[i], next)) continue;
    if (UI_KIDS_INTRO_NAME[i] != ' ') {
      const float left = (float)(x + glyph.ofs_x) / unit();
      word.letters[count] = (struct ui_kids_letter){.x = (float)x / unit(), .left = left,
        .right = left + (float)glyph.box_w / unit(),
        .up = (float)(glyph.ofs_y + glyph.box_h) / unit(), .down = (float)-glyph.ofs_y / unit()};
      keep_letter(&letters[count++], &glyph);
    }
    x += glyph.adv_w + spacing;
  }
  lv_tiny_ttf_destroy(font);
  const float middle = (word.letters[0].left + word.letters[count - 1].right) / 2;
  const float across = (float)whole_px((float)UI_KIDS_INTRO_WIDTH / 2 - middle) / unit();
  for (int i = 0; i < count; i++) {
    word.letters[i].x += across;
    word.letters[i].left += across;
    word.letters[i].right += across;
  }
  ui_kids_intro_measure(&word);
}

static void keep_letter(struct letter_mask *kept, lv_font_glyph_dsc_t *glyph) {
  const size_t size = (size_t)glyph->box_w * glyph->box_h;
  *kept = (struct letter_mask){.left = glyph->ofs_x, .up = glyph->ofs_y + glyph->box_h,
    .shades = calloc(size, 1)};
  const lv_draw_buf_t *drawn = lv_font_get_glyph_bitmap(glyph, NULL);
  for (int y = 0; kept->shades && drawn && y < glyph->box_h; y++) {
    memcpy(kept->shades + (size_t)y * glyph->box_w, drawn->data + (size_t)y * drawn->header.stride,
      glyph->box_w);
  }
  lv_font_glyph_release_draw_data(glyph);
  if (!kept->shades) return;
  kept->mask = (struct ui_kids_mask){kept->shades, glyph->box_w, glyph->box_w, glyph->box_h};
}

static void free_pictures(void) {
  for (int i = 0; i < UI_KIDS_INTRO_LETTERS; i++) {
    free(letters[i].shades);
    letters[i] = (struct letter_mask){0};
  }
  free(photo_pixels);
  photo_pixels = NULL;
}

static float unit(void) {
  return (float)SCREEN_WIDTH / UI_KIDS_INTRO_WIDTH;
}

static int whole_px(float design) {
  return (int)lroundf(design * unit());
}
