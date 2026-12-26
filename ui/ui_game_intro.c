#include <math.h>
#include <string.h>
#include "ui_clock.h"
#include "ui_game_cover_rules.h"
#include "ui_internal.h"
#include "fonts.h"

#define SCRIM_HEIGHT ui_px(190)
#define SCRIM_OPA 225
#define PROMPT_BOTTOM ui_px(42)
#define BADGE_RIGHT ui_px(44)
#define BADGE_BOTTOM ui_px(52)
#define OPTIONS_LEFT ui_px(44)
#define OPTIONS_BOTTOM ui_px(46)
#define OPTIONS_GAP ui_px(10)
#define OPTIONS_DOT ui_px(18)
#define CHIP_WIDTH ui_px(18)
#define CHIP_HEIGHT ui_px(14)
#define CHIP_GAP ui_px(6)
#define CHIP_RADIUS ui_px(3)
#define OK_GUARD_MS 300
#define PROMPT_FROM_MS 950
#define PROMPT_FADE_MS 400
#define PLAIN_TITLE_PX ui_px(104)
#define PLAIN_ICON_SIZE ui_px(150)
#define PLAIN_GAP ui_px(26)
#define PLAIN_LIFT ui_px(36)
#define OPA_STEP 8
#define TICK_PERIOD_MS 1000
#define SCALE_ONE 256
#define BURST_SCALE (SCALE_ONE * 400 / 180)
#define UNSET -100000
#define HERO_DRIFT_MS 66
#define LOOP_FRAME_MS 40
#define LOOP_FRAME_1080_MS 67

struct cover_object {
  lv_obj_t *object;
  int home_x;
  int home_y;
  int x;
  int y;
  int opa;
};

static lv_obj_t *layer;
static lv_obj_t *group;
static lv_obj_t *prompt;
static lv_obj_t *plain;
static lv_obj_t *plain_icon;
static lv_obj_t *plain_title;
static lv_font_t *plain_font;
static uint32_t opened_at;
static uint32_t entrance_at;
static float scale;
static const struct cover_spec *spec;
static lv_image_dsc_t plate_image;
static lv_image_dsc_t images[UI_COVER_IMAGES];
static lv_image_dsc_t band_image;
static lv_image_dsc_t mask_image;
static struct cover_object hero;
static struct cover_object logo;
static struct cover_object shine;
static struct cover_object band;
static struct cover_object burst;
static struct cover_object sprites[COVER_SPRITES];
static int logo_scale_x;
static int logo_scale_y;
static int logo_flash;
static int logo_design_width;
static int logo_design_bottom;
static uint32_t hero_moved_at;
static int64_t loop_frame_at;

static void build_plain(void);
static lv_font_t *plain_title_font(void);
static void build_scrim(void);
static void build_prompt(void);
static void build_badge(void);
static void build_options_key(void);
static void show_prompt_after(int delay_ms);
static void set_prompt_opa(void *unused, int32_t opa);
static void describe_cover(const struct ui_game_cover *cover);
static void describe_mask(const uint8_t *alpha, int width, int height);
static void add_plate(void);
static void add_hero(void);
static void add_logo(void);
static void add_burst(void);
static void add_sprites(void);
static lv_obj_t *add_image(lv_obj_t *parent, const lv_image_dsc_t *image);
static struct cover_object place_object(lv_obj_t *object, int x, int y);
static void start_ticking(void);
static void tick_cover(void *unused, int32_t value);
static int cover_on_top(void);
static int loop_frame_due(void);
static void pose_hero(float seconds, struct cover_point offset);
static void pose_logo(float seconds);
static void pose_burst(float seconds);
static void pose_shine(float seconds);
static void pose_sprites(float seconds);
static void move_object(struct cover_object *item, int x, int y);
static void fade_object(struct cover_object *item, float opacity);
static void show_object(struct cover_object *item, int shown);
static int stepped_opa(float opacity);
static int scaled(float design_px);
static void forget_cover(void);

void ui_game_intro_build(lv_obj_t *screen) {
  layer = lv_obj_create(screen);
  lv_obj_remove_style_all(layer);
  lv_obj_remove_flag(layer, LV_OBJ_FLAG_SCROLLABLE);
  lv_obj_set_size(layer, SCREEN_WIDTH, SCREEN_HEIGHT);
  lv_obj_set_style_bg_color(layer, lv_color_hex(COLOUR_BG), 0);
  lv_obj_set_style_bg_opa(layer, LV_OPA_COVER, 0);
  group = lv_obj_create(layer);
  lv_obj_remove_style_all(group);
  lv_obj_remove_flag(group, LV_OBJ_FLAG_SCROLLABLE);
  lv_obj_set_size(group, SCREEN_WIDTH, SCREEN_HEIGHT);
  build_plain();
  build_scrim();
  build_prompt();
  build_badge();
  build_options_key();
  lv_obj_add_flag(layer, LV_OBJ_FLAG_HIDDEN);
}

int ui_game_intro_open(int game, const struct ui_game_cover *cover) {
  ui_game_intro_hide();
  spec = cover_spec_of(game);
  if (!spec || cover->image_count < spec->image_count) {
    spec = NULL;
    return 1;
  }
  scale = (float)SCREEN_WIDTH / UI_DESIGN_WIDTH;
  describe_cover(cover);
  add_plate();
  if (spec->hero_in_front) {
    add_logo();
    add_burst();
    add_hero();
    add_sprites();
  } else {
    add_hero();
    add_sprites();
    add_logo();
    add_burst();
  }
  lv_obj_remove_flag(layer, LV_OBJ_FLAG_HIDDEN);
  opened_at = lv_tick_get();
  entrance_at = opened_at;
  loop_frame_at = ui_clock_ms() + (int64_t)(COVER_ENTRANCE_SECONDS * 1000);
  show_prompt_after(PROMPT_FROM_MS);
  start_ticking();
  tick_cover(NULL, 0);
  return 0;
}

void ui_game_intro_open_plain(enum ui_game_icon icon, const char *name) {
  ui_game_intro_hide();
  lv_obj_set_style_text_font(plain_title, plain_title_font(), 0);
  lv_label_set_text(plain_title, name);
  ui_game_icon_set(plain_icon, icon, 0);
  lv_obj_remove_flag(plain, LV_OBJ_FLAG_HIDDEN);
  lv_obj_remove_flag(layer, LV_OBJ_FLAG_HIDDEN);
  opened_at = lv_tick_get();
  show_prompt_after(OK_GUARD_MS);
}

void ui_game_intro_hide(void) {
  lv_anim_delete(NULL, set_prompt_opa);
  lv_anim_delete(NULL, tick_cover);
  lv_obj_add_flag(layer, LV_OBJ_FLAG_HIDDEN);
  lv_obj_add_flag(plain, LV_OBJ_FLAG_HIDDEN);
  forget_cover();
}

void ui_game_intro_hold_ok(void) {
  opened_at = lv_tick_get();
}

int ui_game_intro_plain(void) {
  return ui_game_intro_showing() && !lv_obj_has_flag(plain, LV_OBJ_FLAG_HIDDEN);
}

int ui_game_intro_showing(void) {
  return layer && !lv_obj_has_flag(layer, LV_OBJ_FLAG_HIDDEN);
}

int ui_game_intro_art_opa(void) {
  return ui_game_intro_showing() && spec ? LV_OPA_COVER : 0;
}

int ui_game_intro_takes_ok(void) {
  return lv_tick_elaps(opened_at) >= OK_GUARD_MS;
}

int ui_game_intro_try_ok(void) {
  if (ui_game_intro_takes_ok()) return 1;
  opened_at = lv_tick_get();
  return 0;
}

int ui_game_intro_animating(void) {
  return lv_anim_get(NULL, tick_cover) != NULL;
}

int ui_game_intro_prompt_opa(void) {
  return lv_obj_get_style_opa(prompt, 0);
}

int ui_game_intro_sprite_opa(int sprite) {
  if (!spec || sprite < 0 || sprite >= spec->sprite_count) return -1;
  return sprites[sprite].opa;
}

static void build_plain(void) {
  plain = lv_obj_create(layer);
  lv_obj_remove_style_all(plain);
  lv_obj_remove_flag(plain, LV_OBJ_FLAG_SCROLLABLE);
  lv_obj_set_size(plain, LV_SIZE_CONTENT, LV_SIZE_CONTENT);
  lv_obj_set_flex_flow(plain, LV_FLEX_FLOW_COLUMN);
  lv_obj_set_flex_align(plain, LV_FLEX_ALIGN_CENTER, LV_FLEX_ALIGN_CENTER, LV_FLEX_ALIGN_CENTER);
  lv_obj_set_style_pad_row(plain, PLAIN_GAP, 0);
  plain_icon = ui_game_icon_create(plain, PLAIN_ICON_SIZE);
  plain_title = ui_text(plain, ui_fonts.display, COLOUR_TEXT_1, "");
  lv_obj_align(plain, LV_ALIGN_CENTER, 0, -PLAIN_LIFT);
  lv_obj_add_flag(plain, LV_OBJ_FLAG_HIDDEN);
}

static lv_font_t *plain_title_font(void) {
  if (!plain_font) {
    plain_font = lv_tiny_ttf_create_data(figtree_extrabold, figtree_extrabold_size, PLAIN_TITLE_PX);
  }
  return plain_font;
}

static void build_scrim(void) {
  lv_obj_t *scrim = lv_obj_create(layer);
  lv_obj_remove_style_all(scrim);
  lv_obj_set_size(scrim, SCREEN_WIDTH, SCRIM_HEIGHT);
  lv_obj_align(scrim, LV_ALIGN_BOTTOM_MID, 0, 0);
  lv_obj_set_style_bg_color(scrim, lv_color_hex(COLOUR_BG), 0);
  lv_obj_set_style_bg_grad_color(scrim, lv_color_hex(COLOUR_BG), 0);
  lv_obj_set_style_bg_grad_dir(scrim, LV_GRAD_DIR_VER, 0);
  lv_obj_set_style_bg_main_opa(scrim, LV_OPA_TRANSP, 0);
  lv_obj_set_style_bg_grad_opa(scrim, SCRIM_OPA, 0);
  lv_obj_set_style_bg_opa(scrim, LV_OPA_COVER, 0);
}

static void build_prompt(void) {
  prompt = ui_text(layer, ui_fonts.title, COLOUR_TEXT_1, "Press OK to start");
  lv_obj_align(prompt, LV_ALIGN_BOTTOM_MID, 0, -PROMPT_BOTTOM);
}

static void build_badge(void) {
  lv_obj_t *badge = lv_obj_create(layer);
  lv_obj_remove_style_all(badge);
  const int width = BRAND_CHIP_COUNT * CHIP_WIDTH + (BRAND_CHIP_COUNT - 1) * CHIP_GAP;
  lv_obj_set_size(badge, width, CHIP_HEIGHT);
  lv_obj_align(badge, LV_ALIGN_BOTTOM_RIGHT, -BADGE_RIGHT, -BADGE_BOTTOM);
  for (int i = 0; i < BRAND_CHIP_COUNT; i++) {
    lv_obj_t *chip = lv_obj_create(badge);
    lv_obj_remove_style_all(chip);
    lv_obj_set_size(chip, CHIP_WIDTH, CHIP_HEIGHT);
    lv_obj_set_pos(chip, i * (CHIP_WIDTH + CHIP_GAP), 0);
    lv_obj_set_style_radius(chip, CHIP_RADIUS, 0);
    lv_obj_set_style_bg_color(chip, lv_color_hex(ui_brand_chip_colours[i]), 0);
    lv_obj_set_style_bg_opa(chip, LV_OPA_COVER, 0);
  }
}

static void build_options_key(void) {
  lv_obj_t *row = lv_obj_create(layer);
  lv_obj_remove_style_all(row);
  lv_obj_remove_flag(row, LV_OBJ_FLAG_SCROLLABLE);
  lv_obj_set_size(row, LV_SIZE_CONTENT, LV_SIZE_CONTENT);
  lv_obj_set_flex_flow(row, LV_FLEX_FLOW_ROW);
  lv_obj_set_flex_align(row, LV_FLEX_ALIGN_START, LV_FLEX_ALIGN_CENTER, LV_FLEX_ALIGN_CENTER);
  lv_obj_set_style_pad_column(row, OPTIONS_GAP, 0);
  lv_obj_t *dot = lv_obj_create(row);
  lv_obj_remove_style_all(dot);
  lv_obj_set_size(dot, OPTIONS_DOT, OPTIONS_DOT);
  lv_obj_set_style_radius(dot, LV_RADIUS_CIRCLE, 0);
  lv_obj_set_style_bg_color(dot, lv_color_hex(COLOUR_KEY_YELLOW), 0);
  lv_obj_set_style_bg_opa(dot, LV_OPA_COVER, 0);
  ui_text(row, ui_fonts.section, COLOUR_TEXT_1, "Options");
  lv_obj_align(row, LV_ALIGN_BOTTOM_LEFT, OPTIONS_LEFT, -OPTIONS_BOTTOM);
}

static void show_prompt_after(int delay_ms) {
  lv_anim_delete(NULL, set_prompt_opa);
  set_prompt_opa(NULL, LV_OPA_TRANSP);
  lv_anim_t animation;
  lv_anim_init(&animation);
  lv_anim_set_var(&animation, NULL);
  lv_anim_set_values(&animation, LV_OPA_TRANSP, LV_OPA_COVER);
  lv_anim_set_delay(&animation, (uint32_t)delay_ms);
  lv_anim_set_duration(&animation, PROMPT_FADE_MS);
  lv_anim_set_exec_cb(&animation, set_prompt_opa);
  lv_anim_start(&animation);
}

static void set_prompt_opa(void *unused, int32_t opa) {
  (void)unused;
  lv_obj_set_style_opa(prompt, (lv_opa_t)opa, 0);
}

static void describe_cover(const struct ui_game_cover *cover) {
  ui_describe_xrgb(&plate_image, cover->plate.pixels, cover->plate.width, cover->plate.height);
  for (int i = 0; i < spec->image_count; i++) {
    const struct ui_cover_picture *picture = &cover->images[i];
    ui_describe_argb(&images[i], picture->pixels, picture->width, picture->height);
  }
  ui_describe_argb(&band_image, cover->band.pixels, cover->band.width, cover->band.height);
  const struct ui_cover_picture *logo_picture = &cover->images[COVER_LOGO_IMAGE];
  describe_mask(cover->logo_mask, logo_picture->width, logo_picture->height);
}

static void describe_mask(const uint8_t *alpha, int width, int height) {
  memset(&mask_image, 0, sizeof mask_image);
  mask_image.header.magic = LV_IMAGE_HEADER_MAGIC;
  mask_image.header.cf = LV_COLOR_FORMAT_A8;
  mask_image.header.w = (uint32_t)width;
  mask_image.header.h = (uint32_t)height;
  mask_image.header.stride = (uint32_t)width;
  mask_image.data_size = (uint32_t)(width * height);
  mask_image.data = alpha;
}

static void add_plate(void) {
  lv_obj_t *plate = add_image(group, &plate_image);
  lv_obj_set_pos(plate, 0, 0);
}

static void add_hero(void) {
  lv_obj_t *object = add_image(group, &images[COVER_HERO_IMAGE]);
  hero = place_object(object, scaled((float)spec->hero_x), scaled((float)spec->hero_y));
}

static void add_logo(void) {
  const lv_image_dsc_t *image = &images[COVER_LOGO_IMAGE];
  const int width = (int)image->header.w;
  const int height = (int)image->header.h;
  const int x = scaled((float)spec->logo_x);
  const int y = scaled((float)spec->logo_y);
  logo_design_width = (int)lroundf((float)width / scale);
  logo_design_bottom = spec->logo_y + (int)lroundf((float)height / scale);
  lv_obj_t *object = add_image(group, image);
  lv_image_set_pivot(object, width / 2, height);
  lv_obj_set_style_image_recolor(object, lv_color_white(), 0);
  logo = place_object(object, x, y);
  logo_scale_x = SCALE_ONE;
  logo_scale_y = SCALE_ONE;
  logo_flash = 0;
  lv_obj_t *mask = lv_obj_create(group);
  lv_obj_remove_style_all(mask);
  lv_obj_remove_flag(mask, LV_OBJ_FLAG_SCROLLABLE);
  lv_obj_set_size(mask, width, height);
  lv_obj_set_style_bitmap_mask_src(mask, &mask_image, 0);
  shine = place_object(mask, x, y);
  lv_obj_add_flag(mask, LV_OBJ_FLAG_HIDDEN);
  band = place_object(add_image(mask, &band_image), 0, 0);
}

static void add_burst(void) {
  const lv_image_dsc_t *image = &images[spec->glint_image];
  const int width = (int)image->header.w;
  const int height = (int)image->header.h;
  const lv_image_dsc_t *logo_image = &images[COVER_LOGO_IMAGE];
  const int x = logo.home_x + (int)logo_image->header.w / 2 - width / 2;
  const int y = logo.home_y + (int)logo_image->header.h / 2 - height / 2;
  lv_obj_t *object = add_image(group, image);
  lv_image_set_pivot(object, width / 2, height / 2);
  lv_image_set_scale(object, BURST_SCALE);
  burst = place_object(object, x, y);
  lv_obj_add_flag(object, LV_OBJ_FLAG_HIDDEN);
}

static void add_sprites(void) {
  for (int i = 0; i < spec->sprite_count; i++) {
    lv_obj_t *object = add_image(group, &images[spec->sprites[i].image]);
    sprites[i] = place_object(object, 0, 0);
    sprites[i].x = UNSET;
    lv_obj_add_flag(object, LV_OBJ_FLAG_HIDDEN);
  }
}

static lv_obj_t *add_image(lv_obj_t *parent, const lv_image_dsc_t *image) {
  lv_obj_t *object = lv_image_create(parent);
  lv_obj_remove_flag(object, LV_OBJ_FLAG_CLICKABLE);
  lv_image_set_src(object, image);
  return object;
}

static struct cover_object place_object(lv_obj_t *object, int x, int y) {
  lv_obj_set_pos(object, x, y);
  return (struct cover_object){object, x, y, x, y, LV_OPA_COVER};
}

static void start_ticking(void) {
  lv_anim_t animation;
  lv_anim_init(&animation);
  lv_anim_set_var(&animation, NULL);
  lv_anim_set_values(&animation, 0, TICK_PERIOD_MS);
  lv_anim_set_duration(&animation, TICK_PERIOD_MS);
  lv_anim_set_repeat_count(&animation, LV_ANIM_REPEAT_INFINITE);
  lv_anim_set_exec_cb(&animation, tick_cover);
  lv_anim_start(&animation);
}

static void tick_cover(void *unused, int32_t value) {
  (void)unused;
  (void)value;
  if (!spec || !cover_on_top()) return;
  const float seconds = (float)lv_tick_elaps(entrance_at) / 1000.0f;
  const int looping = seconds >= COVER_ENTRANCE_SECONDS;
  if (looping && !loop_frame_due()) return;
  const struct cover_point hero_offset = cover_hero_offset(spec, seconds);
  if (!looping || lv_tick_elaps(hero_moved_at) >= HERO_DRIFT_MS) pose_hero(seconds, hero_offset);
  pose_logo(seconds);
  pose_burst(seconds);
  pose_shine(seconds);
  pose_sprites(seconds);
}

static int cover_on_top(void) {
  return !ui_screensaver_showing() && !ui_help_showing() && !ui_pin_showing() &&
    ui_notice_shown() == UI_NOTICE_NONE && !ui_update_prompt_showing() &&
    !ui_updating_showing() && !ui_resolution_confirm_showing() && !ui_pair_showing();
}

static int loop_frame_due(void) {
  const int64_t now = ui_clock_ms();
  if (now < loop_frame_at) return 0;
  const uint32_t period = SCREEN_WIDTH > UI_DESIGN_WIDTH ? LOOP_FRAME_1080_MS : LOOP_FRAME_MS;
  loop_frame_at += period;
  if (now >= loop_frame_at) loop_frame_at = now + period;
  return 1;
}

static void pose_hero(float seconds, struct cover_point offset) {
  const int x = hero.home_x + scaled(offset.x);
  const int y = hero.home_y + scaled(offset.y);
  if (x != hero.x || y != hero.y) hero_moved_at = lv_tick_get();
  move_object(&hero, x, y);
  fade_object(&hero, cover_hero_opacity(seconds));
}

static void pose_logo(float seconds) {
  const struct cover_logo_pose pose = cover_logo_pose(logo_design_bottom, seconds);
  show_object(&logo, pose.shown);
  move_object(&logo, logo.home_x, logo.home_y - scaled(pose.drop));
  const int scale_x = (int)lroundf(pose.scale_x * SCALE_ONE);
  const int scale_y = (int)lroundf(pose.scale_y * SCALE_ONE);
  if (scale_x != logo_scale_x) lv_image_set_scale_x(logo.object, (uint32_t)scale_x);
  if (scale_y != logo_scale_y) lv_image_set_scale_y(logo.object, (uint32_t)scale_y);
  logo_scale_x = scale_x;
  logo_scale_y = scale_y;
  const int flash = stepped_opa(pose.flash);
  if (flash != logo_flash) lv_obj_set_style_image_recolor_opa(logo.object, (lv_opa_t)flash, 0);
  logo_flash = flash;
}

static void pose_burst(float seconds) {
  fade_object(&burst, cover_burst_opacity(seconds));
}

static void pose_shine(float seconds) {
  const float loop_seconds = seconds - COVER_ENTRANCE_SECONDS;
  const int left = scaled(cover_shine_left(logo_design_width, loop_seconds));
  const int width = (int)band_image.header.w;
  const int logo_width = (int)images[COVER_LOGO_IMAGE].header.w;
  const int crossing = loop_seconds >= 0 && left < logo_width && left + width > 0;
  show_object(&shine, crossing);
  if (crossing) move_object(&band, left, 0);
}

static void pose_sprites(float seconds) {
  const float loop_seconds = seconds - COVER_ENTRANCE_SECONDS;
  const struct cover_point hero_offset = {(float)(hero.x - hero.home_x) / scale,
    (float)(hero.y - hero.home_y) / scale};
  for (int i = 0; i < spec->sprite_count; i++) {
    const struct cover_sprite *sprite = &spec->sprites[i];
    struct cover_object *item = &sprites[i];
    const float opacity = loop_seconds < 0 ? 0 : cover_sprite_opacity(sprite, loop_seconds);
    fade_object(item, opacity);
    if (!item->opa) continue;
    struct cover_point centre = cover_sprite_centre(sprite, loop_seconds);
    if (sprite->attached) {
      centre.x += hero_offset.x;
      centre.y += hero_offset.y;
    }
    const lv_image_dsc_t *image = &images[sprite->image];
    move_object(item, scaled(centre.x) - (int)image->header.w / 2,
      scaled(centre.y) - (int)image->header.h / 2);
  }
}

static void move_object(struct cover_object *item, int x, int y) {
  if (item->x == x && item->y == y) return;
  item->x = x;
  item->y = y;
  lv_obj_set_pos(item->object, x, y);
}

static void fade_object(struct cover_object *item, float opacity) {
  const int opa = stepped_opa(opacity);
  if (opa == item->opa) return;
  show_object(item, opa > 0);
  if (opa) lv_obj_set_style_image_opa(item->object, (lv_opa_t)opa, 0);
  item->opa = opa;
}

static void show_object(struct cover_object *item, int shown) {
  if (shown == !lv_obj_has_flag(item->object, LV_OBJ_FLAG_HIDDEN)) return;
  if (shown) lv_obj_remove_flag(item->object, LV_OBJ_FLAG_HIDDEN);
  else lv_obj_add_flag(item->object, LV_OBJ_FLAG_HIDDEN);
}

static int stepped_opa(float opacity) {
  const int opa = (int)lroundf(opacity * LV_OPA_COVER);
  if (opa < OPA_STEP / 2) return 0;
  if (opa > LV_OPA_COVER - OPA_STEP / 2) return LV_OPA_COVER;
  return (opa + OPA_STEP / 2) / OPA_STEP * OPA_STEP;
}

static int scaled(float design_px) {
  return (int)lroundf(design_px * scale);
}

static void forget_cover(void) {
  if (!spec) return;
  spec = NULL;
  lv_obj_clean(group);
  lv_image_cache_drop(&plate_image);
  for (int i = 0; i < UI_COVER_IMAGES; i++) {
    if (images[i].data) lv_image_cache_drop(&images[i]);
  }
  lv_image_cache_drop(&band_image);
  lv_image_cache_drop(&mask_image);
  memset(&plate_image, 0, sizeof plate_image);
  memset(images, 0, sizeof images);
  memset(&band_image, 0, sizeof band_image);
  memset(&mask_image, 0, sizeof mask_image);
}
