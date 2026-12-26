struct settings_walk {
  const char *name;
  int root_row;
  int group_row;
  int rows;
};

static void open_walk_row(int root_row, int group_row) {
  ui_open_place(UI_PLACE_LIVE_TV);
  ui_open_place(UI_PLACE_SETTINGS);
  press(UI_KEY_BACK, 4);
  ui_open_place(UI_PLACE_SETTINGS);
  press(UI_KEY_UP, ui_settings_row());
  press(UI_KEY_DOWN, root_row);
  press(UI_KEY_OK, 1);
  press(UI_KEY_UP, ui_settings_row());
  if (group_row < 0) return;
  press(UI_KEY_DOWN, group_row);
  press(UI_KEY_OK, 1);
}

static void capture_settings_walk(lv_display_t *display, const char *directory,
  const struct settings_walk *walk) {
  for (int row = 0; row < walk->rows; row++) {
    char name[64];
    snprintf(name, sizeof name, "dz-%s-%d", walk->name, row);
    open_walk_row(walk->root_row, walk->group_row < 0 ? row : walk->group_row);
    if (walk->group_row >= 0) {
      press(UI_KEY_UP, ui_settings_row());
      press(UI_KEY_DOWN, row);
      press(UI_KEY_OK, 1);
    }
    capture(display, directory, name);
  }
}

static void check_hint_order(void) {
  static const char *const wanted[] = {"Open", "Up", "Leave", "Delete", "Sort", "Filter", "Menu",
    "Day", "Page"};
  lv_obj_t *bar = ui_hint_bar(lv_screen_active(), ui_px(1200), 0);
  ui_page_hint(bar, 2, 1);
  ui_key_hint(bar, "Info", "Menu");
  ui_colour_hint(bar, COLOUR_KEY_YELLOW, "Filter");
  ui_key_hint(bar, "Exit", "Leave");
  ui_colour_hint(bar, COLOUR_RECORD, "Delete");
  ui_glyph_hint(bar, UI_GLYPH_REWIND, UI_GLYPH_FAST_FORWARD, "Day");
  ui_colour_hint(bar, COLOUR_KEY_GREEN, "Sort");
  ui_key_hint(bar, "Back", "Up");
  ui_key_hint(bar, "OK", "Open");
  const int count = (int)(sizeof wanted / sizeof *wanted);
  int in_order = (int)lv_obj_get_child_count(bar) == count;
  for (int i = 0; in_order && i < count; i++) {
    const char *text = lv_label_get_text(lv_obj_get_child(lv_obj_get_child(bar, i), -1));
    in_order = !strcmp(text, wanted[i]);
  }
  expect(in_order, "hints: a bar shows OK, Back, Exit, red, green, yellow, other keys, Page");
  lv_obj_delete(bar);
}

static lv_obj_t *label_starting(lv_obj_t *object, const char *start) {
  if (lv_obj_has_flag(object, LV_OBJ_FLAG_HIDDEN)) return NULL;
  const int label = lv_obj_check_type(object, &lv_label_class);
  if (label && !strncmp(lv_label_get_text(object), start, strlen(start))) return object;
  lv_obj_t *found = NULL;
  for (uint32_t i = 0; !found && i < lv_obj_get_child_count(object); i++) {
    found = label_starting(lv_obj_get_child(object, (int32_t)i), start);
  }
  return found;
}

static void check_message_fits_menu(void) {
  static const char message[] =
    "Radio is hidden from the menu. To show it, go to Settings › Channels › Radio";
  ui_open_place(UI_PLACE_LIVE_TV);
  press(UI_KEY_OK, 1);
  ui_show_line_refusal(message);
  lv_obj_t *label = label_starting(lv_screen_active(), "Radio is hidden");
  expect(label != NULL, "message: it shows on one line over live TV");
  press(UI_KEY_GUIDE, 1);
  lv_obj_update_layout(lv_screen_active());
  expect(label && lv_obj_get_width(label) <= ui_px(640), "message: it wraps when the menu opens");
  run_for(3000);
}

static int capture_design_screens(lv_display_t *display, const char *directory) {
  static const struct settings_walk walks[] = {
    {"system", 0, -1, 7}, {"channels", 1, -1, 8}, {"sound", 2, -1, 7}, {"recordings", 3, -1, 7},
    {"remote", 4, -1, 6}, {"network", 5, -1, 5}, {"games", 6, -1, 8}, {"parental", 0, 4, 6},
    {"radio", 1, 4, 4}, {"disk", 3, 6, 3}, {"power", 4, 0, 4},
  };
  show_clock(SAMPLE_NOW, 0);
  for (size_t i = 0; i < sizeof walks / sizeof *walks; i++) {
    capture_settings_walk(display, directory, &walks[i]);
  }
  check_hint_order();
  check_message_fits_menu();
  return failures ? 1 : 0;
}
