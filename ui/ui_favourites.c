#include "ui_internal.h"

#define HINT_X (SCREEN_PAD + ui_px(20))

static int favourites_only[2];
static lv_obj_t *hint_bar;
static lv_obj_t *yellow_hint;

static void show(lv_obj_t *object, int visible);
static const char *hint_label(int radio);

void ui_favourites_create(lv_obj_t *menu) {
  hint_bar = ui_hint_bar(menu, CONTENT_X - HINT_X, 0);
  lv_obj_align(hint_bar, LV_ALIGN_BOTTOM_LEFT, HINT_X, -SCREEN_PAD - UI_RAIL_HINT_STEP);
  yellow_hint = ui_colour_hint(hint_bar, COLOUR_KEY_YELLOW, "Favourites");
  show(hint_bar, 0);
}

void ui_favourites_set_only(int radio, int only) {
  favourites_only[radio != 0] = only != 0;
}

int ui_favourites_only_for(int radio) {
  return favourites_only[radio != 0] && ui_kind_favourites_count(radio) > 0;
}

int ui_favourites_render(int on_page, int radio) {
  show(hint_bar, on_page);
  lv_label_set_text(lv_obj_get_child(yellow_hint, 1), hint_label(radio));
  return on_page;
}

static const char *hint_label(int radio) {
  if (!ui_kind_favourites_count(radio)) return "Choose favourites";
  if (!ui_favourites_only_for(radio)) return "Favourites";
  return radio ? "All stations" : "All channels";
}

static void show(lv_obj_t *object, int visible) {
  if (visible) lv_obj_remove_flag(object, LV_OBJ_FLAG_HIDDEN);
  else lv_obj_add_flag(object, LV_OBJ_FLAG_HIDDEN);
}
