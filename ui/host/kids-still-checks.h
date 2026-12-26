static uint32_t kids_page[MAX_PIXELS];

static void copy_kids_page(uint32_t *out) {
  const int left = ui_px(314);
  const int top = CONTENT_Y;
  for (int y = 0; y < ui_px(508); y++) {
    memcpy(out + (size_t)y * (size_t)ui_px(902), box_layer + (size_t)(top + y) * WIDTH + left,
      (size_t)ui_px(902) * sizeof *out);
  }
}

static void expect_first_frame_whole(lv_display_t *display, const char *directory,
  const char *name) {
  static uint32_t first[MAX_PIXELS];
  char what[128];
  capture_after(display, directory, name, 0);
  expect(on_kids_row(), "kids still: the focus is on Kids");
  expect(ui_kids_still_held(), "kids still: the first frame holds the pictures");
  copy_kids_page(first);
  settle(display);
  copy_kids_page(kids_page);
  snprintf(what, sizeof what, "%s: the first frame is the whole page", name);
  expect(!memcmp(first, kids_page, (size_t)ui_px(902) * (size_t)ui_px(508) * sizeof *first), what);
}

static void check_still_after_start(lv_display_t *display, const char *directory) {
  ui_open_place(UI_PLACE_RECORDINGS);
  press(UI_KEY_BACK, 1);
  lv_refr_now(display);
  press(UI_KEY_DOWN, 2);
  expect_first_frame_whole(display, directory, "kids-w1-after-start");
}

static void check_still_in_passing(lv_display_t *display) {
  for (int pass = 0; pass < 12; pass++) {
    press(pass & 1 ? UI_KEY_DOWN : UI_KEY_UP, 1);
    run_for(20);
    lv_refr_now(display);
    if (!on_kids_row()) continue;
    static uint32_t now[MAX_PIXELS];
    copy_kids_page(now);
    expect(!memcmp(now, kids_page, (size_t)ui_px(902) * (size_t)ui_px(508) * sizeof *now),
      "kids still: a quick pass shows the whole page");
  }
  ui_show_kids_row();
}

static void check_still_after_watching(lv_display_t *display, const char *directory) {
  tune_number(2);
  run_for(200);
  const struct ui_channel before = kids_channels[1];
  snprintf(kids_channels[1].now, sizeof kids_channels[1].now, "Now: The Loud House");
  kids_host_channels();
  run_for(3 * 60 * 1000);
  ui_stop_live();
  ui_show_kids_row();
  expect_first_frame_whole(display, directory, "kids-w2-after-tv");
  kids_channels[1] = before;
  kids_host_channels();
}

static void check_still_after_kids(lv_display_t *display, const char *directory) {
  kids_host_open();
  run_for(RETURN_WAIT_MS);
  kids_press(UI_KEY_DOWN, 2);
  kids_press(UI_KEY_RIGHT, 3);
  run_for(500);
  kids_host_leave();
  ui_show_kids_row();
  expect_first_frame_whole(display, directory, "kids-w3-after-kids");
}

static void check_still_at_bedtime(lv_display_t *display, const char *directory) {
  static struct ui_kids_rules chosen;
  press(UI_KEY_DOWN, 1);
  kids_menu_saved_copy(&chosen);
  chosen.locked = 1;
  chosen.bedtime.on = 1;
  kids_host_save(&chosen);
  kids_clock(SAMPLE_NOW, 1);
  press(UI_KEY_UP, 1);
  expect_first_frame_whole(display, directory, "kids-w4-bedtime");
}

static void check_kids_still(lv_display_t *display, const char *directory) {
  start_open_kids(KIDS_PIN, 1);
  ui_show_home();
  check_still_after_start(display, directory);
  check_still_in_passing(display);
  check_still_after_watching(display, directory);
  check_still_after_kids(display, directory);
  check_still_at_bedtime(display, directory);
  end_kids_checks();
}
