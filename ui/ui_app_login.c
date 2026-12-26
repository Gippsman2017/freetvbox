#include <stdio.h>
#include <string.h>
#include "ui_internal.h"

#define TEXT_X ui_px(4)
#define TEXT_WIDTH ui_px(720)
#define LINE_GAP ui_px(10)
#define DETAILS_GAP ui_px(16)
#define TILE_SIZE ui_px(176)
#define TILE_RADIUS ui_px(16)
#define COLUMN_GAP ui_px(40)
#define COLUMN_WIDTH (CONTENT_WIDTH - TEXT_X - TILE_SIZE - COLUMN_GAP)
#define LABEL_WIDTH ui_px(150)
#define VALUE_WIDTH (COLUMN_WIDTH - LABEL_WIDTH)
#define DETAIL_COUNT 3

static const char *const off_note = "Apps that work with TVHeadend, such as Freetvarr and Kodi, "
  "can list, play and set recordings with their own login. Choose On to make one.\n"
  "More: `furey.github.io/freetvbox/freetvarr`";
static const char *const on_note = "Use these details in a TVHeadend app, such as Freetvarr or "
  "Kodi.\nThey work on your home network only.\nMore: `furey.github.io/freetvbox/freetvarr`";
static const char *const detail_titles[DETAIL_COUNT] = {"Address", "Username", "Password"};

static lv_obj_t *note;
static lv_obj_t *details;
static lv_obj_t *tile;
static lv_obj_t *code;
static lv_obj_t *values[DETAIL_COUNT];
static char shown_address[UI_TEXT];

static void build_details(lv_obj_t *page);
static lv_obj_t *build_detail(lv_obj_t *column, const char *title);
static lv_obj_t *build_line(lv_obj_t *parent, const lv_font_t *font, uint32_t colour, int width);
static void show_note(const char *text, uint32_t colour);
static void show_details(const struct ui_app_login *login);
static void show_code(const char *address);
static int has_login(const struct ui_app_login *login);
static void set_hidden(lv_obj_t *object, int hidden);

void ui_app_login_create(lv_obj_t *page, int note_y) {
  note = ui_web_text_create(page, ui_fonts.body, COLOUR_TEXT_2, TEXT_WIDTH);
  lv_obj_set_pos(note, TEXT_X, note_y);
  build_details(page);
  const struct ui_app_login off = {0};
  ui_app_login_show(&off);
}

void ui_app_login_show(const struct ui_app_login *login) {
  if (login->state == UI_APP_LOGIN_OFF) show_note(off_note, COLOUR_TEXT_2);
  else if (login->state == UI_APP_LOGIN_WORKING) {
    show_note("Setting up the login\xe2\x80\xa6", COLOUR_TEXT_2);
  } else if (login->state == UI_APP_LOGIN_FAILED) {
    show_note("The login was not set up. Check that live TV works, then choose On again.",
      COLOUR_TEXT_2);
  } else if (login->state == UI_APP_LOGIN_CHANGED) {
    show_note("This login was changed in TVHeadend, so these details may no longer work.",
      COLOUR_WARNING);
  } else show_note(on_note, COLOUR_TEXT_2);
  set_hidden(details, !has_login(login));
  if (has_login(login)) show_details(login);
}

const char *ui_app_login_summary(const struct ui_app_login *login) {
  static const char *const summaries[] = {"Off", "Setting up", "On", "Changed in TVHeadend",
    "Not set up"};
  return summaries[login->state];
}

static void build_details(lv_obj_t *page) {
  details = lv_obj_create(page);
  lv_obj_remove_style_all(details);
  lv_obj_set_size(details, CONTENT_WIDTH - 2 * TEXT_X, TILE_SIZE);
  lv_obj_remove_flag(details, LV_OBJ_FLAG_SCROLLABLE);
  tile = lv_obj_create(details);
  lv_obj_remove_style_all(tile);
  lv_obj_set_size(tile, TILE_SIZE, TILE_SIZE);
  lv_obj_set_style_radius(tile, TILE_RADIUS, 0);
  lv_obj_set_style_bg_color(tile, lv_color_hex(COLOUR_BG), 0);
  lv_obj_set_style_bg_opa(tile, LV_OPA_COVER, 0);
  lv_obj_remove_flag(tile, LV_OBJ_FLAG_SCROLLABLE);
  code = lv_qrcode_create(tile);
  lv_qrcode_set_dark_color(code, lv_color_hex(COLOUR_TEXT_1));
  lv_qrcode_set_light_color(code, lv_color_hex(COLOUR_BG));
  lv_obj_t *column = lv_obj_create(details);
  lv_obj_remove_style_all(column);
  lv_obj_set_size(column, COLUMN_WIDTH, LV_SIZE_CONTENT);
  lv_obj_set_flex_flow(column, LV_FLEX_FLOW_COLUMN);
  lv_obj_set_style_pad_row(column, LINE_GAP, 0);
  lv_obj_remove_flag(column, LV_OBJ_FLAG_SCROLLABLE);
  for (int i = 0; i < DETAIL_COUNT; i++) values[i] = build_detail(column, detail_titles[i]);
  lv_obj_update_layout(column);
  lv_obj_align(column, LV_ALIGN_LEFT_MID, TILE_SIZE + COLUMN_GAP, 0);
}

static lv_obj_t *build_detail(lv_obj_t *column, const char *title) {
  lv_obj_t *row = lv_obj_create(column);
  lv_obj_remove_style_all(row);
  lv_obj_set_size(row, COLUMN_WIDTH, LV_SIZE_CONTENT);
  lv_obj_set_flex_flow(row, LV_FLEX_FLOW_ROW);
  lv_obj_set_flex_align(row, LV_FLEX_ALIGN_START, LV_FLEX_ALIGN_CENTER, LV_FLEX_ALIGN_CENTER);
  lv_obj_remove_flag(row, LV_OBJ_FLAG_SCROLLABLE);
  lv_obj_t *label = build_line(row, ui_fonts.body, COLOUR_TEXT_2, LABEL_WIDTH);
  lv_label_set_text(label, title);
  return build_line(row, ui_fonts.section, COLOUR_TEXT_1, VALUE_WIDTH);
}

static lv_obj_t *build_line(lv_obj_t *parent, const lv_font_t *font, uint32_t colour, int width) {
  lv_obj_t *label = ui_text(parent, font, colour, "");
  lv_label_set_long_mode(label, LV_LABEL_LONG_MODE_WRAP);
  lv_obj_set_width(label, width);
  return label;
}

static void show_note(const char *text, uint32_t colour) {
  lv_obj_set_style_text_color(note, lv_color_hex(colour), 0);
  ui_web_text_set(note, text);
  lv_obj_update_layout(note);
  lv_obj_set_pos(details, TEXT_X, lv_obj_get_y(note) + lv_obj_get_height(note) + DETAILS_GAP);
}

static void show_details(const struct ui_app_login *login) {
  lv_label_set_text(values[0], login->address[0] ? login->address : "Not connected");
  lv_label_set_text(values[1], login->username);
  lv_label_set_text(values[2], login->password);
  set_hidden(tile, !login->address[0]);
  show_code(login->address);
}

static void show_code(const char *address) {
  if (!address[0] || !strcmp(shown_address, address)) return;
  snprintf(shown_address, sizeof shown_address, "%s", address);
  const int modules = ui_qr_modules(strlen(address));
  lv_qrcode_set_size(code, modules * (TILE_SIZE / modules));
  lv_obj_center(code);
  lv_qrcode_update(code, address, (uint32_t)strlen(address));
}

static int has_login(const struct ui_app_login *login) {
  return (login->state == UI_APP_LOGIN_ON || login->state == UI_APP_LOGIN_CHANGED) &&
    login->password[0];
}

static void set_hidden(lv_obj_t *object, int hidden) {
  if (hidden) lv_obj_add_flag(object, LV_OBJ_FLAG_HIDDEN);
  else lv_obj_remove_flag(object, LV_OBJ_FLAG_HIDDEN);
}
