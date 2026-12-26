#define ROWS_STRIP_WIDTH ui_px(1130)
#define ROWS_CARD_WIDTH ui_px(297)
#define ROWS_CARD_PITCH ui_px(319)
#define ROWS_CARD_GAP (ROWS_CARD_PITCH - ROWS_CARD_WIDTH)
#define ROWS_FIRST_X ui_px(18)
#define ROWS_FRAME_LIMIT ui_px(170)
#define ROWS_FRAME_MS 20
#define ROWS_HOLD_DELAY_MS 500
#define ROWS_HOLD_REPEAT_MS 150
#define ROWS_WHOLE_PLACES 3
#define ROWS_SEEN 8
#define ROWS_GAMES 6
#define ROWS_SERIES 4
#define ROWS_WALK_STEPS 500

struct rows_frames {
  lv_display_t *display;
  int rings_counted;
  int known[UI_KIDS_SHELVES];
  int before[UI_KIDS_SHELVES][2 * UI_KIDS_GAME_LIMIT];
};

struct rows_places {
  char focused[UI_GAME_PATH_TEXT];
  int x[UI_KIDS_SHELVES][ROWS_SEEN];
};

struct rows_model {
  int shelf;
  int on[UI_KIDS_SHELVES][ROWS_GAMES];
  int column[UI_KIDS_SHELVES];
  int first[UI_KIDS_SHELVES];
};

static struct rows_frames rows_frames;
static const char *const rows_names[UI_KIDS_SHELVES][ROWS_GAMES] = {
  {"a3", "a1"},
  {"Play School", "Peppa Pig", "Octonauts", "Gymnastics Finals"},
  {"golf", "racer", "runner", "bricks", "snake", "tennis"},
};
static const int rows_sizes[UI_KIDS_SHELVES] = {2, ROWS_SERIES, ROWS_GAMES};

static int rows_wrapped(int value, int size) {
  const int rest = value % size;
  return rest < 0 ? rest + size : rest;
}

static void check_row_frame(enum ui_kids_shelf shelf) {
  struct rows_frames *frames = &rows_frames;
  const int count = ui_kids_shelves_cards_drawn(shelf);
  const int turns = ui_kids_shelves_count(shelf) > ROWS_WHOLE_PLACES;
  const int loop = count * ROWS_CARD_PITCH;
  int leftmost = INT_MAX;
  int rightmost = INT_MIN;
  int seen = 0;
  int jumped = 0;
  for (int column = 0; turns && column < count; column++) {
    const int x = ui_kids_shelves_card_x(shelf, column);
    const int was = frames->before[shelf][column];
    const int visible = x + ROWS_CARD_WIDTH > 0 && x < ROWS_STRIP_WIDTH;
    const int was_visible = was + ROWS_CARD_WIDTH > 0 && was < ROWS_STRIP_WIDTH;
    const int moved = rows_wrapped(x - was + loop / 2, loop) - loop / 2;
    const int leapt = moved != x - was && visible && was_visible;
    if (frames->known[shelf] == count && (abs(moved) > ROWS_FRAME_LIMIT || leapt)) jumped = 1;
    frames->before[shelf][column] = x;
    if (!visible) continue;
    seen++;
    if (x < leftmost) leftmost = x;
    if (x > rightmost) rightmost = x;
  }
  frames->known[shelf] = turns ? count : 0;
  if (!turns) return;
  const int even = rightmost - leftmost == (seen - 1) * ROWS_CARD_PITCH;
  const int filled = leftmost <= ROWS_CARD_GAP && rightmost + ROWS_CARD_PITCH >= ROWS_STRIP_WIDTH;
  if (jumped || !even || !filled) {
    printf("KIDS ROWS row %d jumped %d even %d filled %d left %d right %d seen %d\n", (int)shelf,
      jumped, even, filled, leftmost, rightmost, seen);
  }
  expect(!jumped, "kids rows: no card jumps while it is on the screen");
  expect(even && filled, "kids rows: a row that turns has no empty place");
}

static int rows_rings(lv_obj_t *object) {
  if (lv_obj_has_flag(object, LV_OBJ_FLAG_HIDDEN)) return 0;
  int rings = lv_obj_get_style_outline_width(object, 0) > 0;
  const uint32_t count = lv_obj_get_child_count(object);
  for (uint32_t i = 0; i < count; i++) rings += rows_rings(lv_obj_get_child(object, (int32_t)i));
  return rings;
}

static void rows_forget_frames(void) {
  memset(rows_frames.known, 0, sizeof rows_frames.known);
}

static void rows_run(int ms) {
  for (int elapsed = 0; elapsed < ms; elapsed += ROWS_FRAME_MS) {
    fake_ms += ROWS_FRAME_MS;
    lv_anim_refr_now();
    lv_timer_handler();
    lv_refr_now(rows_frames.display);
    for (int shelf = 0; shelf < UI_KIDS_SHELVES; shelf++) {
      check_row_frame((enum ui_kids_shelf)shelf);
    }
    if (!rows_frames.rings_counted) continue;
    expect(rows_rings(lv_screen_active()) + rows_rings(lv_layer_top()) == 1,
      "kids rows: one card has the focus ring in each frame");
  }
}

static void rows_send(enum ui_key key, int held) {
  if (!ui_kids_take_key(key, fake_ms, held)) ui_handle_key(key);
}

static void rows_press(enum ui_key key, int times, int ms) {
  for (int i = 0; i < times; i++) {
    rows_send(key, 0);
    rows_run(ms);
  }
}

static void rows_hold(enum ui_key key, int repeats) {
  rows_send(key, 0);
  rows_run(ROWS_HOLD_DELAY_MS);
  for (int i = 0; i < repeats; i++) {
    rows_send(key, 1);
    rows_run(ROWS_HOLD_REPEAT_MS);
  }
  rows_run(300);
}

static void rows_save(const struct rows_model *model) {
  struct ui_kids_rules chosen;
  choose_for_kids(&chosen);
  chosen.bedtime.on = 0;
  chosen.game_count = 0;
  for (int i = 0; i < 2; i++) {
    ui_kids_choose_channel(&chosen, rows_names[UI_KIDS_SHELF_TV][i],
      model->on[UI_KIDS_SHELF_TV][i]);
  }
  for (int i = 0; i < ROWS_SERIES; i++) {
    ui_kids_choose_series(&chosen, rows_names[UI_KIDS_SHELF_RECORDINGS][i],
      model->on[UI_KIDS_SHELF_RECORDINGS][i]);
  }
  for (int i = 0; i < ROWS_GAMES; i++) {
    if (model->on[UI_KIDS_SHELF_GAMES][i]) {
      ui_kids_choose_game(&chosen, rows_names[UI_KIDS_SHELF_GAMES][i], 1);
    }
  }
  kids_host_save(&chosen);
  rows_forget_frames();
  settle(rows_frames.display);
}

static struct rows_model rows_with(int channels, int series, int games) {
  struct rows_model model = {0};
  const int wanted[UI_KIDS_SHELVES] = {channels, series, games};
  for (int shelf = 0; shelf < UI_KIDS_SHELVES; shelf++) {
    for (int i = 0; i < wanted[shelf]; i++) model.on[shelf][i] = 1;
  }
  return model;
}

static void rows_open(const struct rows_model *model) {
  kids_intro_live = 0;
  kids_clock(SEVEN_PM, 1);
  rows_save(model);
  kids_host_open();
  ui_kids_stop();
  ui_kids_shelves_focus_first();
  settle(rows_frames.display);
}

static void expect_row_card(const char *card, const char *step) {
  char message[200];
  snprintf(message, sizeof message, "kids rows: %s: %s has the focus, not %s", step, card,
    ui_kids_shelves_focused());
  expect(!strcmp(ui_kids_shelves_focused(), card), message);
}

static struct rows_places rows_places(void) {
  struct rows_places places = {0};
  snprintf(places.focused, sizeof places.focused, "%s", ui_kids_shelves_focused());
  for (int shelf = 0; shelf < UI_KIDS_SHELVES; shelf++) {
    const int drawn = ui_kids_shelves_cards_drawn((enum ui_kids_shelf)shelf);
    for (int i = 0; i < drawn && i < ROWS_SEEN; i++) {
      places.x[shelf][i] = ui_kids_shelves_card_x((enum ui_kids_shelf)shelf, i);
    }
  }
  return places;
}

static void expect_same_rows(const struct rows_places *before, const char *focused,
  const char *step) {
  char message[200];
  settle(rows_frames.display);
  const struct rows_places after = rows_places();
  snprintf(message, sizeof message, "kids rows: %s: the focus is on %s, not %s", step, focused,
    after.focused);
  expect(!strcmp(focused, after.focused), message);
  snprintf(message, sizeof message, "kids rows: %s: each row is in the same place", step);
  expect(!memcmp(before->x, after.x, sizeof after.x), message);
}

static void expect_same_places(const struct rows_places *before, const char *step) {
  expect_same_rows(before, before->focused, step);
}

static void check_rows_that_fit(lv_display_t *display, const char *directory) {
  const struct rows_model model = rows_with(2, 3, 6);
  rows_open(&model);
  rows_press(UI_KEY_RIGHT, 1, 400);
  expect_row_card("a1", "2 channels, Right");
  rows_press(UI_KEY_RIGHT, 1, 400);
  expect_row_card("a3", "2 channels, Right on the last");
  rows_press(UI_KEY_LEFT, 1, 400);
  expect_row_card("a1", "2 channels, Left on the first");
  rows_hold(UI_KEY_RIGHT, 4);
  expect_row_card("a1", "2 channels, a held Right stops on the last");
  rows_press(UI_KEY_DOWN, 1, 400);
  rows_press(UI_KEY_RIGHT, 1, 400);
  expect_row_card("Octonauts", "3 shows, to the last");
  capture(display, directory, "kids-r1-three-last");
  rows_press(UI_KEY_RIGHT, 1, 400);
  expect_row_card("Play School", "3 shows, Right on the last");
  rows_press(UI_KEY_LEFT, 1, 400);
  expect_row_card("Octonauts", "3 shows, Left on the first");
  rows_hold(UI_KEY_LEFT, 5);
  expect_row_card("Play School", "3 shows, a held Left stops on the first");
  const struct rows_model one = rows_with(1, 3, 6);
  rows_open(&one);
  rows_press(UI_KEY_RIGHT, 1, 300);
  rows_press(UI_KEY_LEFT, 1, 300);
  expect_row_card("a3", "1 channel, Right and Left");
}

static void check_rows_that_turn(lv_display_t *display, const char *directory) {
  const struct rows_model model = rows_with(2, 4, 6);
  rows_open(&model);
  rows_frames.rings_counted = 1;
  rows_press(UI_KEY_DOWN, 1, 400);
  rows_send(UI_KEY_LEFT, 0);
  rows_run(60);
  capture_after(display, directory, "kids-r2-four-in-the-turn", 0);
  rows_run(500);
  expect_row_card("Gymnastics Finals", "4 shows, Left on the first");
  capture(display, directory, "kids-r3-four-after-left");
  rows_press(UI_KEY_RIGHT, 5, 400);
  expect_row_card("Play School", "4 shows, once round");
  rows_press(UI_KEY_RIGHT, 2, 80);
  rows_press(UI_KEY_LEFT, 1, 80);
  rows_press(UI_KEY_RIGHT, 1, 500);
  expect_row_card("Octonauts", "4 shows, quick presses");
  rows_press(UI_KEY_DOWN, 1, 400);
  rows_press(UI_KEY_LEFT, 2, 400);
  expect_row_card("golf", "6 games, to the first");
  rows_press(UI_KEY_LEFT, 1, 500);
  expect_row_card("tennis", "6 games, Left on the first");
  rows_press(UI_KEY_RIGHT, 3, 400);
  expect_row_card("runner", "6 games, three to the right");
  rows_hold(UI_KEY_RIGHT, 7);
  expect_row_card("tennis", "6 games, a held Right stops on the last");
  rows_send(UI_KEY_RIGHT, 0);
  rows_run(80);
  capture_after(display, directory, "kids-r4-six-in-the-turn", 0);
  rows_run(500);
  expect_row_card("golf", "6 games, Right on the last");
  capture(display, directory, "kids-r5-six-after-right");
  rows_press(UI_KEY_RIGHT, 3, 80);
  rows_press(UI_KEY_LEFT, 3, 80);
  rows_run(300);
  expect_row_card("golf", "6 games, quick presses both ways");
  rows_hold(UI_KEY_LEFT, 8);
  expect_row_card("golf", "6 games, a held Left stops on the first");
  rows_frames.rings_counted = 0;
}

static void rows_leave_and_open(void) {
  kids_host_leave();
  run_for(RETURN_WAIT_MS);
  kids_host_open();
}

static void rows_standby(void) {
  ui_kids_set_standby(1);
  run_for(500);
  ui_kids_set_standby(0);
}

static void rows_save_in_standby(const struct rows_model *model) {
  ui_kids_set_standby(1);
  rows_save(model);
  ui_kids_set_standby(0);
  settle(rows_frames.display);
}

static void rows_play_and_stop(void) {
  kids_press(UI_KEY_OK, 1);
  run_for(1500);
  expect(ui_watching() || ui_game_playing(), "kids rows: OK plays the card");
  if (ui_game_playing()) quit_built_in();
  else kids_press(UI_KEY_BACK, 1);
  run_for(1500);
  expect(ui_kids_over_menu() && !ui_watching() && !ui_game_playing(),
    "kids rows: the kids menu is back after the card");
}

static void check_rows_remember(lv_display_t *display, const char *directory) {
  static void (*const trips[])(void) = {rows_leave_and_open, rows_play_and_stop, rows_standby,
    rows_play_and_stop, rows_standby, rows_leave_and_open, rows_leave_and_open, rows_standby,
    rows_play_and_stop};
  static const char *const names[] = {"left and back", "played", "standby", "played", "standby",
    "left and back", "left and back", "standby", "played"};
  static const enum ui_key between[] = {UI_KEY_UP, UI_KEY_UP, UI_KEY_DOWN, UI_KEY_DOWN, UI_KEY_UP,
    UI_KEY_LEFT, UI_KEY_DOWN, UI_KEY_DOWN, UI_KEY_UP};
  const struct rows_model model = rows_with(2, 4, 6);
  rows_open(&model);
  rows_press(UI_KEY_DOWN, 1, 300);
  rows_press(UI_KEY_LEFT, 2, 300);
  rows_press(UI_KEY_DOWN, 1, 300);
  rows_press(UI_KEY_RIGHT, 4, 300);
  expect_row_card("snake", "before the trips");
  capture(display, directory, "kids-r6-before-leaving");
  for (size_t i = 0; i < sizeof trips / sizeof trips[0]; i++) {
    const struct rows_places before = rows_places();
    trips[i]();
    expect_same_places(&before, names[i]);
    rows_press(between[i], 1, 300);
  }
  capture(display, directory, "kids-r7-after-the-trips");
}

static void check_rows_still_in_step(lv_display_t *display, const char *directory) {
  const struct rows_model model = rows_with(2, 4, 6);
  rows_open(&model);
  const unsigned at_first = ui_kids_shelves_version();
  rows_press(UI_KEY_DOWN, 2, 300);
  rows_press(UI_KEY_LEFT, 1, 300);
  expect(ui_kids_shelves_version() != at_first,
    "kids rows: a move asks for a new picture of the page beside the menu");
  const struct rows_places before = rows_places();
  kids_host_leave();
  ui_show_kids_row();
  settle(display);
  capture(display, directory, "kids-r8-page-beside-the-menu");
  kids_host_open();
  expect_same_places(&before, "after the page beside the menu");
  capture(display, directory, "kids-r9-opened-from-the-menu");
}

static void check_rows_change(void) {
  struct rows_model model = rows_with(2, 4, 6);
  rows_open(&model);
  rows_press(UI_KEY_DOWN, 2, 300);
  rows_press(UI_KEY_RIGHT, 4, 300);
  expect_row_card("snake", "before a change");
  const int place = ui_kids_shelves_card_x(UI_KIDS_SHELF_GAMES, 4);
  model.on[UI_KIDS_SHELF_GAMES][1] = 0;
  rows_save(&model);
  expect_row_card("snake", "a card before the focus goes");
  expect(ui_kids_shelves_card_x(UI_KIDS_SHELF_GAMES, 3) == place,
    "kids rows: the card with the focus keeps its place when another card goes");
  model.on[UI_KIDS_SHELF_GAMES][4] = 0;
  rows_save(&model);
  expect_row_card("tennis", "the card with the focus goes");
  expect(ui_kids_shelves_card_x(UI_KIDS_SHELF_GAMES, 3) == place,
    "kids rows: the next card takes the place of a card that goes");
  model.on[UI_KIDS_SHELF_GAMES][5] = 0;
  rows_save(&model);
  expect_row_card("bricks", "the last card goes with the focus on it");
  model.on[UI_KIDS_SHELF_GAMES][1] = 1;
  model.on[UI_KIDS_SHELF_GAMES][4] = 1;
  rows_save_in_standby(&model);
  expect_row_card("bricks", "cards come in in standby");
  for (int i = 1; i < ROWS_GAMES; i++) model.on[UI_KIDS_SHELF_GAMES][i] = i == 3;
  rows_save(&model);
  expect_row_card("bricks", "the row goes from 5 cards to 2");
  model.on[UI_KIDS_SHELF_GAMES][0] = 0;
  rows_save(&model);
  expect_row_card("bricks", "the row goes to 1 card");
  model.on[UI_KIDS_SHELF_GAMES][3] = 0;
  rows_save(&model);
  expect_row_card("Play School", "the row goes: the focus takes the row above");
  for (int i = 0; i < ROWS_GAMES; i++) model.on[UI_KIDS_SHELF_GAMES][i] = 1;
  rows_save(&model);
  expect_row_card("Play School", "the row comes back");
}

static void check_rows_order(void) {
  static const char *const turned[] = {"tennis", "snake", "bricks", "runner", "racer", "golf"};
  const struct rows_model model = rows_with(2, 4, 6);
  rows_open(&model);
  rows_press(UI_KEY_DOWN, 2, 300);
  rows_press(UI_KEY_RIGHT, 1, 300);
  expect_row_card("racer", "before a new order");
  const int place = ui_kids_shelves_card_x(UI_KIDS_SHELF_GAMES, 1);
  struct ui_kids_rules chosen;
  kids_menu_copy(&chosen);
  chosen.game_count = 0;
  for (int i = 0; i < ROWS_GAMES; i++) ui_kids_choose_game(&chosen, turned[i], 1);
  kids_host_save(&chosen);
  rows_forget_frames();
  settle(rows_frames.display);
  expect_row_card("racer", "a new order");
  expect(ui_kids_shelves_card_x(UI_KIDS_SHELF_GAMES, 4) == place,
    "kids rows: the card with the focus keeps its place in a new order");
  rows_press(UI_KEY_RIGHT, 1, 300);
  expect_row_card("golf", "Right in the new order");
  rows_press(UI_KEY_RIGHT, 1, 300);
  expect_row_card("tennis", "Right on the last card of the new order");
}

static void check_rows_padlock_and_lock(void) {
  struct rows_model model = rows_with(2, 4, 6);
  rows_open(&model);
  rows_press(UI_KEY_DOWN, 1, 300);
  rows_press(UI_KEY_LEFT, 1, 300);
  const struct rows_places before = rows_places();
  struct ui_kids_rules chosen;
  kids_menu_copy(&chosen);
  chosen.locked = !chosen.locked;
  kids_host_save(&chosen);
  expect_same_places(&before, "the lock changes");
  chosen.locked = !chosen.locked;
  kids_host_save(&chosen);
  expect_same_places(&before, "the lock changes back");
  rows_press(UI_KEY_UP, 1, 300);
  expect_row_card("a3", "up to the channels");
  kids_channels[3].now_rating = UI_RATING_PG;
  kids_host_channels();
  kids_host_step();
  settle(rows_frames.display);
  expect_row_card("a3", "a padlock comes while the card has the focus");
  rows_standby();
  settle(rows_frames.display);
  expect_row_card("a1", "a padlock came: after standby the focus is on a card that plays");
  const int shows_place = before.x[UI_KIDS_SHELF_RECORDINGS][3];
  expect(ui_kids_shelves_card_x(UI_KIDS_SHELF_RECORDINGS, 3) == shows_place,
    "kids rows: a padlock in one row leaves the other rows in their places");
  rows_press(UI_KEY_DOWN, 2, 300);
  rows_press(UI_KEY_LEFT, 1, 300);
  rows_press(UI_KEY_UP, 2, 300);
  kids_press_to(UI_KEY_RIGHT, "a1");
  expect_row_card("a1", "back on the channel that plays");
  const struct rows_places turned = rows_places();
  kids_channels[1].now_rating = UI_RATING_PG;
  kids_host_channels();
  kids_host_step();
  rows_standby();
  settle(rows_frames.display);
  const struct rows_places after = rows_places();
  expect(ui_kids_shelves_count(UI_KIDS_SHELF_TV) == 2 && strncmp(after.focused, "a", 1) &&
    !memcmp(turned.x, after.x, sizeof after.x),
    "kids rows: with no channel that plays, the focus takes the next row and no row moves");
  kids_channels[1].now_rating = UI_RATING_G;
  kids_channels[3].now_rating = UI_RATING_G;
  kids_host_channels();
  kids_host_step();
}

static lv_area_t rows_ring_box(const uint32_t *picture) {
  lv_area_t box = {WIDTH, HEIGHT, -1, -1};
  for (int i = 0; i < WIDTH * HEIGHT; i++) {
    if ((picture[i] & 0xffffff) != COLOUR_PRIMARY) continue;
    box.x1 = LV_MIN(box.x1, i % WIDTH);
    box.y1 = LV_MIN(box.y1, i / WIDTH);
    box.x2 = LV_MAX(box.x2, i % WIDTH);
    box.y2 = LV_MAX(box.y2, i / WIDTH);
  }
  return box;
}

static void expect_intro_ends_in_place(const struct rows_places *before, const char *intro) {
  lv_display_t *display = rows_frames.display;
  char message[200];
  uint32_t *last = copy_of_screen();
  const int longest = KIDS_INTRO_LONGEST_MS / KIDS_INTRO_FRAME_MS;
  int frames = 0;
  for (; ui_kids_intro_showing() && frames < longest; frames++) {
    memcpy(last, box_layer, SCREEN_BYTES);
    kids_intro_frame(display);
  }
  lv_refr_now(display);
  const lv_area_t drawn = rows_ring_box(last);
  const lv_area_t menu = rows_ring_box((const uint32_t *)box_layer);
  const int ring = drawn.x2 < 0 || memcmp(&drawn, &menu, sizeof menu);
  const int changed = changed_pixels(last, 40);
  printf("KIDS ROWS INTRO %s: ring %d,%d to %d,%d, menu ring %d,%d to %d,%d, %d px change, %dx%d\n",
    intro, (int)drawn.x1, (int)drawn.y1, (int)drawn.x2, (int)drawn.y2, (int)menu.x1, (int)menu.y1,
    (int)menu.x2, (int)menu.y2, changed, WIDTH, HEIGHT);
  snprintf(message, sizeof message, "kids rows: %s: the ring of the animation ends on the pixels "
    "of the ring of the menu", intro);
  expect(frames > 20 && !ring, message);
  snprintf(message, sizeof message, "kids rows: %s: the menu takes its place with no jump", intro);
  expect(changed < 700, message);
  free(last);
  close_kids_intro();
  expect_same_places(before, intro);
}

static void check_rows_after_intro(void) {
  const struct rows_model model = rows_with(2, 4, 6);
  rows_open(&model);
  rows_press(UI_KEY_DOWN, 1, 300);
  rows_press(UI_KEY_LEFT, 1, 300);
  rows_press(UI_KEY_DOWN, 1, 300);
  rows_press(UI_KEY_RIGHT, 5, 300);
  expect_row_card("tennis", "before the intros");
  const struct rows_places before = rows_places();
  for (int animation = 0; animation < ui_kids_intro_count(); animation++) {
    open_kids_with_intro(animation);
    expect(ui_kids_intro_showing(), "kids rows: the intro plays");
    expect_intro_ends_in_place(&before, ui_kids_intro_name(animation));
  }
  open_kids_with_intro(0);
  ui_kids_set_standby(1);
  kids_host_step();
  ui_kids_set_standby(0);
  kids_host_step();
  expect(ui_kids_intro_showing(), "kids rows: the short intro plays after standby");
  expect_intro_ends_in_place(&before, "the short intro after standby");
  ui_set_kids_intro(0, 1);
  open_kids_with_intro(0);
  expect(!ui_kids_intro_showing(), "kids rows: no intro plays when it is off");
  close_kids_intro();
  expect_same_places(&before, "with the intro off");
  rows_standby();
  expect_same_places(&before, "with the intro off, after standby");
  ui_set_kids_intro(1, 1);
}

static void check_rows_intro_with_padlocks(void) {
  const struct rows_model only_channels = rows_with(2, 0, 0);
  rows_open(&only_channels);
  rows_press(UI_KEY_RIGHT, 1, 300);
  expect_row_card("a1", "before the padlocks");
  kids_channels[1].now_rating = UI_RATING_PG;
  kids_channels[3].now_rating = UI_RATING_PG;
  kids_host_channels();
  kids_host_step();
  settle(rows_frames.display);
  const struct rows_places before = rows_places();
  open_kids_with_intro(0);
  expect(ui_kids_intro_showing(), "kids rows: the intro plays when each card has a padlock");
  expect_intro_ends_in_place(&before, "each card has a padlock");
  kids_channels[1].now_rating = UI_RATING_G;
  kids_channels[3].now_rating = UI_RATING_G;
  kids_host_channels();
  kids_host_step();
}

static void check_rows_page_in_a_turn(void) {
  const struct rows_model model = rows_with(2, 4, 6);
  rows_open(&model);
  rows_press(UI_KEY_DOWN, 2, 300);
  rows_press(UI_KEY_RIGHT, 2, 300);
  rows_send(UI_KEY_RIGHT, 0);
  rows_run(60);
  kids_host_leave();
  ui_show_kids_row();
  run_for(100);
  const int from_place = ui_kids_shelves_card_x(UI_KIDS_SHELF_GAMES, 3) - ROWS_FIRST_X;
  expect(ui_kids_still_held(), "kids rows: the page beside the menu has its picture");
  expect(from_place % ROWS_CARD_PITCH == 0,
    "kids rows: the picture of the page shows each row at the end of its turn");
  kids_host_open();
}

static void check_rows_pictures(void) {
  static const char *const more[] = {"Bing", "Bananas", "Wiggles", "Kangaroo Beach", "Ginger"};
  static const char *const channels[] = {"a0", "a2", "a4", "a5"};
  const int recordings = kids_recording_total;
  const struct ui_channel first = kids_channels[0];
  const struct ui_channel hd = kids_channels[2];
  const struct ui_channel entertains = kids_channels[4];
  const struct ui_channel news = kids_channels[5];
  struct ui_kids_rules chosen;
  for (int i = 0; i < 5; i++) add_kids_recording(more[i], 1, UI_RATING_G);
  ui_set_recordings(kids_recordings, kids_recording_total);
  snprintf(kids_channels[2].now, sizeof kids_channels[2].now, "Now: Gardening Australia");
  kids_channels[0].now_rating = UI_RATING_G;
  kids_channels[2].now_rating = UI_RATING_G;
  kids_channels[4].now_rating = UI_RATING_G;
  kids_channels[5].now_rating = UI_RATING_G;
  kids_channels[5].blocked = 0;
  kids_host_channels();
  const struct rows_model model = rows_with(2, 4, 6);
  rows_open(&model);
  kids_menu_copy(&chosen);
  for (int i = 0; i < 4; i++) ui_kids_choose_channel(&chosen, channels[i], 1);
  for (int i = 0; i < 5; i++) ui_kids_choose_series(&chosen, more[i], 1);
  kids_host_save(&chosen);
  kids_host_channels();
  kids_host_step();
  rows_forget_frames();
  settle(rows_frames.display);
  expect(ui_kids_shelves_count(UI_KIDS_SHELF_TV) == 6 &&
    ui_kids_shelves_count(UI_KIDS_SHELF_RECORDINGS) == 9,
    "kids rows: three rows want a picture for each of the 18 places");
  rows_press(UI_KEY_DOWN, 1, 400);
  rows_press(UI_KEY_RIGHT, 5, 400);
  int most = 0;
  for (int i = 0; i < 6; i++) {
    const int asked = kids_pictures_asked;
    rows_press(UI_KEY_LEFT, 1, 400);
    if (kids_pictures_asked - asked > most) most = kids_pictures_asked - asked;
  }
  if (most > 1) printf("KIDS ROWS PICTURES %d loads after one press\n", most);
  expect(most <= 1, "kids rows: one press loads one picture at most");
  kids_recording_total = recordings;
  ui_set_recordings(kids_recordings, kids_recording_total);
  kids_channels[0] = first;
  kids_channels[2] = hd;
  kids_channels[4] = entertains;
  kids_channels[5] = news;
  kids_host_channels();
}

static int rows_count(const struct rows_model *model, int shelf) {
  int count = 0;
  for (int i = 0; i < rows_sizes[shelf]; i++) count += model->on[shelf][i];
  return count;
}

static const char *rows_card(const struct rows_model *model, int shelf, int column) {
  for (int i = 0; i < rows_sizes[shelf]; i++) {
    if (model->on[shelf][i] && !column--) return rows_names[shelf][i];
  }
  return "";
}

static int rows_column(const struct rows_model *model, int shelf, const char *card) {
  for (int column = 0; column < rows_count(model, shelf); column++) {
    if (!strcmp(rows_card(model, shelf, column), card)) return column;
  }
  return -1;
}

static int rows_turns(const struct rows_model *model, int shelf) {
  return rows_count(model, shelf) > ROWS_WHOLE_PLACES;
}

static int rows_place(const struct rows_model *model, int shelf) {
  const int count = rows_count(model, shelf);
  if (!count) return 0;
  return rows_turns(model, shelf) ? rows_wrapped(model->column[shelf] - model->first[shelf], count)
    : model->column[shelf];
}

static void rows_model_side(struct rows_model *model, int step, int held) {
  const int shelf = model->shelf;
  const int count = rows_count(model, shelf);
  const int next = model->column[shelf] + step;
  const int past_end = next < 0 || next >= count;
  if (past_end && (held || count < 2)) return;
  const int place = rows_place(model, shelf) + step;
  if (rows_turns(model, shelf) && (place < 0 || place >= ROWS_WHOLE_PLACES)) {
    model->first[shelf] = rows_wrapped(model->first[shelf] + step, count);
  }
  model->column[shelf] = rows_wrapped(next, count);
}

static void rows_model_row(struct rows_model *model, int step) {
  int next = model->shelf + step;
  while (next >= 0 && next < UI_KIDS_SHELVES && !rows_count(model, next)) next += step;
  if (next < 0 || next >= UI_KIDS_SHELVES) return;
  const int place = rows_place(model, model->shelf);
  const int count = rows_count(model, next);
  model->shelf = next;
  model->column[next] = rows_turns(model, next) ? rows_wrapped(model->first[next] + place, count)
    : place < count ? place : count - 1;
}

static void rows_model_switch(struct rows_model *model, int shelf, int index) {
  char focused[UI_GAME_PATH_TEXT];
  const int place = rows_place(model, shelf);
  snprintf(focused, sizeof focused, "%s", rows_card(model, shelf, model->column[shelf]));
  model->on[shelf][index] = !model->on[shelf][index];
  const int count = rows_count(model, shelf);
  const int found = rows_column(model, shelf, focused);
  if (found >= 0) model->column[shelf] = found;
  if (model->column[shelf] >= count) model->column[shelf] = count ? count - 1 : 0;
  model->first[shelf] = rows_turns(model, shelf)
    ? rows_wrapped(model->column[shelf] - place, count) : 0;
  for (int away = 1; away < UI_KIDS_SHELVES && !rows_count(model, model->shelf); away++) {
    if (model->shelf - away >= 0 && rows_count(model, model->shelf - away)) model->shelf -= away;
    else if (model->shelf + away < UI_KIDS_SHELVES && rows_count(model, model->shelf + away)) {
      model->shelf += away;
    }
  }
}

static int rows_match(const struct rows_model *model) {
  const int shelf = model->shelf;
  const int count = rows_count(model, shelf);
  const int wanted = ROWS_FIRST_X + rows_place(model, shelf) * ROWS_CARD_PITCH;
  if (strcmp(ui_kids_shelves_focused(), rows_card(model, shelf, model->column[shelf]))) return 0;
  for (int copy = model->column[shelf]; copy < ui_kids_shelves_cards_drawn(shelf); copy += count) {
    if (ui_kids_shelves_card_x((enum ui_kids_shelf)shelf, copy) == wanted) return 1;
  }
  return 0;
}

static unsigned rows_random(unsigned *seed) {
  *seed = *seed * 1664525u + 1013904223u;
  return *seed >> 8;
}

static void rows_walk_step(struct rows_model *model, unsigned *seed) {
  const unsigned action = rows_random(seed) % 20;
  const int shelf = 1 + (int)(rows_random(seed) % 2);
  const int index = (int)(rows_random(seed) % (unsigned)rows_sizes[shelf]);
  if (action < 5) rows_model_side(model, 1, action == 0);
  if (action < 5) rows_send(UI_KEY_RIGHT, action == 0);
  if (action >= 5 && action < 10) rows_model_side(model, -1, action == 5);
  if (action >= 5 && action < 10) rows_send(UI_KEY_LEFT, action == 5);
  if (action == 10 || action == 11) rows_model_row(model, 1);
  if (action == 10 || action == 11) rows_send(UI_KEY_DOWN, 0);
  if (action == 12 || action == 13) rows_model_row(model, -1);
  if (action == 12 || action == 13) rows_send(UI_KEY_UP, 0);
  if (action == 14) rows_leave_and_open();
  if (action == 15) rows_standby();
  if (action == 16) rows_model_switch(model, 0, 1);
  if (action >= 17) rows_model_switch(model, shelf, index);
  if (action >= 16) rows_save(model);
  rows_run(action % 3 ? 300 : 60);
}

static void check_rows_walk(unsigned seed) {
  struct rows_model model = rows_with(2, 4, 6);
  char message[120];
  rows_open(&model);
  snprintf(message, sizeof message, "kids rows: a walk with seed %u keeps to the rule", seed);
  for (int step = 0; step < ROWS_WALK_STEPS; step++) {
    rows_walk_step(&model, &seed);
    rows_run(300);
    if (rows_match(&model)) continue;
    printf("KIDS ROWS WALK step %d row %d card %s, the menu has %s\n", step, model.shelf,
      rows_card(&model, model.shelf, model.column[model.shelf]), ui_kids_shelves_focused());
    expect(0, message);
    return;
  }
}

static void check_kids_rows(lv_display_t *display, const char *directory) {
  static const unsigned seeds[] = {1, 20261224, 77003};
  const char *asked = getenv("FREETVBOX_KIDS_ROWS_SEED");
  rows_frames = (struct rows_frames){.display = display};
  check_rows_that_fit(display, directory);
  check_rows_that_turn(display, directory);
  check_rows_remember(display, directory);
  check_rows_still_in_step(display, directory);
  check_rows_change();
  check_rows_order();
  check_rows_padlock_and_lock();
  check_rows_after_intro();
  check_rows_intro_with_padlocks();
  check_rows_page_in_a_turn();
  check_rows_pictures();
  for (size_t i = 0; i < sizeof seeds / sizeof seeds[0]; i++) check_rows_walk(seeds[i]);
  if (asked) check_rows_walk((unsigned)strtoul(asked, NULL, 10));
  struct ui_kids_rules chosen;
  choose_for_kids(&chosen);
  kids_host_save(&chosen);
  kids_host_open();
}
