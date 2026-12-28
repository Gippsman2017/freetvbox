#include "jpeg_decode.h"
#include "kids_cards.h"
#include "kids_menu.h"
#include "settings_lock.h"
#include "ui_kids.h"
#include "ui_kids_art.h"
#include "ui_kids_head.h"
#include "ui_kids_intro.h"
#include "ui_kids_screens.h"
#include "ui_kids_settings.h"
#include "ui_kids_shelves.h"
#include "ui_kids_still.h"
#include "ui_clash_internal.h"

#define RAIL_NAMES 7
#define HINT_NAMES 8

static void kids_host_step(void);
static void kids_host_channels(void);

static lv_obj_t *shown_label(lv_obj_t *object, const char *text) {
  if (lv_obj_has_flag(object, LV_OBJ_FLAG_HIDDEN)) return NULL;
  const int is_label = lv_obj_check_type(object, &lv_label_class);
  if (is_label && !strcmp(lv_label_get_text(object), text)) return object;
  const uint32_t count = lv_obj_get_child_count(object);
  for (uint32_t i = 0; i < count; i++) {
    lv_obj_t *found = shown_label(lv_obj_get_child(object, (int32_t)i), text);
    if (found) return found;
  }
  return NULL;
}

static int rail_bottom(void) {
  static const char *const names[RAIL_NAMES] = {
    "Live TV", "Guide", "Recordings", "Radio", "Games", "Kids", "Settings",
  };
  int bottom = 0;
  for (int i = 0; i < RAIL_NAMES; i++) {
    lv_obj_t *item = rail_item_named(lv_screen_active(), names[i]);
    if (!item || lv_obj_has_flag(item, LV_OBJ_FLAG_HIDDEN)) continue;
    lv_area_t area;
    lv_obj_get_coords(item, &area);
    if (area.y1 <= bottom) return HEIGHT;
    bottom = area.y2;
  }
  return bottom;
}

static int hints_top(int *shown) {
  static const char *const names[HINT_NAMES] = {"Stop TV", "Stop radio", "Picture in picture",
    "Favourites", "Choose favourites", "All channels", "All stations", "Help"};
  int top = HEIGHT;
  *shown = 0;
  for (int i = 0; i < HINT_NAMES; i++) {
    lv_obj_t *label = shown_label(lv_screen_active(), names[i]);
    if (!label) continue;
    lv_area_t area;
    lv_obj_get_coords(lv_obj_get_parent(label), &area);
    if (area.x1 > ui_px(310) || area.y1 < HEIGHT / 2) continue;
    (*shown)++;
    if (area.y1 < top) top = area.y1;
  }
  return top;
}

static void expect_rail_clear(int rows_shown, const char *state) {
  int hints = 0;
  lv_obj_update_layout(lv_screen_active());
  const int bottom = rail_bottom();
  const int top = hints_top(&hints);
  const int gap = top - bottom - 1;
  if (rows_shown == RAIL_NAMES || gap < ui_px(20)) {
    printf("KIDS MENU GAP %d px, %d rows, %d hints, %s, %dx%d\n", gap, rows_shown, hints, state,
      WIDTH, HEIGHT);
  }
  expect(hints > 0 && gap >= ui_px(20), "menu: no row overlaps a hint");
}

static void check_rail_combination(int radio, int games, int kids) {
  const int rows_shown = 4 + radio + games + kids;
  ui_stop_live();
  ui_show_home();
  ui_set_radio_menu(radio);
  ui_set_games_menu(games);
  ui_set_kids_row(kids);
  ui_handle_key(UI_KEY_MENU);
  for (int row = 0; row < rows_shown; row++) {
    expect_rail_clear(rows_shown, "nothing playing");
    press(UI_KEY_DOWN, 1);
  }
  static const int watched[] = {2, 26};
  for (int i = 0; i < (radio ? 2 : 1); i++) {
    tune_number(watched[i]);
    run_for(100);
    ui_set_pip_list_offer("Picture in picture");
    ui_handle_key(UI_KEY_MENU);
    for (int row = 0; row < rows_shown; row++) {
      expect_rail_clear(rows_shown, i ? "radio behind" : "TV behind");
      press(UI_KEY_DOWN, 1);
    }
    ui_handle_key(UI_KEY_MENU);
    press(UI_KEY_RIGHT, 1);
    press(UI_KEY_DOWN, 2);
    expect_rail_clear(rows_shown, i ? "radio behind, list" : "TV behind, list");
  }
  ui_set_pip_list_offer(NULL);
}

static void check_fullest_menu(lv_display_t *display, const char *directory) {
  ui_stop_live();
  struct ui_channel channels[RADIO_SAMPLES];
  memcpy(channels, radio_samples, sizeof channels);
  for (int favourite = 0; favourite < 2; favourite++) {
    channels[0].favourite = favourite;
    ui_set_channels(channels, RADIO_SAMPLES);
    load_radio_guide();
    for (int i = 0; i < 8; i++) check_rail_combination(i & 1, i >> 1 & 1, i >> 2);
  }
  ui_stop_live();
  ui_show_home();
  tune_number(2);
  run_for(8000);
  ui_set_pip_list_offer("Picture in picture");
  ui_handle_key(UI_KEY_MENU);
  press(UI_KEY_RIGHT, 1);
  press(UI_KEY_DOWN, 2);
  settle(display);
  int hints = 0;
  hints_top(&hints);
  expect(hints == 4, "menu: the fullest menu shows four hints");
  capture(display, directory, "kids-menu-1-fullest");
  ui_set_pip_list_offer(NULL);
  ui_stop_live();
  ui_set_kids_row(0);
  ui_set_games_menu(0);
  load_samples();
}

#define KIDS_PIN "2468"
#define KIDS_LOGOS 2
#define SEVEN_PM (SAMPLE_NOW - 32 * 60)

static struct ui_channel kids_channels[] = {
  {.number = 2, .name = "ABC TV", .now = "Now: ABC News at Seven", .uuid = "a0", .now_start = SAMPLE_NOW - 3600,
    .now_stop = SAMPLE_NOW + 3600},
  {.number = 13, .name = "Nickelodeon", .now = "Now: PAW Patrol", .uuid = "a1", .now_start = SAMPLE_NOW - 3600,
    .now_stop = SAMPLE_NOW + 3600,
    .now_rating = UI_RATING_G},
  {.number = 20, .name = "ABC TV HD", .now = "Now: ABC News at Seven", .uuid = "a2", .now_start = SAMPLE_NOW - 3600,
    .now_stop = SAMPLE_NOW + 3600},
  {.number = 22, .name = "ABC Kids/ABC Family", .now = "Now: Bluey", .uuid = "a3", .now_start = SAMPLE_NOW - 3600,
    .now_stop = SAMPLE_NOW + 3600,
    .now_rating = UI_RATING_G},
  {.number = 23, .name = "ABC Entertains", .now = "Now: Hard Quiz", .uuid = "a4", .now_start = SAMPLE_NOW - 3600,
    .now_stop = SAMPLE_NOW + 3600,
    .now_rating = UI_RATING_PG},
  {.number = 24, .name = "ABC NEWS", .now = "Now: ABC News", .uuid = "a5", .now_start = SAMPLE_NOW - 3600,
    .now_stop = SAMPLE_NOW + 3600, .blocked = 1},
  {.number = 800, .name = "ABC Kids Online", .uuid = STREAM_UUID(80)},
  {.number = 900, .name = "Harbour FM", .uuid = STREAM_UUID(90), .radio = 1},
};
#define KIDS_CHANNELS ((int)(sizeof kids_channels / sizeof kids_channels[0]))
static struct ui_recording kids_recordings[24];
static int kids_recording_total;
static struct ui_kids_moment kids_moment;
static struct ui_kids_state kids_state;
static int kids_started_recording;
static int kids_intro_live;
static int kids_intro_next;
static struct {
  int opens_after_ms;
  int lead_ms;
  int refuses;
  int breaks;
  int64_t asked_at;
  int64_t heard_at;
  int prepared;
  int started;
  int stopped;
  int sounding;
  char name[64];
} kids_music;
static int kids_intro_saves;
static uint32_t kids_logo_pixels[KIDS_LOGOS][64 * 36 + 88 * 44 + 80 * 24];

static void add_kids_recording(const char *title, int episodes, int rating) {
  for (int i = 0; i < episodes; i++) {
    struct ui_recording *recording = &kids_recordings[kids_recording_total];
    memset(recording, 0, sizeof *recording);
    snprintf(recording->title, sizeof recording->title, "%s", title);
    snprintf(recording->uuid, sizeof recording->uuid, "kids-%d", kids_recording_total++);
    snprintf(recording->channel_uuid, sizeof recording->channel_uuid, "a3");
    recording->start_time = SAMPLE_NOW - 86400 * (episodes - i);
    recording->duration_seconds = 1500;
    recording->size_bytes = 1000000;
    recording->rating = rating;
  }
}

static int kids_host_leave(void) {
  const int failed = kids_menu_leave();
  kids_host_step();
  return failed;
}

static int kids_host_open(void) {
  const int failed = kids_menu_open();
  kids_host_step();
  return failed;
}

static void kids_host_peek(struct ui_kids_state *state) {
  kids_menu_peek(&kids_moment, state);
}

static int kids_host_add_time(int minutes) {
  const int refused = kids_menu_add_time(&kids_moment, minutes);
  kids_host_step();
  return refused;
}

static int kids_host_needs_pin(void) {
  static struct ui_kids_rules chosen;
  kids_menu_copy(&chosen);
  return ui_kids_leave_needs_pin(&chosen, &(struct ui_pin_hours){0}, UI_MINUTE_UNKNOWN);
}

static int kids_host_set_pin(const char *pin) {
  const int failed = settings_lock_set(pin);
  return failed ? failed : host_lock_set(pin);
}

static void kids_host_pin(const char *pin) {
  expect(!(pin ? kids_host_set_pin(pin) : settings_lock_clear()), "kids: the PIN is changed");
  ui_set_settings_lock(pin != NULL);
}

static void kids_host_find(void) {
  if (kids_menu_find(kids_channels, KIDS_CHANNELS, kids_recordings, kids_recording_total)) {
    ui_kids_rules_changed();
  }
}

static int kids_host_save(const struct ui_kids_rules *wanted) {
  const int failed = kids_menu_replace(wanted);
  kids_host_step();
  ui_kids_rules_changed();
  return failed;
}

static void kids_host_step(void) {
  const enum ui_kids_phase before = kids_state.phase;
  kids_menu_step(1, &kids_moment, &kids_state);
  const int controls = ui_kids_controls(kids_state.phase);
  if (kids_state.phase != before) {
    ui_parental_leave_to_kids(controls);
    if (controls && (before == UI_KIDS_FULL_MENU || kids_state.phase != UI_KIDS_OPEN)) {
      ui_kids_stop();
    }
    if (!controls) ui_kids_hide();
    kids_host_channels();
  }
  if (controls) ui_kids_show(&kids_state);
  if (!kids_intro_live) ui_kids_intro_end();
}

static int kids_music_prepare(const char *animation) {
  expect(!kids_music.sounding, "kids music: the last one stopped before the next one");
  kids_music.prepared++;
  kids_music.asked_at = fake_ms;
  kids_music.heard_at = 0;
  snprintf(kids_music.name, sizeof kids_music.name, "%s", animation);
  kids_music.sounding = !kids_music.refuses;
  return !kids_music.refuses;
}

static void kids_music_start(void) {
  if (kids_music.heard_at) return;
  kids_music.started++;
  kids_music.heard_at = fake_ms + kids_music.lead_ms;
}

static enum ui_kids_sound kids_music_state(int *starts_in_ms) {
  *starts_in_ms = 0;
  if (!kids_music.sounding || kids_music.breaks) return UI_KIDS_SOUND_NONE;
  if (kids_music.heard_at) {
    *starts_in_ms = (int)(kids_music.heard_at - fake_ms);
    return UI_KIDS_SOUND_PLAYS;
  }
  const int64_t waited = fake_ms - kids_music.asked_at;
  return waited < kids_music.opens_after_ms ? UI_KIDS_SOUND_OPENS : UI_KIDS_SOUND_READY;
}

static void kids_music_stop(void) {
  kids_music.stopped++;
  kids_music.sounding = 0;
}

static void kids_host_save_intro(int plays, int music) {
  kids_intro_saves++;
  expect(plays == ui_kids_intro_plays() && music == ui_kids_intro_music(),
    "kids settings: the intro is saved as the page shows it");
}

static const struct ui_kids_intro_sound kids_host_music = {kids_music_prepare, kids_music_start,
  kids_music_state, kids_music_stop};

static int kids_host_intro(void) {
  return kids_intro_next;
}

static void kids_host_channels(void) {
  struct ui_channel channels[KIDS_CHANNELS];
  memcpy(channels, kids_channels, sizeof channels);
  struct ui_kids_rules chosen;
  kids_menu_copy(&chosen);
  const struct ui_parental parental = {.pin_set = 1};
  for (int i = 0; ui_kids_controls(kids_state.phase) && i < KIDS_CHANNELS; i++) {
    const struct ui_watch_subject subject = {channels[i].blocked,
      ui_rating_checked(channels[i].now_rating), channels[i].radio};
    channels[i].hidden = kids_state.phase != UI_KIDS_OPEN ||
      ui_kids_live_refusal(&chosen, &parental, channels[i].uuid, subject,
        channels[i].now_start > 0) != UI_KIDS_ALLOWED;
  }
  ui_set_channels(channels, KIDS_CHANNELS);
}

static void kids_host_play(enum ui_media media, int index) {
  if (media == UI_MEDIA_RECORDING) kids_started_recording = index;
  else played_index = index;
}

static void kids_host_record_action(enum ui_recording_action action, int index) {
  if (action == UI_RECORDING_PLAY || action == UI_RECORDING_CONTINUE) {
    kids_started_recording = index;
  }
}

static int kids_host_game_allowed(const char *game) {
  if (!ui_kids_controls(kids_state.phase)) return 1;
  struct ui_kids_rules chosen;
  kids_menu_copy(&chosen);
  return kids_state.phase == UI_KIDS_OPEN && !ui_kids_game_refusal(&chosen, game);
}

static int kids_pictures_asked;

static int kids_host_picture(const struct ui_kids_picture_request *request) {
  kids_pictures_asked++;
  if (request->game >= 0) return kids_card_load(request);
  const char *folder = getenv("FREETVBOX_KIDS_SAMPLES");
  if (!folder) return 1;
  char path[512];
  snprintf(path, sizeof path, "%s/%s.jpg", folder, request->title);
  FILE *file = fopen(path, "rb");
  if (!file) return 1;
  static unsigned char bytes[4 * 1024 * 1024];
  const size_t size = fread(bytes, 1, sizeof bytes, file);
  fclose(file);
  struct picture source = {0};
  const int failed = jpeg_decode(bytes, size, &source.pixels, &source.width, &source.height);
  if (!failed) picture_cover(&source, request->pixels, request->width, request->height);
  picture_free(&source);
  return failed;
}

static void load_kids_logos(void) {
  const char *folder = getenv("FREETVBOX_KIDS_SAMPLES");
  if (!folder || ui_px(100) != 100) return;
  static const int numbers[KIDS_LOGOS] = {22, 13};
  static struct ui_channel_logo logos[KIDS_LOGOS];
  int count = 0;
  for (int i = 0; i < KIDS_LOGOS; i++) {
    char path[512];
    snprintf(path, sizeof path, "%s/logo-%d.png", folder, numbers[i]);
    unsigned char *rgba = NULL;
    unsigned width = 0;
    unsigned height = 0;
    if (lodepng_decode32_file(&rgba, &width, &height, path)) continue;
    struct picture source = {0};
    picture_from_rgba(rgba, (int)width, (int)height, &source);
    free(rgba);
    uint32_t *guide = kids_logo_pixels[i];
    uint32_t *row = guide + 64 * 36;
    uint32_t *sheet = row + 88 * 44;
    picture_contain(&source, guide, 64, 36);
    picture_contain(&source, row, 88, 44);
    picture_contain(&source, sheet, 80, 24);
    picture_free(&source);
    logos[count++] = (struct ui_channel_logo){numbers[i], guide, row, sheet};
  }
  ui_set_online_info(1, 1);
  ui_set_channel_logos(logos, count);
}

static void kids_press(enum ui_key key, int times) {
  for (int i = 0; i < times; i++) {
    fake_ms += 10;
    if (!ui_kids_take_key(key, fake_ms, 0)) ui_handle_key(key);
  }
}

static void kids_press_to(enum ui_key key, const char *card) {
  for (int i = 0; i < 4 && strcmp(ui_kids_shelves_focused(), card); i++) kids_press(key, 1);
}

static void kids_type_pin(const char *pin) {
  for (; *pin; pin++) kids_press((enum ui_key)(UI_KEY_DIGIT_0 + *pin - '0'), 1);
  finish_pin_check();
}

static void kids_clock(int64_t clock, int known) {
  kids_moment.monotonic += 60;
  kids_moment.clock = clock;
  kids_moment.clock_known = known;
  kids_host_step();
}

static void choose_for_kids(struct ui_kids_rules *chosen) {
  ui_kids_start_choices(chosen, NULL, 0, NULL);
  chosen->opens = UI_KIDS_AT_POWER_ON;
  chosen->locked = 1;
  chosen->buttons = UI_KIDS_MENU_THREE_TIMES;
  chosen->bedtime.on = 1;
  chosen->game_count = 0;
  ui_kids_choose_channel(chosen, "a3", 1);
  ui_kids_choose_channel(chosen, "a1", 1);
  expect(ui_kids_choose_channel(chosen, STREAM_UUID(80), 1) &&
    ui_kids_choose_channel(chosen, STREAM_UUID(90), 1), "kids: no stream can be chosen");
  static const char *const series[] = {"Play School", "Peppa Pig", "Octonauts",
    "Gymnastics Finals"};
  for (int i = 0; i < 4; i++) ui_kids_choose_series(chosen, series[i], 1);
  static const char *const games[] = {"golf", "racer", "runner", "bricks"};
  for (int i = 0; i < 4; i++) ui_kids_choose_game(chosen, games[i], 1);
}

static int kids_row_shows(void) {
  lv_obj_t *item = rail_item_named(lv_screen_active(), "Kids");
  return item && !lv_obj_has_flag(item, LV_OBJ_FLAG_HIDDEN);
}

static void start_kids_checks(void) {
  recordings_changed = 0;
  char rules_path[128];
  char open_path[128];
  snprintf(rules_path, sizeof rules_path, "/tmp/kids-host-%d-rules", (int)getpid());
  snprintf(open_path, sizeof open_path, "/tmp/kids-host-%d-open", (int)getpid());
  char pin_path[128];
  snprintf(pin_path, sizeof pin_path, "/tmp/kids-host-%d-pin", (int)getpid());
  settings_lock_load(pin_path, settings_lock_clock());
  kids_menu_load(rules_path, open_path);
  kids_host_set_pin(KIDS_PIN);
  const struct ui_settings_lock_handlers lock = {host_lock_check, host_lock_wait,
    kids_host_set_pin, NULL};
  ui_set_settings_lock_handlers(&lock);
  ui_set_settings_lock(0);
  ui_set_player_handlers(kids_host_play, ignore_stop, ignore_pause);
  ui_set_recording_handler(kids_host_record_action);
  ui_set_game_gate(kids_host_game_allowed);
  kids_recording_total = 0;
  add_kids_recording("Play School", 5, UI_RATING_NONE);
  add_kids_recording("Peppa Pig", 6, UI_RATING_G);
  add_kids_recording("Octonauts", 4, UI_RATING_G);
  add_kids_recording("Gymnastics Finals", 1, UI_RATING_NONE);
  add_kids_recording("Gogglebox Australia", 3, UI_RATING_M);
  ui_set_recordings(kids_recordings, kids_recording_total);
  kids_moment = (struct ui_kids_moment){.clock = SEVEN_PM, .clock_known = 1,
    .monotonic = 100000};
  struct ui_kids_rules chosen;
  choose_for_kids(&chosen);
  expect(!kids_menu_replace(&chosen), "kids: the choices are saved");
  const struct ui_kids_handlers kids_handlers = {
    .read_rules = kids_menu_copy, .read_saved = kids_menu_saved_copy,
    .save_rules = kids_host_save, .peek = kids_host_peek, .open = kids_host_open,
    .leave = kids_host_leave, .add_time = kids_host_add_time,
    .leave_needs_pin = kids_host_needs_pin, .load_picture = kids_host_picture,
    .next_intro = kids_host_intro, .save_intro = kids_host_save_intro,
    .intro_sound = &kids_host_music,
  };
  ui_set_kids_handlers(&kids_handlers);
  expect(kids_row_shows() == ui_kids_available(), "kids: the Kids row does not wait for the PIN");
  ui_set_settings_lock(1);
  expect(kids_row_shows() == ui_kids_available(), "kids: and the PIN does not take it away");
  kids_host_channels();
  load_kids_logos();
}

static void end_kids_checks(void) {
  kids_menu_leave();
  struct ui_kids_rules off;
  kids_menu_copy(&off);
  off.opens = UI_KIDS_OFF;
  kids_host_save(&off);
  kids_host_step();
  char path[128];
  snprintf(path, sizeof path, "/tmp/kids-host-%d-rules", (int)getpid());
  unlink(path);
  snprintf(path, sizeof path, "/tmp/kids-host-%d-open", (int)getpid());
  unlink(path);
  const struct ui_kids_handlers none = {0};
  ui_set_kids_handlers(&none);
  ui_set_kids_row(0);
  ui_set_game_gate(NULL);
  kids_host_pin(NULL);
  snprintf(path, sizeof path, "/tmp/kids-host-%d-pin", (int)getpid());
  unlink(path);
  const struct ui_settings_lock_handlers no_lock = {0};
  ui_set_settings_lock_handlers(&no_lock);
  ui_set_player_handlers(ignore_play, ignore_stop, ignore_pause);
  ui_set_recording_handler(apply_recording_action);
  recordings_changed = 1;
  load_samples();
}

static void capture_kids_menu(lv_display_t *display, const char *directory) {
  kids_host_open();
  ui_kids_shelves_focus_first();
  settle(display);
  capture(display, directory, "kids-a1-shelves");
  expect(ui_kids_over_menu(), "kids: the kids menu covers the menu");
  expect(!strcmp(ui_kids_shelves_focused(), "a3"), "kids: the first card has the focus");
  kids_press(UI_KEY_DOWN, 2);
  kids_press(UI_KEY_RIGHT, 1);
  settle(display);
  expect(!strcmp(ui_kids_shelves_focused(), "racer"), "kids: Down twice, Right: Racer");
  capture(display, directory, "kids-a2-game");
  kids_press(UI_KEY_RIGHT, 2);
  settle(display);
  expect(!strcmp(ui_kids_shelves_focused(), "bricks"), "kids: the shelf slides to the last game");
  capture(display, directory, "kids-a3-end-of-shelf");
  kids_channels[3].now_rating = UI_RATING_PG;
  kids_host_channels();
  kids_host_step();
  kids_press(UI_KEY_UP, 2);
  kids_press_to(UI_KEY_LEFT, "a3");
  settle(display);
  capture(display, directory, "kids-a4-locked-channel");
  played_index = -1;
  expect(!strcmp(ui_kids_shelves_focused(), "a3"), "kids: the locked channel has the focus");
  kids_press(UI_KEY_OK, 1);
  expect(played_index == -1 && !ui_watching(), "kids: OK on a padlock plays nothing");
  kids_channels[3].now_rating = UI_RATING_G;
  kids_host_channels();
}

static void capture_kids_closed(lv_display_t *display, const char *directory) {
  kids_clock(SAMPLE_NOW, 1);
  settle(display);
  expect(kids_state.phase == UI_KIDS_BEDTIME, "kids: 7:32pm on a Wednesday is bedtime");
  capture(display, directory, "kids-b1-bedtime");
  kids_press(UI_KEY_MENU, 3);
  expect(ui_pin_showing(), "kids: Menu three times asks for the PIN at bedtime");
  settle(display);
  capture(display, directory, "kids-b2-pin");
  kids_type_pin(KIDS_PIN);
  expect(ui_kids_where() == UI_KIDS_AT_SHEET, "kids: the right PIN opens the Parents sheet");
  settle(display);
  capture(display, directory, "kids-b3-parents");
  expect(text_shown(lv_layer_top(), "Until standby"),
    "kids: with Kids at each start, the full menu is open until standby");
  kids_press(UI_KEY_OK, 1);
  expect(kids_state.phase == UI_KIDS_OPEN && kids_state.seconds_left == 900,
    "kids: OK adds 15 minutes");
  kids_moment.monotonic += 3600;
  kids_clock(0, 0);
  settle(display);
  expect(kids_state.phase == UI_KIDS_NO_CLOCK, "kids: no clock keeps the menu closed");
  capture(display, directory, "kids-b4-no-clock");
}

static void capture_kids_warnings(lv_display_t *display, const char *directory) {
  kids_clock(SEVEN_PM + 60 * 20, 1);
  ui_watch_channel(22);
  ui_player_update(UI_PLAYER_PLAYING, "");
  run_for(300);
  capture_now(display, directory, "kids-c1-ten-minutes");
  expect(text_shown(lv_layer_top(), "10 minutes until bedtime"),
    "kids: a message shows 10 minutes before bedtime");
  for (int i = 0; i < 11; i++) {
    kids_clock(kids_moment.clock + 1, 1);
    run_for(1000);
  }
  expect(!ui_kids_warning_showing(), "kids: the first message goes after 10 seconds");
  kids_clock(SEVEN_PM + 60 * 29 + 18, 1);
  run_for(300);
  expect(ui_kids_warning_showing(), "kids: the last minute shows a count");
  capture_now(display, directory, "kids-c3-one-minute");
  kids_clock(SEVEN_PM + 60 * 30, 1);
  lv_refr_now(display);
  expect(!ui_watching() && kids_state.phase == UI_KIDS_BEDTIME,
    "kids: the programme stops at bedtime");
  capture_after(display, directory, "kids-c4-stopped", 10);
}

static void capture_kids_row(lv_display_t *display, const char *directory) {
  kids_clock(SEVEN_PM, 1);
  kids_host_leave();
  expect(!ui_kids_in_use(), "kids: the full menu is open again");
  ui_set_games_menu(1);
  ui_set_kids_row(1);
  ui_handle_key(UI_KEY_MENU);
  press(UI_KEY_UP, 2);
  settle(display);
  capture(display, directory, "kids-d1-menu-row");
  capture_help(display, directory, "kids-h1-help-row");
  press(UI_KEY_RIGHT, 1);
  press(UI_KEY_BACK, 1);
  expect(!ui_kids_in_use(), "kids: Right and Back on the row do nothing");
  press(UI_KEY_OK, 1);
  expect(kids_state.phase == UI_KIDS_OPEN, "kids: OK on the row opens the kids menu");
  capture_after(display, directory, "kids-d2-opened-from-row", 10);
  ui_set_games_menu(0);
}

static void capture_kids_gaps(lv_display_t *display, const char *directory) {
  struct ui_kids_rules chosen;
  choose_for_kids(&chosen);
  chosen.series_count = 0;
  kids_host_save(&chosen);
  settle(display);
  capture(display, directory, "kids-e1-two-shelves");
  chosen.channel_count = 0;
  kids_host_save(&chosen);
  settle(display);
  capture(display, directory, "kids-e2-one-shelf");
  chosen.game_count = 0;
  kids_host_save(&chosen);
  settle(display);
  capture(display, directory, "kids-e3-nothing");
  choose_for_kids(&chosen);
  ui_kids_choose_channel(&chosen, "a0", 1);
  ui_kids_choose_channel(&chosen, "a4", 1);
  chosen.limit = UI_LIMIT_PG;
  kids_host_save(&chosen);
  kids_host_channels();
  settle(display);
  capture(display, directory, "kids-e4-no-pictures");
}

static int kids_choice_playing(void) {
  if (!ui_watching()) return 1;
  if (ui_watching_recording()) {
    const char *title = kids_recordings[kids_started_recording].title;
    return strcmp(title, "Gogglebox Australia") != 0;
  }
  const int number = ui_watched_channel_number();
  return number == 13 || number == 22;
}

static const char *kids_way_out(void) {
  if (!ui_kids_in_use()) return "the full menu is open";
  if (ui_live_behind_menu()) return "live TV is behind the full menu";
  if (!kids_choice_playing()) return "something that is not chosen plays";
  if (kids_state.phase != UI_KIDS_OPEN && (ui_watching() || ui_game_playing())) {
    return "something plays while the kids menu is closed";
  }
  if (!ui_watching() && !ui_game_playing() && !ui_kids_over_menu()) return "the menu shows";
  if (ui_help_showing()) return "Help shows";
  if (ui_search_showing()) return "search shows";
  if (ui_sleep_sheet_open()) return "the sleep timer shows";
  if (ui_live_record_open()) return "the record sheet shows";
  if (ui_pip_open()) return "picture in picture is open";
  if (ui_clash_open()) return "a clash question shows";
  if (ui_update_prompt_showing()) return "the update question shows";
  if (ui_resolution_confirm_showing()) return "the resolution question shows";
  if (ui_guide_details_open() || ui_live_details_showing()) return "programme details show";
  if (ui_voice_showing_results()) return "voice results show";
  if (ui_notice_shown() != UI_NOTICE_NONE) return "a notice shows";
  struct ui_text_field field;
  ui_text_field_current(&field);
  return field.active ? "a phone can type into the full menu" : NULL;
}

static void expect_held(const char *where, enum ui_key key) {
  const char *way = kids_way_out();
  if (way) fprintf(stderr, "FAIL kids way out: %s, key %d: %s\n", where, (int)key, way);
  failures += way != NULL;
}

static void to_kids_place(int place) {
  kids_clock(SEVEN_PM, 1);
  ui_kids_stop();
  kids_press(UI_KEY_LEFT, 1);
  ui_kids_shelves_focus_first();
  if (place == 1) kids_press(UI_KEY_OK, 1);
  if (place == 2) {
    kids_press(UI_KEY_DOWN, 1);
    kids_press(UI_KEY_OK, 1);
  }
  if (place == 3) {
    kids_press(UI_KEY_DOWN, 2);
    kids_press(UI_KEY_OK, 1);
    run_for(300);
  }
  if (place == 4) kids_press(UI_KEY_MENU, 3);
  if (place == 5) {
    kids_press(UI_KEY_MENU, 3);
    kids_type_pin(KIDS_PIN);
  }
  if (place == 6) kids_clock(SAMPLE_NOW, 1);
  if (place == 7) kids_clock(0, 0);
  if (ui_watching()) ui_player_update(UI_PLAYER_PLAYING, "");
}

static void check_every_key_everywhere(void) {
  static const char *const places[] = {"kids menu", "live TV", "recording", "game", "PIN",
    "Parents sheet", "bedtime", "no clock"};
  static const enum ui_kids_where wheres[] = {UI_KIDS_IN_MENU, UI_KIDS_IN_LIVE_TV,
    UI_KIDS_IN_RECORDING, UI_KIDS_IN_GAME, UI_KIDS_AT_PIN, UI_KIDS_AT_SHEET, UI_KIDS_IN_MENU,
    UI_KIDS_IN_MENU};
  for (int place = 0; place < 8; place++) {
    for (int key = UI_KEY_NONE; key < UI_KEY_COUNT; key++) {
      if (key == UI_KEY_POWER) continue;
      to_kids_place(place);
      if (ui_kids_where() != wheres[place]) {
        fprintf(stderr, "FAIL kids: %s did not open\n", places[place]);
        failures++;
        return;
      }
      for (int press_count = 0; press_count < 2; press_count++) {
        kids_press((enum ui_key)key, 1);
        run_for(60);
        expect_held(places[place], (enum ui_key)key);
      }
    }
  }
}

static void check_random_keys(int presses) {
  const char *chosen_seed = getenv("FREETVBOX_KIDS_SEED");
  uint32_t seed = chosen_seed ? (uint32_t)atoi(chosen_seed) : 20261223;
  to_kids_place(0);
  for (int i = 0; i < presses; i++) {
    seed = seed * 1664525 + 1013904223;
    enum ui_key key = (enum ui_key)((seed >> 12) % UI_KEY_COUNT);
    const int types_pin = ui_pin_showing() && key == UI_KEY_OK;
    if (key == UI_KEY_POWER || types_pin) continue;
    kids_press(key, 1);
    run_for((seed >> 5) % 23 ? 20 : 3500);
    if (ui_watching()) ui_player_update(UI_PLAYER_PLAYING, "");
    if (i % 500 == 499) kids_clock(i / 500 % 3 ? SEVEN_PM + i % 900 : SAMPLE_NOW, i / 500 % 4 != 3);
    const int before = failures;
    expect_held("random keys", key);
    if (failures != before) return;
  }
}

static void open_media_page(int page) {
  prepare_media();
  set_media_places(1, 1, 1, 1);
  open_media_stick();
  if (page < 2) {
    press_media(UI_KEY_DOWN, 3);
    press_media(UI_KEY_OK, 2 - page);
    if (!page) ui_player_update(UI_PLAYER_PLAYING, "");
    expect(page ? ui_media_sheet_open() : ui_watching(), "kids: a file is open");
    return;
  }
  press_media(UI_KEY_DOWN, 2);
  ui_handle_key(UI_KEY_OK);
  answer_media_list(NULL);
  answer_media_pictures();
  ui_handle_key(UI_KEY_DOWN);
  ui_handle_key(UI_KEY_OK);
  if (page == 2) answer_media_pictures();
  expect(ui_slideshow_showing() == (page == 2), "kids: a photo is open");
}

static void open_stream_page(int page) {
  if (page == 0) {
    ui_watch_channel(900);
    show_stream(STREAM_UUID(90), UI_STREAM_PLAYING, "The Salt Flats, Headland");
  }
  if (page == 1) {
    ui_watch_channel(800);
    show_stream(STREAM_UUID(80), UI_STREAM_SILENT, "");
  }
  if (page < 2) return;
  ui_settings_mark_unlocked();
  ui_open_place(UI_PLACE_CHANNELS);
  open_settings_row(ROW_ADD_CHANNELS, "Add channels");
  open_settings_row(1, "Your streams");
}

static void check_kids_over_open_pages(void) {
  static const char *const names[] = {"Help", "the sleep timer", "search", "the update question",
    "the clash question", "a notice", "typing in Settings", "live TV behind the menu",
    "picture in picture", "voice results", "a file", "the sheet of a file", "a photo",
    "a photo that is on its way", "a station", "a stream that is off air",
    "the Your streams page"};
  for (int page = 0; page < 17; page++) {
    kids_clock(SEVEN_PM, 1);
    kids_host_leave();
    ui_show_home();
    if (page == 0) ui_open_place(UI_PLACE_HELP);
    if (page == 1) ui_open_sleep_timer();
    if (page == 2) ui_open_search();
    if (page == 3) ui_offer_update();
    if (page == 4) ui_show_clash_prompt(&(struct ui_clash_prompt){0});
    if (page == 5) show_sample_notice(UI_NOTICE_REMINDER, "Starting", "Now", "Watch", "Not now");
    if (page == 6) {
      ui_settings_mark_unlocked();
      ui_open_place(UI_PLACE_MENU_TITLE);
    }
    if (page == 7) {
      ui_watch_channel(2);
      ui_handle_key(UI_KEY_BACK);
    }
    if (page == 8) ui_watch_channel(2);
    if (page == 9) show_many_voice_results();
    if (page >= 10 && page < 14) open_media_page(page - 10);
    if (page >= 14) open_stream_page(page - 14);
    kids_host_open();
    run_for(100);
    expect_held(names[page], UI_KEY_NONE);
    expect(!ui_watching(), "kids: opening the kids menu stops what plays");
    if (page == 13) answer_media_pictures();
    char closes[64];
    snprintf(closes, sizeof closes, "kids: the kids menu closes %s", names[page]);
    expect(!ui_stream_silent_showing(), closes);
    show_stream("", UI_STREAM_NONE, "");
    expect(!ui_slideshow_showing() && !ui_media_sheet_open(), closes);
    kids_press(UI_KEY_BACK, 1);
    expect_held(names[page], UI_KEY_BACK);
  }
}

static void check_kids_play(void) {
  to_kids_place(1);
  expect(ui_watched_channel_number() == 22, "kids: OK plays ABC Kids");
  played_index = -1;
  kids_press(UI_KEY_DIGIT_0, 2);
  kids_press(UI_KEY_DIGIT_2, 1);
  run_for(2000);
  expect(!shown_label(lv_screen_active(), "Channel 2 is hidden") &&
    !shown_label(lv_screen_active(), "Channel 002 is hidden"),
    "kids: and shows no message about hidden channels");
  expect(ui_watching() && ui_watched_channel_number() == 22 && played_index == -1,
    "kids: the number of a channel that is not chosen keeps the picture");
  kids_press(UI_KEY_DIGIT_1, 1);
  kids_press(UI_KEY_DIGIT_3, 1);
  run_for(2000);
  expect(ui_watched_channel_number() == 13, "kids: the number of a chosen channel changes to it");
  kids_press(UI_KEY_CHANNEL_UP, 1);
  expect(ui_watched_channel_number() == 22, "kids: Channel up stays with chosen channels");
  played_index = -1;
  kids_press(UI_KEY_DIGIT_8, 1);
  kids_press(UI_KEY_DIGIT_0, 2);
  run_for(2000);
  kids_press(UI_KEY_DIGIT_9, 1);
  kids_press(UI_KEY_DIGIT_0, 2);
  run_for(2000);
  expect(ui_watched_channel_number() == 22 && played_index == -1,
    "kids: the number of an internet stream plays nothing");
  kids_press(UI_KEY_BACK, 1);
  expect(ui_kids_over_menu(), "kids: Back goes to the kids menu");
  to_kids_place(2);
  expect(ui_watching_recording() &&
    !strcmp(kids_recordings[kids_started_recording].title, "Play School"),
    "kids: OK on a series plays an episode");
  to_kids_place(3);
  expect(ui_game_playing(), "kids: OK on a game opens it");
  ui_games_play_built_in(0);
  expect(ui_game_playing(), "kids: a game that is not chosen does not start");
  ui_kids_stop();
  ui_games_play_built_in(0);
  expect(!ui_game_playing(), "kids: also not from the kids menu");
}

static void check_kids_intro(lv_display_t *display, const char *directory) {
  to_kids_place(0);
  ui_start_intro(0);
  run_for(500);
  kids_press(UI_KEY_OK, 1);
  expect(!ui_intro_playing() && !ui_watching(), "kids: a button in the intro only ends it");
  ui_start_intro(0);
  capture_after(display, directory, "kids-i0-intro-start", 700);
  capture_after(display, directory, "kids-i1-intro-middle", 1000);
  capture_after(display, directory, "kids-i2-after-intro", 8000);
  expect(ui_kids_over_menu(), "kids: the intro ends in the kids menu");
}

static void check_kids_screensaver(void) {
  to_kids_place(0);
  ui_set_screensaver_held(0);
  ui_screensaver_start();
  run_for(500);
  expect(ui_screensaver_showing(), "kids: the screensaver starts over the kids menu");
  if (!ui_screensaver_take_key(UI_KEY_OK)) kids_press(UI_KEY_OK, 1);
  run_for(100);
  expect(!ui_watching() && ui_kids_over_menu(), "kids: the first key only ends the screensaver");
  expect_held("screensaver", UI_KEY_OK);
  ui_set_screensaver_held(1);
}

static void check_kids_during_update(void) {
  kids_host_open();
  to_kids_place(0);
  ui_show_updating();
  kids_press(UI_KEY_OK, 1);
  expect(!ui_watching(), "kids: OK does nothing while an update installs");
}

static void check_kids_without_guide(lv_display_t *display, const char *directory) {
  to_kids_place(0);
  const int64_t start = kids_channels[3].now_start;
  kids_channels[3].now_start = 0;
  kids_host_channels();
  settle(display);
  capture(display, directory, "kids-a5-guide-not-loaded");
  expect(ui_kids_channel_locked(3), "kids: the card waits until the guide is there");
  played_index = -1;
  kids_press(UI_KEY_OK, 1);
  expect(played_index == -1 && !ui_watching(), "kids: no picture before the guide is there");
  kids_channels[3].now_start = start;
  kids_host_channels();
  kids_press(UI_KEY_OK, 1);
  expect(ui_watched_channel_number() == 22, "kids: a chosen channel plays once the guide is there");
}

static void check_kids_stop_under_pages(void) {
  for (int page = 0; page < 3; page++) {
    kids_clock(SEVEN_PM, 1);
    kids_host_leave();
    kids_started_recording = -1;
    ui_watch_recording(kids_recording_total - 1, UI_RECORDING_PLAY);
    ui_player_update(UI_PLAYER_PLAYING, "");
    run_for(300);
    if (page == 0) ui_handle_key(UI_KEY_BLUE);
    if (page == 1) ui_subtitles_open_sheet(UI_MEDIA_RECORDING);
    expect(page != 0 || ui_help_showing(), "kids: Help shows over the recording");
    expect(ui_watching_recording(), "kids: a recording that is not chosen plays in the full menu");
    ui_kids_stop();
    expect(!ui_watching() && !ui_help_showing() && !ui_subtitles_sheet_open(),
      "kids: the kids menu stops a recording at once, also under Help or a sheet");
    kids_host_open();
  }
}

static void check_kids_recording_end(void) {
  for (int round = 0; round < 2; round++) {
    kids_clock(SEVEN_PM, 1);
    kids_host_open();
    ui_watch_recording(0, UI_RECORDING_PLAY);
    ui_player_update(UI_PLAYER_PLAYING, "");
    run_for(300);
    expect(ui_kids_where() == UI_KIDS_IN_RECORDING, "kids end: a recording plays in Kids");
    ui_player_update(UI_PLAYER_IDLE, "");
    ui_recording_ended();
    expect(!ui_watching() && ui_kids_where() == UI_KIDS_IN_MENU,
      "kids end: the kids menu shows after the end");
  }
}

static void check_kids_pin(void) {
  to_kids_place(4);
  kids_type_pin("1111");
  expect(ui_pin_showing() && ui_kids_in_use(), "kids: a wrong PIN stays on the PIN page");
  run_for(16000);
  expect(!ui_pin_showing() && ui_kids_over_menu(), "kids: the PIN page closes after 15 seconds");
  to_kids_place(5);
  run_for(16000);
  expect(!ui_kids_sheet_showing() && ui_kids_over_menu(),
    "kids: the Parents sheet closes after 15 seconds");
  to_kids_place(5);
  kids_clock(SAMPLE_NOW, 1);
  expect(!ui_kids_sheet_showing() && ui_kids_in_use(), "kids: bedtime closes the Parents sheet");
  to_kids_place(5);
  ui_kids_close_questions();
  kids_menu_note_standby();
  expect(!ui_kids_sheet_showing(), "kids: standby closes the Parents sheet");
  to_kids_place(5);
  kids_press(UI_KEY_DOWN, 3);
  kids_press(UI_KEY_OK, 1);
  expect(!ui_kids_in_use(), "kids: Open the full menu opens it");
  kids_menu_note_standby();
  kids_host_step();
  expect(ui_kids_in_use(), "kids: the kids menu is back after standby");
}

static void check_kids_sheet_with_plain_on(lv_display_t *display, const char *directory) {
  struct ui_kids_rules chosen;
  choose_for_kids(&chosen);
  chosen.opens = UI_KIDS_FROM_MENU;
  kids_host_save(&chosen);
  kids_host_open();
  to_kids_place(5);
  settle(display);
  expect(text_shown(lv_layer_top(), "Until Kids opens again") &&
    !text_shown(lv_layer_top(), "Until standby"),
    "kids: with plain On, the full menu is open until Kids opens again");
  capture(display, directory, "kids-b3b-parents-plain-on");
  kids_press(UI_KEY_DOWN, 3);
  kids_press(UI_KEY_OK, 1);
  kids_menu_note_standby();
  kids_host_step();
  expect(!ui_kids_in_use(), "kids: with plain On, standby leaves the full menu open");
  kids_host_open();
  expect(ui_kids_in_use(), "kids: with plain On, OK on Kids opens it again");
  kids_menu_note_standby();
  kids_host_step();
  expect(ui_kids_in_use(), "kids: with plain On, an open kids menu stays after standby");
  choose_for_kids(&chosen);
  kids_host_save(&chosen);
}

static void open_kids_page(int row, const char *title) {
  settings_to_first_row();
  press(UI_KEY_DOWN, row);
  press(UI_KEY_OK, 1);
  expect_page_title(title);
}

static void check_lock_stays_on(void) {
  press(UI_KEY_BACK, 1);
  open_settings_row(SETTINGS_SYSTEM, "System");
  open_settings_row(ROW_PARENTAL, "Parental controls");
  open_kids_page(5, "Lock Settings with a PIN");
  press(UI_KEY_DOWN, 1);
  press(UI_KEY_OK, 1);
  expect(ui_settings_lock_on(), "kids settings: the lock can't be turned off while the menu is on");
}

static void type_new_pin(void) {
  for (int i = 0; i < 2; i++) {
    for (const char *digit = KIDS_PIN; *digit; digit++) {
      press((enum ui_key)(UI_KEY_DIGIT_0 + *digit - '0'), 1);
    }
  }
}

static void check_buttons_page(lv_display_t *display, const char *directory) {
  static struct ui_kids_rules chosen;
  open_kids_page(6, "Buttons to leave Kids");
  expect(ui_settings_row() == UI_KIDS_MENU_TEXT, "kids settings: the first buttons are chosen");
  capture(display, directory, "kids-s12-buttons");
  press(UI_KEY_DOWN, 2);
  press(UI_KEY_OK, 1);
  kids_menu_copy(&chosen);
  expect(chosen.buttons == UI_KIDS_ARROWS, "kids settings: other buttons are chosen");
  expect_page_title("Kids");
}

static void check_first_lock(lv_display_t *display, const char *directory) {
  static struct ui_kids_rules chosen;
  open_kids_page(5, "Lock the kids menu");
  expect(ui_settings_row() == 1, "kids settings: On has the focus");
  capture(display, directory, "kids-s3-lock");
  press(UI_KEY_DOWN, 1);
  press(UI_KEY_OK, 1);
  expect(ui_pin_showing(), "kids settings: the lock asks for a new PIN");
  press(UI_KEY_BACK, 1);
  kids_menu_saved_copy(&chosen);
  expect(!ui_pin_showing() && !chosen.locked, "kids settings: no PIN, no lock");
  press(UI_KEY_OK, 1);
  type_new_pin();
  kids_menu_copy(&chosen);
  expect(!ui_pin_showing() && chosen.locked && chosen.opens == UI_KIDS_AT_POWER_ON &&
    !chosen.bedtime.on, "kids settings: it is locked, and bedtime stays off");
  expect_page_title("Kids");
}

static void check_show_kids_page(lv_display_t *display, const char *directory) {
  static struct ui_kids_rules chosen;
  open_kids_page(0, "Show Kids in the menu");
  capture(display, directory, "kids-s2b-show");
  press(UI_KEY_DOWN, 1);
  press(UI_KEY_OK, 1);
  kids_menu_copy(&chosen);
  expect(chosen.opens == UI_KIDS_OFF && !kids_row_shows(), "kids settings: Kids leaves the menu");
  open_kids_page(0, "Show Kids in the menu");
  press(UI_KEY_UP, 1);
  press(UI_KEY_OK, 1);
  kids_menu_copy(&chosen);
  expect(chosen.opens == UI_KIDS_FROM_MENU && kids_row_shows(), "kids settings: and comes back");
}

static void check_bedtime_note(lv_display_t *display, const char *directory) {
  static struct ui_kids_rules chosen;
  const char *plain_on = "Programmes and games stop at bedtime. A message shows 10 minutes and "
    "1 minute before. Bedtime works while Kids is open. For each night, choose “On, and open "
    "Kids when the box turns";
  settle(display);
  expect(!text_starts_shown(lv_screen_active(), plain_on),
    "kids settings: no more words with Kids at each start");
  kids_menu_saved_copy(&chosen);
  chosen.opens = UI_KIDS_FROM_MENU;
  kids_host_save(&chosen);
  press(UI_KEY_DOWN, 1);
  press(UI_KEY_UP, 1);
  settle(display);
  expect(text_starts_shown(lv_screen_active(), plain_on),
    "kids settings: plain On says when bedtime works");
  capture(display, directory, "kids-s9b-bedtime-plain-on");
  chosen.opens = UI_KIDS_AT_POWER_ON;
  kids_host_save(&chosen);
  press(UI_KEY_DOWN, 1);
  press(UI_KEY_UP, 1);
}

static void check_intro_page(lv_display_t *display, const char *directory) {
  const int saves = kids_intro_saves;
  open_kids_page(8, "Intro");
  capture(display, directory, "kids-s14-intro-on");
  capture_help(display, directory, "kids-h4-help-intro");
  expect(shown_label(lv_screen_active(), "Play music") != NULL, "kids settings: music can be chosen");
  for (int again = 0; again < 2; again++) {
    press(UI_KEY_DOWN, 1);
    press(UI_KEY_OK, 1);
    expect(ui_kids_intro_plays() && !ui_kids_intro_music(), "kids settings: OK turns music off");
    expect(!strcmp(ui_kids_intro_summary(), "On, no music"), "kids settings: the row says so");
    press(UI_KEY_UP, 1);
    press(UI_KEY_OK, 1);
    expect(!ui_kids_intro_plays() && !strcmp(ui_kids_intro_summary(), "Off"),
      "kids settings: OK turns the intro off");
    press(UI_KEY_DOWN, 1);
    expect(!shown_label(lv_screen_active(), "Play music") && ui_settings_row() == 0,
      "kids settings: with no intro there is no choice of music");
    if (!again) capture(display, directory, "kids-s15-intro-off");
    press(UI_KEY_OK, 1);
    expect(ui_kids_intro_plays() && !ui_kids_intro_music(),
      "kids settings: the intro comes back as it was");
    press(UI_KEY_DOWN, 1);
    press(UI_KEY_OK, 1);
    expect(ui_kids_intro_music(), "kids settings: and the music comes back");
    press(UI_KEY_UP, 1);
  }
  expect(kids_intro_saves == saves + 8, "kids settings: each choice is saved");
  press(UI_KEY_DOWN, 1);
  ui_set_kids_intro(0, 1);
  capture(display, directory, "kids-s16-intro-off-from-the-web-app");
  expect(ui_settings_row() == 0, "kids settings: a change in the web app moves the focus");
  press(UI_KEY_BACK, 1);
  capture(display, directory, "kids-s17-page-intro-off");
  ui_set_kids_intro(1, 0);
  capture(display, directory, "kids-s18-page-no-music");
  ui_set_kids_intro(1, 1);
  capture(display, directory, "kids-s19-page-intro-on");
}

static void check_first_list_fits(void) {
  settle(lv_display_get_default());
  lv_obj_t *system = lv_obj_get_parent(shown_label(lv_screen_active(), "System"));
  lv_obj_t *kids = lv_obj_get_child(lv_obj_get_parent(system), SETTINGS_KIDS);
  lv_area_t first;
  lv_area_t last;
  lv_obj_get_coords(system, &first);
  lv_obj_get_coords(kids, &last);
  expect(!strcmp(lv_label_get_text(lv_obj_get_child(kids, 0)), "Kids"),
    "kids settings: Kids is the last row of the first list, after Games");
  expect(first.y1 == CONTENT_Y && last.y2 < CONTENT_Y + CONTENT_HEIGHT,
    "kids settings: the whole first list fits on the screen");
}

static void capture_kids_settings(lv_display_t *display, const char *directory) {
  static struct ui_kids_rules chosen;
  ui_kids_start_choices(&chosen, kids_channels, KIDS_CHANNELS, NULL);
  kids_host_save(&chosen);
  kids_host_find();
  kids_host_leave();
  kids_host_pin(NULL);
  kids_host_step();
  focus_settings_group(SETTINGS_KIDS);
  check_first_list_fits();
  capture(display, directory, "kids-s1-first-list");
  open_settings_group(SETTINGS_KIDS);
  expect_hint("Back", "Settings");
  settings_to_first_row();
  capture(display, directory, "kids-s2-page-new");
  capture_help(display, directory, "kids-h2-help-settings");
  open_kids_page(2, "Recordings");
  capture(display, directory, "kids-s6a-recordings-found");
  press(UI_KEY_BACK, 1);
  check_show_kids_page(display, directory);
  kids_menu_saved_copy(&chosen);
  ui_kids_choose_series(&chosen, "Peppa Pig", 0);
  ui_kids_choose_series(&chosen, "Octonauts", 0);
  kids_host_save(&chosen);
  settings_to_first_row();
  press(UI_KEY_DOWN, 6);
  press(UI_KEY_OK, 1);
  expect_page_title("Kids");
  check_first_lock(display, directory);
  check_buttons_page(display, directory);
  open_kids_page(1, "Channels");
  press(UI_KEY_DOWN, 1);
  press(UI_KEY_OK, 1);
  press(UI_KEY_DOWN, 2);
  capture(display, directory, "kids-s4-channels");
  press(UI_KEY_DOWN, 2);
  press(UI_KEY_OK, 1);
  kids_menu_copy(&chosen);
  expect(chosen.channel_count == 1, "kids settings: a blocked channel can't be chosen");
  capture(display, directory, "kids-s5-channels-blocked");
  for (int row = 0; row < 2; row++) {
    press(UI_KEY_DOWN, 1);
    press(UI_KEY_OK, 1);
  }
  kids_menu_copy(&chosen);
  expect(chosen.channel_count == 1, "kids settings: an internet stream can't be chosen");
  capture(display, directory, "kids-s5b-channels-streams");
  press(UI_KEY_BACK, 1);
  open_kids_page(2, "Recordings");
  for (int i = 0; i < 4; i++) {
    press(UI_KEY_DOWN, 1);
    press(UI_KEY_OK, 1);
  }
  press(UI_KEY_UP, 1);
  kids_menu_copy(&chosen);
  expect(chosen.series_count == 4, "kids settings: four series are chosen");
  capture(display, directory, "kids-s6-recordings");
  ui_kids_rules_changed();
  struct ui_kids_rules kept = chosen;
  chosen.series_count = 0;
  kids_host_save(&chosen);
  ui_set_recordings(kids_recordings, 0);
  press(UI_KEY_DOWN, 1);
  capture(display, directory, "kids-s6b-no-recordings");
  ui_set_recordings(kids_recordings, kids_recording_total);
  kids_host_save(&kept);
  press(UI_KEY_BACK, 1);
  open_kids_page(3, "Games");
  press(UI_KEY_OK, 1);
  press(UI_KEY_DOWN, 1);
  press(UI_KEY_OK, 1);
  press(UI_KEY_DOWN, 3);
  kids_menu_copy(&chosen);
  expect(chosen.game_count == 4, "kids settings: OK takes away two of six games");
  capture(display, directory, "kids-s7-games");
  press(UI_KEY_BACK, 1);
  open_kids_page(4, "Kids menu rating limit");
  capture(display, directory, "kids-s8-limit");
  press(UI_KEY_BACK, 1);
  open_kids_page(7, "Bedtime");
  capture(display, directory, "kids-s9a-bedtime-first");
  press(UI_KEY_OK, 1);
  press(UI_KEY_DOWN, 1);
  capture(display, directory, "kids-s9-bedtime");
  check_bedtime_note(display, directory);
  capture_help(display, directory, "kids-h3-help-bedtime");
  press(UI_KEY_RIGHT, 1);
  kids_menu_copy(&chosen);
  expect(chosen.bedtime.weekdays == 19 * 60 + 45, "kids settings: Right adds 15 minutes");
  press(UI_KEY_LEFT, 40);
  kids_menu_copy(&chosen);
  expect(chosen.bedtime.weekdays == UI_KIDS_BEDTIME_EARLIEST, "kids settings: 4:00pm is first");
  press(UI_KEY_RIGHT, 14);
  press(UI_KEY_UP, 1);
  press(UI_KEY_OK, 1);
  capture(display, directory, "kids-s10-bedtime-off");
  press(UI_KEY_OK, 1);
  press(UI_KEY_BACK, 1);
  settings_to_first_row();
  capture(display, directory, "kids-s11-page");
  check_intro_page(display, directory);
  check_lock_stays_on();
  ui_show_home();
}

#include "kids-box-checks.h"
#include "kids-intro-checks.h"
#include "kids-open-checks.h"
#include "kids-still-checks.h"
#include "kids-rows-checks.h"

static void check_kids(lv_display_t *display, const char *directory) {
  ui_stop_live();
  ui_show_home();
  if (ui_kids_available()) check_kids_still(display, directory);
  check_open_kids(display, directory);
  start_kids_checks();
  if (getenv("FREETVBOX_KIDS_INTRO_CLIP")) {
    record_kids_intro(display, directory);
    end_kids_checks();
    return;
  }
  capture_kids_menu(display, directory);
  capture_kids_closed(display, directory);
  capture_kids_warnings(display, directory);
  capture_kids_row(display, directory);
  capture_kids_gaps(display, directory);
  struct ui_kids_rules chosen;
  choose_for_kids(&chosen);
  kids_host_save(&chosen);
  kids_host_open();
  check_kids_play();
  check_still_there_in_kids();
  check_kids_without_guide(display, directory);
  check_kids_stop_under_pages();
  check_kids_recording_end();
  check_kids_pin();
  check_kids_sheet_with_plain_on(display, directory);
  check_kids_picture_in_picture();
  check_kids_voice();
  check_kids_words_open(display, directory);
  check_kids_bedtimes(display, directory);
  check_kids_intro(display, directory);
  check_kids_menu_intro(display, directory);
  check_kids_bedtime_pill(display, directory);
  check_words_stay_whole();
  check_kids_screensaver();
  check_kids_over_open_pages();
  check_every_key_everywhere();
  check_random_keys(12000);
  check_kids_rows(display, directory);
  if (ui_kids_available()) {
    capture_kids_settings(display, directory);
    if (getenv("FREETVBOX_KIDS")) check_kids_during_update();
    go_to_rail(RAIL_LIVE);
  }
  end_kids_checks();
}
