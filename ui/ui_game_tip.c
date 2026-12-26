#include <string.h>
#include "ui_internal.h"

#define CARD_WIDTH ui_px(760)
#define CARD_PAD_HOR ui_px(48)
#define CARD_PAD_VER ui_px(32)
#define TEXT_WIDTH (CARD_WIDTH - 2 * CARD_PAD_HOR)
#define LINE_GAP ui_px(14)
#define TITLE_GAP ui_px(4)
#define HINT_GAP ui_px(10)
#define THUMB_WIDTH ui_px(300)
#define THUMB_HEIGHT ui_px(169)
#define THUMB_GAP ui_px(24)
#define THUMB_EDGE ui_px(1)
#define THUMB_IN_USE_EDGE ui_px(3)
#define CAPTION_GAP ui_px(8)

static const char choices_line[] = "Each game has its own **Graphics** mode and **Difficulty** level.";

static lv_obj_t *tint;
static lv_obj_t *card;
static lv_image_dsc_t thumb_images[2];
static uint32_t shown_at;

static void build_card(void);
static void add_thumbs(const struct ui_game_thumbs *thumbs, int simple_in_use);
static lv_obj_t *add_row(lv_obj_t *parent, int gap);
static void add_thumb(lv_obj_t *row, lv_image_dsc_t *image, const struct ui_cover_picture *picture,
  const char *name, int in_use);
static void show_picture(lv_obj_t *frame, lv_image_dsc_t *image,
  const struct ui_cover_picture *picture, int edge);
static void add_intro_key(void);
static void add_hints(void);
static void forget_thumbs(void);

void ui_game_tip_build(lv_obj_t *screen) {
  tint = ui_modal_tint(screen);
}

void ui_game_tip_show(const struct ui_game_thumbs *thumbs, int simple_in_use) {
  ui_game_tip_hide();
  build_card();
  lv_obj_t *title = ui_text(card, ui_fonts.section, COLOUR_TEXT_1, "Did you know?");
  lv_obj_set_style_margin_bottom(title, TITLE_GAP, 0);
  ui_marked_text(card, COLOUR_TEXT_2, choices_line, TEXT_WIDTH);
  add_thumbs(thumbs, simple_in_use);
  add_intro_key();
  add_hints();
  lv_obj_center(card);
  lv_obj_move_foreground(tint);
  lv_obj_remove_flag(tint, LV_OBJ_FLAG_HIDDEN);
  shown_at = lv_tick_get();
}

void ui_game_tip_hide(void) {
  if (!tint) return;
  lv_obj_add_flag(tint, LV_OBJ_FLAG_HIDDEN);
  if (card) lv_obj_delete(card);
  card = NULL;
  forget_thumbs();
}

int ui_game_tip_showing(void) {
  return tint && !lv_obj_has_flag(tint, LV_OBJ_FLAG_HIDDEN);
}

int ui_game_tip_takes_keys(void) {
  return !ui_key_guard_running(shown_at);
}

void ui_game_tip_hold_keys(void) {
  shown_at = lv_tick_get();
}

static void build_card(void) {
  card = lv_obj_create(tint);
  lv_obj_remove_style_all(card);
  lv_obj_remove_flag(card, LV_OBJ_FLAG_SCROLLABLE);
  lv_obj_set_size(card, CARD_WIDTH, LV_SIZE_CONTENT);
  lv_obj_set_flex_flow(card, LV_FLEX_FLOW_COLUMN);
  lv_obj_set_flex_align(card, LV_FLEX_ALIGN_START, LV_FLEX_ALIGN_START, LV_FLEX_ALIGN_START);
  lv_obj_set_style_pad_row(card, LINE_GAP, 0);
  lv_obj_set_style_pad_hor(card, CARD_PAD_HOR, 0);
  lv_obj_set_style_pad_ver(card, CARD_PAD_VER, 0);
  ui_game_modal_dress(card);
}

static void add_thumbs(const struct ui_game_thumbs *thumbs, int simple_in_use) {
  lv_obj_t *row = add_row(card, THUMB_GAP);
  if (!thumbs->detailed.pixels) {
    add_thumb(row, &thumb_images[1], &thumbs->simple, "Simple", 1);
    return;
  }
  add_thumb(row, &thumb_images[0], &thumbs->detailed, "Detailed", !simple_in_use);
  add_thumb(row, &thumb_images[1], &thumbs->simple, "Simple", simple_in_use);
}

static lv_obj_t *add_row(lv_obj_t *parent, int gap) {
  lv_obj_t *row = lv_obj_create(parent);
  lv_obj_remove_style_all(row);
  lv_obj_remove_flag(row, LV_OBJ_FLAG_SCROLLABLE);
  lv_obj_set_size(row, LV_SIZE_CONTENT, LV_SIZE_CONTENT);
  lv_obj_set_flex_flow(row, LV_FLEX_FLOW_ROW);
  lv_obj_set_flex_align(row, LV_FLEX_ALIGN_START, LV_FLEX_ALIGN_CENTER, LV_FLEX_ALIGN_START);
  lv_obj_set_style_pad_column(row, gap, 0);
  return row;
}

static void add_thumb(lv_obj_t *row, lv_image_dsc_t *image, const struct ui_cover_picture *picture,
  const char *name, int in_use) {
  lv_obj_t *column = lv_obj_create(row);
  lv_obj_remove_style_all(column);
  lv_obj_remove_flag(column, LV_OBJ_FLAG_SCROLLABLE);
  lv_obj_set_size(column, THUMB_WIDTH, LV_SIZE_CONTENT);
  lv_obj_set_flex_flow(column, LV_FLEX_FLOW_COLUMN);
  lv_obj_set_style_pad_row(column, CAPTION_GAP, 0);
  const int edge = in_use ? THUMB_IN_USE_EDGE : THUMB_EDGE;
  lv_obj_t *frame = lv_obj_create(column);
  lv_obj_remove_style_all(frame);
  lv_obj_remove_flag(frame, LV_OBJ_FLAG_SCROLLABLE);
  lv_obj_set_size(frame, THUMB_WIDTH, THUMB_HEIGHT);
  lv_obj_set_style_pad_all(frame, edge, 0);
  lv_obj_set_style_bg_color(frame, lv_color_hex(in_use ? COLOUR_PRIMARY : COLOUR_HAIRLINE), 0);
  lv_obj_set_style_bg_opa(frame, LV_OPA_COVER, 0);
  if (picture->pixels) show_picture(frame, image, picture, edge);
  lv_obj_t *caption = add_row(column, CAPTION_GAP);
  ui_text(caption, ui_body_bold_font(), COLOUR_TEXT_1, name);
  if (in_use) ui_text(caption, ui_fonts.body, COLOUR_TEXT_2, "In use");
}

static void show_picture(lv_obj_t *frame, lv_image_dsc_t *image,
  const struct ui_cover_picture *picture, int edge) {
  lv_obj_t *shown = lv_image_create(frame);
  lv_obj_set_size(shown, THUMB_WIDTH - 2 * edge, THUMB_HEIGHT - 2 * edge);
  lv_obj_center(shown);
  ui_describe_xrgb(image, picture->pixels, picture->width, picture->height);
  lv_image_set_src(shown, image);
  lv_image_set_inner_align(shown, LV_IMAGE_ALIGN_STRETCH);
}

static void add_intro_key(void) {
  ui_colour_key_line(&(struct ui_colour_key_text){
    .parent = card, .font = ui_fonts.body, .text_colour = COLOUR_TEXT_2,
    .before = "Press", .key_colour = COLOUR_KEY_YELLOW,
    .after = "Options on a game's intro screen to change them."});
}

static void add_hints(void) {
  lv_obj_t *bar = ui_hint_bar(card, LV_SIZE_CONTENT, 0);
  lv_obj_set_style_margin_top(bar, HINT_GAP, 0);
  ui_key_hint(bar, "OK", "Got it");
}

static void forget_thumbs(void) {
  for (int i = 0; i < 2; i++) {
    if (thumb_images[i].data) lv_image_cache_drop(&thumb_images[i]);
  }
  memset(thumb_images, 0, sizeof thumb_images);
}
