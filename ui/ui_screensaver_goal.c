#include <math.h>
#include <stdio.h>
#include "ui_internal.h"
#include "fonts.h"

#ifndef GOAL_WORD
#define GOAL_WORD "GOAL!"
#endif
#ifndef GOAL_CONFETTI_FROM_WORD
#define GOAL_CONFETTI_FROM_WORD 0
#endif
#ifndef GOAL_TINT
#define GOAL_TINT 0x000000
#endif

#define WORD_FONT_PX ui_px(190)
#define SCORE_FONT_PX ui_px(150)
#define LETTER_LIMIT 8
#define CONFETTI_COUNT 18
#define SPARK_COUNT 8
#define BIT_COUNT (CONFETTI_COUNT + SPARK_COUNT)
#define TINT_MS 200
#define LETTERS_IN_MS 120
#define LETTER_STAGGER_MS 60
#define LETTER_IN_MS 380
#define LETTER_DROP_UNITS 260.0f
#define HOP_UNITS 22.0f
#define HOP_STAGGER_MS 90
#define HOP_MS 240
#define LETTERS_OUT_MS 1350
#define LETTER_OUT_STAGGER_MS 40
#define LETTER_OUT_MS 280
#define LETTER_RISE_UNITS 120.0f
#define CONFETTI_MS 1900
#define CONFETTI_FADE_MS 300
#define CONFETTI_SPREAD 0.75f
#define CONFETTI_GRAVITY_UNITS 650.0f
#define CONFETTI_DRAG 2.4f
#define SCORE_IN_MS 1700
#define SCORE_STAGGER_MS 50
#define SCORE_RISE_MS 260
#define SCORE_RISE_UNITS 50.0f
#define SCORE_GAP_UNITS 70.0f
#define CHING_MS 2250
#define ROLL_OUT_MS 200
#define ROLL_IN_DELAY_MS 90
#define ROLL_IN_MS 420
#define SPARK_MS 420
#define SPARK_UNITS 170.0f
#define SPARK_SIZE_UNITS 30.0f
#define SCORE_OUT_MS 3000
#define SCORE_FADE_MS 240
#define SCORE_DROP_UNITS 30.0f
#define TINT_OUT_MS 3220
#define GOAL_DONE_MS (TINT_OUT_MS + TINT_MS)
#define PI_F 3.14159265f

struct letter {
  lv_obj_t *label;
  float x;
};

struct confetti {
  float x;
  float y;
  float vx;
  float vy;
  float width;
  float height;
  float spin;
  float phase;
};

struct bit {
  lv_area_t area;
  uint32_t colour;
  lv_opa_t opa;
  int round;
};

static const uint32_t confetti_colours[] = {
  COLOUR_BRAND_BLUE, COLOUR_BRAND_ORANGE, COLOUR_BRAND_YELLOW, COLOUR_TEXT_1,
};

static lv_obj_t *backdrop;
static lv_obj_t *bits_layer;
static lv_font_t *word_font;
static lv_font_t *score_font;
static struct letter letters[LETTER_LIMIT];
static int letter_count;
static float word_top;
static struct confetti confetti[CONFETTI_COUNT];
static struct bit bits[BIT_COUNT];
static lv_obj_t *slots[BRAND_CHIP_COUNT];
static lv_obj_t *digits[BRAND_CHIP_COUNT];
static lv_obj_t *new_digit;
static float slot_x[BRAND_CHIP_COUNT];
static float slot_top;
static float slot_width;
static float slot_height;
static int scorer;
static uint32_t confetti_seed;
static int shown_tint;
static float scale;
static int previous_ms;
static lv_font_t *peek_font;
static lv_obj_t *peek_labels[BRAND_CHIP_COUNT];

static void build_bits_layer(void);
static void build_confetti(int corner);
static void build_word(void);
static void build_score(const int *scores);
static lv_obj_t *build_digit(lv_obj_t *slot, uint32_t colour, int value);
static void draw_tint(int ms);
static void draw_word(int ms);
static void draw_confetti(int ms);
static void draw_score(int ms);
static void draw_roll(int ms);
static void draw_sparks(int ms);
static void move_bit(struct bit *bit, float centre_x, float centre_y, float width, float height);
static void hide_bit(struct bit *bit);
static void paint_bits(lv_event_t *event);
static void set_text_opacity(lv_obj_t *label, float opacity);
static float progress(int ms, int start, int length);
static float ease_out_back(float p);
static float ease_out_cubic(float p);
static float ease_in_cubic(float p);
static float random_unit(void);

void ui_goal_begin(lv_obj_t *overlay, int scoring_chip, int corner, const int *scores) {
  backdrop = overlay;
  scorer = scoring_chip;
  scale = ui_px(1000) / 1000.0f;
  confetti_seed = (uint32_t)(scoring_chip * 7 + corner * 131 + scores[scoring_chip] * 17 + 1);
  previous_ms = 0;
  shown_tint = -1;
  word_font = lv_tiny_ttf_create_data(figtree_extrabold, figtree_extrabold_size, WORD_FONT_PX);
  score_font = lv_tiny_ttf_create_data(figtree_extrabold, figtree_extrabold_size, SCORE_FONT_PX);
  build_bits_layer();
  build_confetti(corner);
  build_word();
  build_score(scores);
}

int ui_goal_draw(int elapsed_ms) {
  draw_tint(elapsed_ms);
  draw_confetti(elapsed_ms);
  draw_word(elapsed_ms);
  draw_score(elapsed_ms);
  draw_roll(elapsed_ms);
  draw_sparks(elapsed_ms);
  previous_ms = elapsed_ms;
  return elapsed_ms < GOAL_DONE_MS;
}

int ui_goal_duration_ms(void) {
  return GOAL_DONE_MS;
}

int ui_goal_ching_ms(void) {
  return CHING_MS;
}

void ui_goal_end(void) {
  if (!backdrop) return;
  lv_obj_set_style_bg_color(backdrop, lv_color_hex(COLOUR_BG), 0);
  for (int i = 0; i < letter_count; i++) lv_obj_delete(letters[i].label);
  for (int i = 0; i < BRAND_CHIP_COUNT; i++) lv_obj_delete(slots[i]);
  lv_obj_delete(bits_layer);
  ui_goal_forget();
}

void ui_goal_forget(void) {
  if (!backdrop) return;
  letter_count = 0;
  lv_tiny_ttf_destroy(word_font);
  lv_tiny_ttf_destroy(score_font);
  word_font = NULL;
  score_font = NULL;
  backdrop = NULL;
}

void ui_score_build(lv_obj_t *overlay, const int *scores) {
  if (peek_font) return;
  const float peek_scale = ui_px(1000) / 1000.0f;
  peek_font = lv_tiny_ttf_create_data(figtree_extrabold, figtree_extrabold_size, SCORE_FONT_PX);
  lv_point_t size;
  lv_text_get_size(&size, "00", peek_font, 0, 0, LV_COORD_MAX, LV_TEXT_FLAG_NONE);
  const float gap = SCORE_GAP_UNITS * peek_scale;
  const float total = BRAND_CHIP_COUNT * size.x + (BRAND_CHIP_COUNT - 1) * gap;
  const float top = (SCREEN_HEIGHT - lv_font_get_line_height(peek_font)) / 2;
  for (int i = 0; i < BRAND_CHIP_COUNT; i++) {
    char text[8];
    snprintf(text, sizeof text, "%d", scores[i]);
    peek_labels[i] = ui_text(overlay, peek_font, ui_brand_chip_colours[i], text);
    lv_obj_set_width(peek_labels[i], size.x);
    lv_obj_set_style_text_align(peek_labels[i], LV_TEXT_ALIGN_CENTER, 0);
    lv_obj_set_pos(peek_labels[i], (int32_t)((SCREEN_WIDTH - total) / 2 + i * (size.x + gap)),
      (int32_t)top);
    set_text_opacity(peek_labels[i], 0);
  }
}

void ui_score_set_opacity(float opacity) {
  for (int i = 0; i < BRAND_CHIP_COUNT; i++) {
    if (peek_labels[i]) set_text_opacity(peek_labels[i], opacity);
  }
}

void ui_score_remove(void) {
  if (!peek_font) return;
  for (int i = 0; i < BRAND_CHIP_COUNT; i++) {
    lv_obj_delete(peek_labels[i]);
    peek_labels[i] = NULL;
  }
  lv_tiny_ttf_destroy(peek_font);
  peek_font = NULL;
}

static void build_bits_layer(void) {
  bits_layer = lv_obj_create(backdrop);
  lv_obj_remove_style_all(bits_layer);
  lv_obj_remove_flag(bits_layer, LV_OBJ_FLAG_SCROLLABLE);
  lv_obj_set_size(bits_layer, SCREEN_WIDTH, SCREEN_HEIGHT);
  lv_obj_add_event_cb(bits_layer, paint_bits, LV_EVENT_DRAW_MAIN, NULL);
  for (int i = 0; i < BIT_COUNT; i++) {
    bits[i] = (struct bit){{0, 0, -1, -1}, COLOUR_TEXT_1, LV_OPA_COVER, i >= CONFETTI_COUNT};
  }
}

static void build_confetti(int corner) {
  const float corner_x = corner & 1 ? SCREEN_WIDTH : 0;
  const float corner_y = corner & 2 ? SCREEN_HEIGHT : 0;
  const float from_x = GOAL_CONFETTI_FROM_WORD ? SCREEN_WIDTH / 2.0f : corner_x;
  const float from_y = GOAL_CONFETTI_FROM_WORD ? SCREEN_HEIGHT / 2.0f : corner_y;
  const float towards = GOAL_CONFETTI_FROM_WORD
    ? -PI_F / 2 : atan2f(SCREEN_HEIGHT / 2.0f - from_y, SCREEN_WIDTH / 2.0f - from_x);
  const float spread = GOAL_CONFETTI_FROM_WORD ? PI_F / 2 : CONFETTI_SPREAD;
  for (int i = 0; i < CONFETTI_COUNT; i++) {
    struct confetti *piece = &confetti[i];
    const float angle = towards + (random_unit() * 2 - 1) * spread;
    const float speed = (GOAL_CONFETTI_FROM_WORD ? 600 + 600 * random_unit()
      : 1000 + 900 * random_unit()) * scale;
    piece->x = from_x;
    piece->y = from_y;
    piece->vx = cosf(angle) * speed;
    piece->vy = sinf(angle) * speed;
    piece->width = (15 + random_unit() * 6) * scale;
    piece->height = (26 + random_unit() * 12) * scale;
    piece->spin = 8 + random_unit() * 10;
    piece->phase = random_unit() * PI_F;
    bits[i].colour = i % 3 == 0
      ? ui_brand_chip_colours[scorer] : confetti_colours[(i / 3 + scorer) % 4];
  }
  for (int i = CONFETTI_COUNT; i < BIT_COUNT; i++) {
    bits[i].colour = i % 2 ? COLOUR_TEXT_1 : ui_brand_chip_colours[scorer];
  }
}

static void build_word(void) {
  const char *word = GOAL_WORD;
  const uint32_t colour = ui_brand_chip_colours[scorer];
  float total = 0;
  letter_count = 0;
  for (int i = 0; word[i] && letter_count < LETTER_LIMIT; i++) {
    const char text[2] = {word[i], 0};
    lv_point_t size;
    lv_text_get_size(&size, text, word_font, 0, 0, LV_COORD_MAX, LV_TEXT_FLAG_NONE);
    struct letter *letter = &letters[letter_count++];
    letter->label = ui_text(backdrop, word_font, colour, text);
    letter->x = total;
    total += size.x;
    lv_obj_add_flag(letter->label, LV_OBJ_FLAG_HIDDEN);
  }
  const float left = (SCREEN_WIDTH - total) / 2;
  word_top = (SCREEN_HEIGHT - lv_font_get_line_height(word_font)) / 2.0f;
  for (int i = 0; i < letter_count; i++) {
    letters[i].x += left;
    lv_obj_set_pos(letters[i].label, (int32_t)letters[i].x, (int32_t)word_top);
  }
}

static void build_score(const int *scores) {
  lv_point_t size;
  lv_text_get_size(&size, "00", score_font, 0, 0, LV_COORD_MAX, LV_TEXT_FLAG_NONE);
  slot_width = (float)size.x;
  slot_height = (float)lv_font_get_line_height(score_font);
  const float gap = SCORE_GAP_UNITS * scale;
  const float total = BRAND_CHIP_COUNT * slot_width + (BRAND_CHIP_COUNT - 1) * gap;
  slot_top = (SCREEN_HEIGHT - slot_height) / 2;
  for (int i = 0; i < BRAND_CHIP_COUNT; i++) {
    slot_x[i] = (SCREEN_WIDTH - total) / 2 + i * (slot_width + gap);
    slots[i] = lv_obj_create(backdrop);
    lv_obj_remove_style_all(slots[i]);
    lv_obj_remove_flag(slots[i], LV_OBJ_FLAG_SCROLLABLE);
    lv_obj_set_size(slots[i], (int32_t)slot_width, (int32_t)slot_height);
    lv_obj_add_flag(slots[i], LV_OBJ_FLAG_HIDDEN);
    const int shown = i == scorer ? scores[i] - 1 : scores[i];
    digits[i] = build_digit(slots[i], ui_brand_chip_colours[i], shown);
  }
  new_digit = build_digit(slots[scorer], ui_brand_chip_colours[scorer], scores[scorer]);
  lv_obj_set_y(new_digit, (int32_t)slot_height);
}

static lv_obj_t *build_digit(lv_obj_t *slot, uint32_t colour, int value) {
  char text[8];
  snprintf(text, sizeof text, "%d", value);
  lv_obj_t *digit = ui_text(slot, score_font, colour, text);
  lv_obj_set_width(digit, (int32_t)slot_width);
  lv_obj_set_style_text_align(digit, LV_TEXT_ALIGN_CENTER, 0);
  return digit;
}

static void draw_tint(int ms) {
  const float in = progress(ms, 0, TINT_MS);
  const float out = progress(ms, TINT_OUT_MS, TINT_MS);
  const int amount = (int)(LV_OPA_COVER * (in - out) + 0.5f);
  if (amount == shown_tint) return;
  shown_tint = amount;
  const lv_color_t colour = lv_color_mix(lv_color_hex(GOAL_TINT), lv_color_hex(COLOUR_BG),
    (uint8_t)amount);
  lv_obj_set_style_bg_color(backdrop, colour, 0);
}

static void draw_word(int ms) {
  const int hops_start = LETTERS_IN_MS + (letter_count - 1) * LETTER_STAGGER_MS + LETTER_IN_MS;
  for (int i = 0; i < letter_count; i++) {
    lv_obj_t *label = letters[i].label;
    const int start = LETTERS_IN_MS + i * LETTER_STAGGER_MS;
    const float in = progress(ms, start, LETTER_IN_MS);
    const float out = progress(ms, LETTERS_OUT_MS + i * LETTER_OUT_STAGGER_MS, LETTER_OUT_MS);
    if (in <= 0 || out >= 1) {
      lv_obj_add_flag(label, LV_OBJ_FLAG_HIDDEN);
      continue;
    }
    lv_obj_remove_flag(label, LV_OBJ_FLAG_HIDDEN);
    const float drop = (1 - ease_out_back(in)) * -LETTER_DROP_UNITS;
    const float hop = -sinf(progress(ms, hops_start + i * HOP_STAGGER_MS, HOP_MS) * PI_F) *
      HOP_UNITS;
    const float rise = ease_in_cubic(out) * -LETTER_RISE_UNITS;
    lv_obj_set_y(label, (int32_t)lroundf(word_top + (drop + hop + rise) * scale));
    set_text_opacity(label, fminf(1, in * 3) * (1 - out));
  }
}

static void draw_confetti(int ms) {
  const float seconds = (ms - previous_ms) / 1000.0f;
  const float fade = 1 - progress(ms, CONFETTI_MS - CONFETTI_FADE_MS, CONFETTI_FADE_MS);
  const float slow = expf(-CONFETTI_DRAG * seconds);
  for (int i = 0; i < CONFETTI_COUNT; i++) {
    struct confetti *piece = &confetti[i];
    if (ms >= CONFETTI_MS || piece->y > SCREEN_HEIGHT + piece->height) {
      hide_bit(&bits[i]);
      continue;
    }
    piece->vx *= slow;
    piece->vy = piece->vy * slow + CONFETTI_GRAVITY_UNITS * scale * seconds;
    piece->x += piece->vx * seconds;
    piece->y += piece->vy * seconds;
    const float turn = fabsf(cosf(piece->phase + piece->spin * ms / 1000.0f));
    bits[i].opa = (lv_opa_t)(LV_OPA_COVER * fade);
    move_bit(&bits[i], piece->x, piece->y, piece->width * (0.2f + 0.8f * turn), piece->height);
  }
}

static void draw_score(int ms) {
  const float out = progress(ms, SCORE_OUT_MS, SCORE_FADE_MS);
  for (int i = 0; i < BRAND_CHIP_COUNT; i++) {
    const float in = progress(ms, SCORE_IN_MS + i * SCORE_STAGGER_MS, SCORE_RISE_MS);
    if (in <= 0 || out >= 1) {
      lv_obj_add_flag(slots[i], LV_OBJ_FLAG_HIDDEN);
      continue;
    }
    lv_obj_remove_flag(slots[i], LV_OBJ_FLAG_HIDDEN);
    const float offset = (1 - ease_out_cubic(in)) * SCORE_RISE_UNITS +
      ease_in_cubic(out) * SCORE_DROP_UNITS;
    lv_obj_set_pos(slots[i], (int32_t)slot_x[i], (int32_t)lroundf(slot_top + offset * scale));
    const float opacity = ease_out_cubic(in) * (1 - out);
    set_text_opacity(digits[i], opacity);
    if (i == scorer) set_text_opacity(new_digit, opacity);
  }
}

static void draw_roll(int ms) {
  const float old_away = ease_in_cubic(progress(ms, CHING_MS, ROLL_OUT_MS));
  const float new_in = ease_out_back(progress(ms, CHING_MS + ROLL_IN_DELAY_MS, ROLL_IN_MS));
  lv_obj_set_y(digits[scorer], (int32_t)lroundf(-old_away * slot_height));
  lv_obj_set_y(new_digit, (int32_t)lroundf((1 - new_in) * slot_height));
}

static void draw_sparks(int ms) {
  const float burst = progress(ms, CHING_MS + ROLL_IN_DELAY_MS, SPARK_MS);
  const float centre_x = slot_x[scorer] + slot_width / 2;
  const float centre_y = slot_top + slot_height / 2;
  for (int i = 0; i < SPARK_COUNT; i++) {
    struct bit *spark = &bits[CONFETTI_COUNT + i];
    if (burst <= 0 || burst >= 1) {
      hide_bit(spark);
      continue;
    }
    const float angle = (i + 0.5f) * 2 * PI_F / SPARK_COUNT;
    const float reach = slot_height * 0.4f + ease_out_cubic(burst) * SPARK_UNITS * scale;
    const float size = SPARK_SIZE_UNITS * scale * (1 - burst * burst) + 1;
    move_bit(spark, centre_x + cosf(angle) * reach, centre_y + sinf(angle) * reach, size, size);
  }
}

static void move_bit(struct bit *bit, float centre_x, float centre_y, float width, float height) {
  const int32_t left = (int32_t)lroundf(centre_x - width / 2);
  const int32_t top = (int32_t)lroundf(centre_y - height / 2);
  const lv_area_t area = {left, top, left + (int32_t)(width + 0.5f) - 1,
    top + (int32_t)(height + 0.5f) - 1};
  lv_area_t changed = area;
  if (bit->area.x2 >= bit->area.x1) {
    changed.x1 = LV_MIN(area.x1, bit->area.x1);
    changed.y1 = LV_MIN(area.y1, bit->area.y1);
    changed.x2 = LV_MAX(area.x2, bit->area.x2);
    changed.y2 = LV_MAX(area.y2, bit->area.y2);
  }
  bit->area = area;
  lv_obj_invalidate_area(bits_layer, &changed);
}

static void hide_bit(struct bit *bit) {
  if (bit->area.x2 < bit->area.x1) return;
  lv_obj_invalidate_area(bits_layer, &bit->area);
  bit->area.x2 = bit->area.x1 - 1;
}

static void paint_bits(lv_event_t *event) {
  lv_layer_t *layer = lv_event_get_layer(event);
  for (int i = 0; i < BIT_COUNT; i++) {
    const struct bit *bit = &bits[i];
    if (bit->area.x2 < bit->area.x1 || !bit->opa) continue;
    lv_draw_rect_dsc_t rect;
    lv_draw_rect_dsc_init(&rect);
    rect.bg_color = lv_color_hex(bit->colour);
    rect.bg_opa = bit->opa;
    rect.radius = bit->round ? LV_RADIUS_CIRCLE : ui_px(2);
    lv_draw_rect(layer, &rect, &bit->area);
  }
}

static void set_text_opacity(lv_obj_t *label, float opacity) {
  const lv_opa_t opa = (lv_opa_t)(LV_OPA_COVER * fminf(1, fmaxf(0, opacity)));
  if (lv_obj_get_style_text_opa(label, 0) == opa) return;
  lv_obj_set_style_text_opa(label, opa, 0);
}

static float progress(int ms, int start, int length) {
  const float p = (float)(ms - start) / length;
  return p < 0 ? 0 : p > 1 ? 1 : p;
}

static float ease_out_back(float p) {
  const float overshoot = 1.9f;
  const float t = p - 1;
  return 1 + (overshoot + 1) * t * t * t + overshoot * t * t;
}

static float ease_out_cubic(float p) {
  const float t = 1 - p;
  return 1 - t * t * t;
}

static float ease_in_cubic(float p) {
  return p * p * p;
}

static float random_unit(void) {
  confetti_seed = confetti_seed * 1664525u + 1013904223u;
  return (float)((confetti_seed >> 8) & 0xffff) / 0xffff;
}
