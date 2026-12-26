#include <stdio.h>
#include <string.h>
#include "ui_internal.h"

#define PICTURE_WIDTH ui_px(224)
#define PICTURE_HEIGHT ui_px(126)
#define PICTURE_GAP ui_px(24)
#define PICTURE_RADIUS ui_px(10)
#define ROW_LOGO_WIDTH ui_px(UI_LOGO_ROW_WIDTH)
#define ROW_LOGO_HEIGHT ui_px(UI_LOGO_ROW_HEIGHT)
#define LARGE_LOGO_WIDTH ui_px(UI_LOGO_LARGE_WIDTH)
#define LARGE_LOGO_HEIGHT ui_px(UI_LOGO_LARGE_HEIGHT)
#define LINE_GAP ui_px(6)
#define TILE_NAME_WIDTH (PICTURE_WIDTH - ui_px(24))
#define WHEN_ROW_GAP ui_px(12)
#define FITTED_SIZE 1024
#define TALLEST_SYNOPSIS_LINES 6
#define PROGRESS_HEIGHT ui_px(4)
#define PROGRESS_STEPS 1000

static lv_obj_t *body;
static lv_obj_t *tile;
static lv_obj_t *picture;
static lv_obj_t *logo;
static lv_obj_t *tile_name;
static lv_obj_t *column;
static lv_obj_t *episode;
static lv_obj_t *when;
static lv_obj_t *advice;
static lv_obj_t *progress;
static lv_obj_t *synopsis;
static lv_obj_t *next;
static struct ui_programme_details details;
static lv_image_dsc_t picture_image;
static lv_image_dsc_t fallback_image;
static int pictures_enabled;
static const lv_image_dsc_t *tile_image;
static int arrived_while_open;

static void build_tile(void);
static void build_column(void);
static void fill_tile(const struct ui_live_info_view *view);
static void fill_column(const struct ui_live_info_view *view, int width);
static void show_tile_logo(const lv_image_dsc_t *image, int width, int height);
static void reveal_tile_image(const lv_image_dsc_t *image);
static void fade_tile_in(void);
static void stop_tile_fade(void);
static void set_tile_opa(void *unused, int32_t opa);
static int details_for(const struct ui_live_info_view *view);
static void format_episode(const struct ui_live_info_view *view, char *out, size_t size);
static lv_obj_t *single_line(lv_obj_t *parent, const lv_font_t *font, uint32_t colour);
static void set_line(lv_obj_t *label, const char *text);
static void set_fitted_line(lv_obj_t *label, const char *text, int width);
static int advice_room(const struct ui_live_info_view *view, int width);
static void show_object(lv_obj_t *object, int visible);

void ui_live_info_create(lv_obj_t *banner) {
  body = lv_obj_create(banner);
  lv_obj_remove_style_all(body);
  lv_obj_remove_flag(body, LV_OBJ_FLAG_SCROLLABLE);
  build_tile();
  build_column();
  show_object(body, 0);
}

int ui_live_info_text_x(void) {
  return PICTURE_WIDTH + PICTURE_GAP;
}

int ui_live_info_fill(const struct ui_live_info_view *view, int top, int width) {
  const int text_x = ui_live_info_text_x();
  lv_obj_set_pos(body, 0, top);
  lv_obj_set_width(body, width);
  fill_tile(view);
  lv_obj_set_x(column, text_x);
  fill_column(view, width - text_x);
  show_object(body, 1);
  lv_obj_update_layout(body);
  const int text_height = lv_obj_get_height(column);
  const int height = text_height > PICTURE_HEIGHT ? text_height : PICTURE_HEIGHT;
  lv_obj_set_height(body, height);
  return height;
}

void ui_live_info_clip(int width) {
  lv_obj_set_width(body, width);
}

void ui_live_info_hide(void) {
  show_object(body, 0);
  stop_tile_fade();
  arrived_while_open = 0;
}

int ui_live_info_picture_shown(void) {
  return body && !lv_obj_has_flag(picture, LV_OBJ_FLAG_HIDDEN);
}

int ui_live_info_picture_opa(void) {
  const int pictured = !lv_obj_has_flag(picture, LV_OBJ_FLAG_HIDDEN);
  return lv_obj_get_style_opa(pictured ? picture : logo, 0);
}

void ui_live_info_set_details(const struct ui_programme_details *fresh) {
  details = *fresh;
  arrived_while_open = body && !lv_obj_has_flag(body, LV_OBJ_FLAG_HIDDEN);
  if (details.picture) {
    ui_describe_argb(&picture_image, details.picture, ui_px(UI_PICTURE_WIDTH),
      ui_px(UI_PICTURE_HEIGHT));
  }
  if (details.fallback_logo) {
    ui_describe_argb(&fallback_image, details.fallback_logo, LARGE_LOGO_WIDTH, LARGE_LOGO_HEIGHT);
  }
  ui_live_info_details_arrived();
}

void ui_live_info_set_pictures_enabled(int enabled) {
  if ((enabled != 0) == pictures_enabled) return;
  pictures_enabled = enabled != 0;
  if (body) stop_tile_fade();
  ui_guide_forget_programme_request();
}

int ui_live_info_pictures_enabled(void) {
  return pictures_enabled;
}

int ui_live_info_has_details(uint32_t event_id) {
  return event_id && details.event_id == event_id;
}

static void build_tile(void) {
  tile = lv_obj_create(body);
  lv_obj_remove_style_all(tile);
  lv_obj_set_size(tile, PICTURE_WIDTH, PICTURE_HEIGHT);
  lv_obj_set_style_radius(tile, PICTURE_RADIUS, 0);
  lv_obj_set_style_clip_corner(tile, true, 0);
  lv_obj_set_style_bg_color(tile, lv_color_hex(COLOUR_SURFACE_2), 0);
  lv_obj_set_style_bg_opa(tile, LV_OPA_COVER, 0);
  lv_obj_remove_flag(tile, LV_OBJ_FLAG_SCROLLABLE);
  picture = lv_image_create(tile);
  lv_obj_set_size(picture, PICTURE_WIDTH, PICTURE_HEIGHT);
  lv_image_set_inner_align(picture, LV_IMAGE_ALIGN_COVER);
  logo = lv_image_create(tile);
  lv_image_set_inner_align(logo, LV_IMAGE_ALIGN_CONTAIN);
  tile_name = ui_text(tile, ui_fonts.section, COLOUR_TEXT_3, "");
  lv_obj_set_width(tile_name, TILE_NAME_WIDTH);
  lv_obj_set_style_text_align(tile_name, LV_TEXT_ALIGN_CENTER, 0);
  lv_label_set_long_mode(tile_name, LV_LABEL_LONG_MODE_DOTS);
  lv_obj_set_height(tile_name, lv_font_get_line_height(ui_fonts.section));
  lv_obj_center(tile_name);
}

static void build_column(void) {
  column = lv_obj_create(body);
  lv_obj_remove_style_all(column);
  lv_obj_set_height(column, LV_SIZE_CONTENT);
  lv_obj_set_flex_flow(column, LV_FLEX_FLOW_COLUMN);
  lv_obj_set_style_pad_row(column, LINE_GAP, 0);
  lv_obj_remove_flag(column, LV_OBJ_FLAG_SCROLLABLE);
  episode = single_line(column, ui_fonts.body, COLOUR_TEXT_1);
  lv_obj_t *when_row = lv_obj_create(column);
  lv_obj_remove_style_all(when_row);
  lv_obj_set_size(when_row, LV_SIZE_CONTENT, LV_SIZE_CONTENT);
  lv_obj_set_flex_flow(when_row, LV_FLEX_FLOW_ROW);
  lv_obj_set_flex_align(when_row, LV_FLEX_ALIGN_START, LV_FLEX_ALIGN_CENTER, LV_FLEX_ALIGN_CENTER);
  lv_obj_set_style_pad_column(when_row, WHEN_ROW_GAP, 0);
  when = single_line(when_row, ui_fonts.body, COLOUR_TEXT_2);
  advice = single_line(when_row, ui_fonts.body, COLOUR_TEXT_2);
  progress = lv_bar_create(column);
  lv_obj_set_height(progress, PROGRESS_HEIGHT);
  lv_bar_set_range(progress, 0, PROGRESS_STEPS);
  lv_obj_set_style_bg_color(progress, lv_color_hex(COLOUR_SURFACE_3), LV_PART_MAIN);
  lv_obj_set_style_bg_opa(progress, LV_OPA_COVER, LV_PART_MAIN);
  lv_obj_set_style_radius(progress, LV_RADIUS_CIRCLE, LV_PART_MAIN);
  lv_obj_set_style_radius(progress, LV_RADIUS_CIRCLE, LV_PART_INDICATOR);
  lv_obj_set_style_margin_top(progress, ui_px(4), 0);
  lv_obj_set_style_margin_bottom(progress, ui_px(6), 0);
  synopsis = ui_text(column, ui_fonts.body, COLOUR_TEXT_1, "");
  lv_label_set_long_mode(synopsis, LV_LABEL_LONG_MODE_DOTS);
  lv_obj_set_style_max_height(synopsis,
    TALLEST_SYNOPSIS_LINES * lv_font_get_line_height(ui_fonts.body), 0);
  lv_obj_set_style_margin_top(synopsis, ui_px(4), 0);
  next = single_line(column, ui_fonts.body, COLOUR_TEXT_2);
  lv_obj_set_style_margin_top(next, ui_px(4), 0);
}

static void fill_tile(const struct ui_live_info_view *view) {
  const int known = details_for(view);
  const int pictured = pictures_enabled && known && details.picture;
  show_object(picture, pictured);
  if (pictured && lv_image_get_src(picture) != &picture_image) {
    lv_image_set_src(picture, &picture_image);
  }
  if (pictured) lv_obj_invalidate(picture);
  const lv_image_dsc_t *row_logo = ui_logo_of(view->channel_number, UI_LOGO_ROW);
  const int large = !pictured && known && details.fallback_logo;
  if (large) show_tile_logo(&fallback_image, LARGE_LOGO_WIDTH * 3 / 4, LARGE_LOGO_HEIGHT * 3 / 4);
  else if (!pictured && row_logo) show_tile_logo(row_logo, ROW_LOGO_WIDTH, ROW_LOGO_HEIGHT);
  else show_object(logo, 0);
  const int named = !pictured && !large && !row_logo;
  char fitted_name[UI_LONG_TEXT * 2];
  ui_text_fit(fitted_name, sizeof fitted_name, tile_name, view->channel_name, TILE_NAME_WIDTH, 1);
  lv_label_set_text(tile_name, fitted_name);
  show_object(tile_name, named);
  reveal_tile_image(pictured ? &picture_image : large ? &fallback_image : NULL);
}

static void reveal_tile_image(const lv_image_dsc_t *image) {
  const int late = arrived_while_open;
  arrived_while_open = 0;
  if (image == tile_image) return;
  stop_tile_fade();
  tile_image = image;
  if (image && late) fade_tile_in();
}

static void fade_tile_in(void) {
  set_tile_opa(NULL, LV_OPA_TRANSP);
  lv_anim_t animation;
  lv_anim_init(&animation);
  lv_anim_set_var(&animation, NULL);
  lv_anim_set_values(&animation, LV_OPA_TRANSP, LV_OPA_COVER);
  lv_anim_set_duration(&animation, UI_PICTURE_FADE_MS);
  lv_anim_set_path_cb(&animation, lv_anim_path_ease_out);
  lv_anim_set_exec_cb(&animation, set_tile_opa);
  lv_anim_start(&animation);
}

static void stop_tile_fade(void) {
  lv_anim_delete(NULL, set_tile_opa);
  set_tile_opa(NULL, LV_OPA_COVER);
  tile_image = NULL;
}

static void set_tile_opa(void *unused, int32_t opa) {
  (void)unused;
  lv_obj_set_style_opa(picture, (lv_opa_t)opa, 0);
  lv_obj_set_style_opa(logo, (lv_opa_t)opa, 0);
}

static void show_tile_logo(const lv_image_dsc_t *image, int width, int height) {
  if (lv_image_get_src(logo) != image) lv_image_set_src(logo, image);
  lv_obj_set_size(logo, width, height);
  lv_obj_center(logo);
  show_object(logo, 1);
}

static void fill_column(const struct ui_live_info_view *view, int width) {
  lv_obj_set_width(column, width);
  char line[UI_LONG_TEXT * 2];
  format_episode(view, line, sizeof line);
  set_fitted_line(episode, line, width);
  set_line(when, view->when);
  char described[UI_LONG_TEXT];
  ui_advice_describe(view->rating ? view->advice : 0, described, sizeof described);
  set_fitted_line(advice, described, advice_room(view, width));
  lv_obj_set_width(progress, width);
  show_object(progress, view->when[0] != 0);
  lv_bar_set_value(progress, view->progress_per_mille, LV_ANIM_OFF);
  lv_obj_set_style_bg_color(progress,
    lv_color_hex(view->recording ? COLOUR_RECORD : COLOUR_PRIMARY), LV_PART_INDICATOR);
  lv_obj_set_width(synopsis, width);
  char fitted[FITTED_SIZE];
  ui_text_fit(fitted, sizeof fitted, synopsis, view->synopsis, width, view->synopsis_lines);
  ui_set_wrapped_text(synopsis, fitted);
  show_object(synopsis, view->synopsis[0] != 0);
  set_fitted_line(next, view->next, width);
  lv_obj_set_style_max_width(episode, width, 0);
  lv_obj_set_style_max_width(next, width, 0);
}

static int details_for(const struct ui_live_info_view *view) {
  return view->event_id && details.event_id == view->event_id;
}

static void format_episode(const struct ui_live_info_view *view, char *out, size_t size) {
  const char *numbering = details_for(view) ? details.episode : "";
  if (numbering[0] && view->episode[0]) {
    snprintf(out, size, "%s · %s", numbering, view->episode);
    return;
  }
  snprintf(out, size, "%s", numbering[0] ? numbering : view->episode);
}

static lv_obj_t *single_line(lv_obj_t *parent, const lv_font_t *font, uint32_t colour) {
  lv_obj_t *label = ui_text(parent, font, colour, "");
  lv_label_set_long_mode(label, LV_LABEL_LONG_MODE_DOTS);
  lv_obj_set_style_max_height(label, lv_font_get_line_height(font), 0);
  return label;
}

static void set_line(lv_obj_t *label, const char *text) {
  lv_label_set_text(label, text);
  show_object(label, text[0] != 0);
}

static void set_fitted_line(lv_obj_t *label, const char *text, int width) {
  char fitted[FITTED_SIZE];
  ui_text_fit(fitted, sizeof fitted, label, text, width, 1);
  set_line(label, fitted);
}

static int advice_room(const struct ui_live_info_view *view, int width) {
  lv_point_t when_size;
  lv_text_get_size(&when_size, view->when, ui_fonts.body, 0, 0, LV_COORD_MAX, LV_TEXT_FLAG_NONE);
  const int when_width = view->when[0] ? when_size.x + WHEN_ROW_GAP : 0;
  return width - when_width;
}

static void show_object(lv_obj_t *object, int visible) {
  if (visible) lv_obj_remove_flag(object, LV_OBJ_FLAG_HIDDEN);
  else lv_obj_add_flag(object, LV_OBJ_FLAG_HIDDEN);
}
