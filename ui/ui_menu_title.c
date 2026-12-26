#include <stdio.h>
#include <string.h>
#include <time.h>
#include "ui_internal.h"
#include "ui_title_text.h"

#define TITLE_MAX_WIDTH ui_px(620)
#define MORNING_FROM 5
#define AFTERNOON_FROM 12
#define EVENING_FROM 17
#define COVERED_OPA LV_OPA_30

static lv_obj_t *title;
static lv_obj_t *brand;
static enum ui_menu_title choice;
static char name[UI_TITLE_TEXT_BYTES];
static int hour = -1;
static int32_t muted;

static void show_title(void);
static const char *shown_text(void);
static void fit_width(const char *text);

lv_obj_t *ui_menu_title_create(lv_obj_t *parent, lv_obj_t *wordmark) {
  brand = wordmark;
  title = ui_text(parent, ui_fonts.display, COLOUR_TEXT_1, "");
  lv_obj_set_style_text_letter_space(title, ui_px(-1), 0);
  lv_label_set_long_mode(title, LV_LABEL_LONG_MODE_DOTS);
  lv_obj_set_height(title, lv_font_get_line_height(ui_fonts.display));
  lv_obj_add_flag(title, LV_OBJ_FLAG_HIDDEN);
  return title;
}

void ui_set_menu_title(enum ui_menu_title chosen, const char *typed) {
  if (typed) ui_title_text_clean(typed, name, sizeof name, UI_MENU_TITLE_NAME_LIMIT);
  const int known = chosen >= UI_MENU_TITLE_FREETVBOX && chosen < UI_MENU_TITLE_COUNT;
  choice = known ? chosen : UI_MENU_TITLE_FREETVBOX;
  if (choice == UI_MENU_TITLE_CUSTOM && !name[0]) choice = UI_MENU_TITLE_FREETVBOX;
  show_title();
}

enum ui_menu_title ui_menu_title(void) {
  return choice;
}

const char *ui_menu_title_name(void) {
  return name;
}

const char *ui_menu_greeting(void) {
  if (hour < 0) return "Welcome";
  if (hour < MORNING_FROM) return "Late night";
  if (hour < AFTERNOON_FROM) return "Good morning";
  if (hour < EVENING_FROM) return "Good afternoon";
  return "Good evening";
}

void ui_menu_title_set_clock(int64_t now, int clock_set) {
  int next = -1;
  if (clock_set) {
    const time_t seconds = (time_t)now;
    struct tm local;
    localtime_r(&seconds, &local);
    next = local.tm_hour;
  }
  if (next == hour) return;
  hour = next;
  if (choice == UI_MENU_TITLE_GREETING) show_title();
}

void ui_menu_title_avoid(lv_obj_t *cover) {
  if (!title) return;
  int overlaps = 0;
  if (cover) {
    lv_obj_update_layout(cover);
    lv_area_t title_area;
    lv_area_t cover_area;
    lv_obj_get_coords(title, &title_area);
    lv_obj_get_coords(cover, &cover_area);
    overlaps = title_area.x2 >= cover_area.x1 && title_area.y2 >= cover_area.y1;
  }
  lv_obj_set_style_opa(title, overlaps ? COVERED_OPA : LV_OPA_COVER, 0);
}

void ui_menu_title_mute(int32_t amount) {
  muted = amount;
  if (!title) return;
  const lv_color_t colour = lv_color_mix(lv_color_hex(COLOUR_TEXT_4), lv_color_hex(COLOUR_TEXT_1),
    (uint8_t)amount);
  lv_obj_set_style_text_color(title, colour, 0);
}

uint32_t ui_menu_title_colour(void) {
  return lv_color_to_u32(lv_obj_get_style_text_color(title, 0)) & 0xffffff;
}

lv_obj_t *ui_menu_title_shown(void) {
  return choice == UI_MENU_TITLE_FREETVBOX ? brand : title;
}

static void show_title(void) {
  if (!title) return;
  if (choice == UI_MENU_TITLE_FREETVBOX) {
    lv_obj_add_flag(title, LV_OBJ_FLAG_HIDDEN);
    lv_obj_remove_flag(brand, LV_OBJ_FLAG_HIDDEN);
    return;
  }
  fit_width(shown_text());
  lv_label_set_text(title, shown_text());
  lv_obj_add_flag(brand, LV_OBJ_FLAG_HIDDEN);
  lv_obj_remove_flag(title, LV_OBJ_FLAG_HIDDEN);
}

static const char *shown_text(void) {
  return choice == UI_MENU_TITLE_CUSTOM ? name : ui_menu_greeting();
}

static void fit_width(const char *text) {
  lv_point_t size;
  lv_text_get_size(&size, text, ui_fonts.display, ui_px(-1), 0, LV_COORD_MAX, LV_TEXT_FLAG_NONE);
  lv_obj_set_width(title, size.x < TITLE_MAX_WIDTH ? size.x + 1 : TITLE_MAX_WIDTH);
}
