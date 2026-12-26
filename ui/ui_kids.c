#include <string.h>
#include <strings.h>
#include "ui_kids.h"
#include "ui_kids_head.h"
#include "ui_kids_intro.h"
#include "ui_kids_screens.h"
#include "ui_kids_shelves.h"
#include "ui_kids_still.h"
#include "ui_reset.h"

#define HINT_TOP ui_px(664)
#define PARENTS_ROOM ui_px(2)
#define PREVIEW_X ui_px(314)
#define PICTURE_TICK_MS 60
#define HELD_OPENER_MS 800
#define PEEK_MS 1000
#define BUTTONS_HINT_MS 10000
#define OPEN_TINT 42
#define CLOSED_TINT 25

struct still_scene {
  unsigned version;
  enum ui_kids_phase phase;
  int64_t opens_at;
  int failed;
};

enum hint { HINT_NONE, HINT_BACK, HINT_PARENTS, HINT_WHERE_BUTTONS_ARE };

static const char buttons_hint[] = "Parents: the buttons to leave are in the web app, on the Kids "
  "menu page";

static struct ui_kids_handlers handlers;
static struct ui_kids_state shown = {.phase = UI_KIDS_FULL_MENU, .seconds_left = -1};
static struct ui_kids_rules rules;
static struct ui_kids_rules saved;
static struct ui_kids_presses presses;
static struct ui_kids_exit leaving;
static struct ui_kids_door door;
static int intro_plays = 1;
static int intro_music = 1;
static int opener_held;
static uint32_t opener_at;
static int message_in_head;
static int on_screen;
static int answer_shown;
static int available;
static int stale = 1;
static lv_obj_t *menu;
static lv_obj_t *layer;
static lv_obj_t *shelves;
static lv_obj_t *hints;
static enum hint hint_shown = HINT_NONE;
static int buttons_asked;
static uint32_t buttons_asked_at;
static lv_obj_t *preview;
static struct still_scene still;
static struct ui_kids_state peeked;
static uint32_t peeked_at;

static int act_on_key(enum ui_key key, int64_t now_ms);
static void build_layer(void);
static void show_phase(int phase_changed);
static void refresh_content(void);
static void note_on_screen(void);
static int guide_loaded(void);
static int watched_programme_unknown(void);
static int says_who_leaves(enum ui_key key, enum ui_kids_where where);
static void show_bedtime_message(void);
static void open_door(enum ui_kids_phase before);
static void play_intro(int animation, int hold_ms);
static int intro_allowed(void);
static int menu_ready(void);
static void describe_ending(struct ui_kids_ending *ending);
static void place_corner(struct ui_kids_ending_corner *corner, const lv_area_t *area);
static void finish_intro(void);
static int end_intro_with(enum ui_key key);
static int opener_still_held(enum ui_key key);
static void load_pictures(lv_timer_t *timer);
static int preview_showing(void);
static int row_offered(void);
static int prepares_still(void);
static void keep_still(void);
static void renew_still(void);
static int peeked_closed(void);
static void peek(void);
static int same_scene(const struct still_scene *a, const struct still_scene *b);
static int take_still(void);
static int shelves_showing(void);
static void leave_open_menu(void);
static void note_menu_press(enum ui_key key);
static void show_hint(void);
static void build_parents_hint(const char *text);
static void ask_to_leave(void);
static void open_sheet_after_pin(int passed);
static void act_on_sheet(enum ui_key key);
static int episode_allowed(const struct ui_recording *recording);
static struct ui_watch_subject channel_subject(int channel);

int ui_kids_ready(void) {
  return UI_KIDS_READY;
}

void ui_set_kids_available(int is_available) {
  available = is_available != 0;
}

int ui_kids_available(void) {
  return available;
}

void ui_set_kids_handlers(const struct ui_kids_handlers *fresh) {
  handlers = *fresh;
  ui_kids_rules_changed();
}

void ui_kids_rules_changed(void) {
  if (handlers.read_rules) handlers.read_rules(&rules);
  if (handlers.read_saved) handlers.read_saved(&saved);
  ui_set_kids_row(row_offered());
  ui_kids_content_changed();
}

void ui_kids_pictures_changed(void) {
  ui_kids_shelves_retry_pictures();
}

lv_obj_t *ui_kids_create(lv_obj_t *parent) {
  menu = parent;
  preview = lv_obj_create(menu);
  lv_obj_remove_style_all(preview);
  lv_obj_set_pos(preview, PREVIEW_X, CONTENT_Y);
  lv_obj_set_style_bg_color(preview, lv_color_hex(COLOUR_BG), 0);
  lv_obj_set_style_bg_opa(preview, LV_OPA_COVER, 0);
  lv_obj_remove_flag(preview, LV_OBJ_FLAG_SCROLLABLE);
  build_layer();
  ui_kids_shelves_create(shelves);
  ui_kids_still_create(preview);
  lv_timer_create(load_pictures, PICTURE_TICK_MS, NULL);
  return preview;
}

void ui_kids_finish_still(void) {
  if (!prepares_still()) return;
  if (stale) refresh_content();
  peek();
  while (!peeked_closed() && !ui_kids_still_held() && ui_kids_shelves_pictures_waiting()) {
    ui_kids_shelves_load_pictures();
  }
  keep_still();
}

void ui_kids_show(const struct ui_kids_state *state) {
  const enum ui_kids_phase before = shown.phase;
  const int phase_changed = state->phase != before;
  const int lock_changed = state->locked != shown.locked;
  shown = *state;
  if (!ui_kids_in_use()) {
    ui_kids_hide();
    return;
  }
  if (lock_changed) ui_kids_close_questions();
  show_hint();
  show_phase(phase_changed);
  open_door(before);
  show_bedtime_message();
}

void ui_kids_hide(void) {
  shown = (struct ui_kids_state){.phase = UI_KIDS_FULL_MENU, .seconds_left = -1};
  ui_kids_presses_forget(&presses);
  ui_kids_door_step(&door, UI_KIDS_OPEN, UI_KIDS_FULL_MENU);
  ui_kids_intro_end();
  ui_kids_sheet_close();
  ui_kids_warning_show(&shown, 0);
  show_bedtime_message();
  ui_header_status_lift(0);
  ui_kids_closed_hide();
  lv_obj_add_flag(layer, LV_OBJ_FLAG_HIDDEN);
  on_screen = 0;
}

void ui_kids_content_changed(void) {
  stale = 1;
  if (ui_kids_intro_showing()) return;
  if (preview_showing() || shelves_showing()) refresh_content();
}

void ui_kids_logos_changed(void) {
  ui_kids_shelves_redraw();
  ui_kids_content_changed();
}

void ui_kids_open(void) {
  if (!handlers.open) return;
  handlers.open();
  opener_held = 1;
  opener_at = lv_tick_get();
}

int ui_kids_in_use(void) {
  return ui_kids_controls(shown.phase);
}

int ui_kids_over_menu(void) {
  return ui_kids_in_use() && !ui_watching() && !ui_game_playing();
}

enum ui_kids_where ui_kids_where(void) {
  if (ui_pin_showing() || ui_pair_showing()) return UI_KIDS_AT_PIN;
  if (ui_kids_sheet_showing() || ui_subtitles_sheet_open()) return UI_KIDS_AT_SHEET;
  if (ui_game_playing()) return UI_KIDS_IN_GAME;
  if (ui_watching_recording()) return UI_KIDS_IN_RECORDING;
  return ui_watching() ? UI_KIDS_IN_LIVE_TV : UI_KIDS_IN_MENU;
}

int ui_kids_take_key(enum ui_key key, int64_t now_ms, int repeated) {
  if (!ui_kids_in_use()) return 0;
  presses.repeated = repeated;
  leaving.repeated = repeated;
  if (ui_intro_playing()) ui_intro_skip();
  else if (ui_kids_intro_showing()) return end_intro_with(key);
  else if (opener_still_held(key)) return 1;
  else if (!ui_updating_showing()) {
    opener_held = 0;
    return act_on_key(key, now_ms);
  }
  return 1;
}

static int end_intro_with(enum ui_key key) {
  if (key == UI_KEY_NONE || opener_still_held(key)) return 1;
  ui_kids_intro_end();
  ui_kids_exit_returned(&leaving, key, lv_tick_get());
  return 1;
}

static int opener_still_held(enum ui_key key) {
  const int opener = opener_held && key == UI_KEY_OK;
  return opener && (presses.repeated || lv_tick_elaps(opener_at) < HELD_OPENER_MS);
}

void ui_kids_set_standby(int standing_by) {
  if (!standing_by) {
    ui_kids_door_wake(&door);
    on_screen = 0;
    if (shown.phase == UI_KIDS_OPEN) refresh_content();
    return;
  }
  ui_kids_door_sleep(&door);
  ui_kids_intro_end();
}

int ui_kids_try_intro(int animation) {
  if (shown.phase != UI_KIDS_OPEN || door.asleep || !intro_allowed()) return 1;
  ui_kids_shelves_focus_playable();
  play_intro(animation, 0);
  return 0;
}

void ui_set_kids_intro(int plays, int music) {
  intro_plays = plays != 0;
  intro_music = music != 0;
  ui_settings_refresh_kids();
}

static int act_on_key(enum ui_key key, int64_t now_ms) {
  const enum ui_kids_where where = ui_kids_where();
  presses.wanted = rules.buttons;
  const enum ui_kids_key action = shown.locked
    ? ui_kids_key_action(&presses, shown.phase, where, key, now_ms)
    : ui_kids_open_key_action(&leaving, where, key, lv_tick_get());
  if (action == UI_KIDS_KEY_TO_KIDS_MENU) ui_kids_stop();
  if (shown.locked) note_menu_press(key);
  if (action == UI_KIDS_KEY_ASKS_PIN) ask_to_leave();
  if (action == UI_KIDS_KEY_LEAVES) leave_open_menu();
  if (action == UI_KIDS_KEY_IGNORED && says_who_leaves(key, where)) {
    ui_kids_head_say("Only a parent can leave Kids");
  }
  if (action != UI_KIDS_KEY_ALLOWED) return 1;
  if (ui_kids_sheet_showing() && where == UI_KIDS_AT_SHEET) act_on_sheet(key);
  else if (where == UI_KIDS_IN_MENU) ui_kids_shelves_handle_key(key, presses.repeated);
  else return 0;
  return 1;
}

void ui_kids_stop(void) {
  ui_kids_close_questions();
  ui_game_quit();
  ui_voice_hide();
  ui_close_questions();
  if (!ui_stop_live()) ui_stop_watching();
  if (!ui_learning_showing()) ui_show_home();
  if (stale && shelves_showing()) refresh_content();
  note_on_screen();
}

void ui_kids_stop_refused(enum ui_kids_refusal refusal) {
  const int waiting = watched_programme_unknown();
  ui_kids_stop();
  if (refusal != UI_KIDS_CLOSED && shelves_showing()) ui_kids_say_why(refusal, waiting);
}

static int watched_programme_unknown(void) {
  if (!ui_watching() || ui_watching_recording()) return 0;
  const int number = ui_watched_channel_number();
  for (int i = 0; i < ui_channel_total(); i++) {
    if (ui_channel_number_at(i) != number) continue;
    return !ui_channel_programme_known_at(i) && !ui_channel_radio_at(i);
  }
  return 0;
}

void ui_kids_close_questions(void) {
  ui_kids_sheet_close();
  if (ui_pair_showing()) ui_pair_handle_key(UI_KEY_BACK);
  ui_pin_cancel();
}

const struct ui_kids_rules *ui_kids_rules(void) {
  return &rules;
}

const struct ui_kids_rules *ui_kids_saved_rules(void) {
  return &saved;
}

int ui_kids_intro_plays(void) {
  return intro_plays;
}

int ui_kids_intro_music(void) {
  return intro_music;
}

void ui_kids_save_intro(int plays, int music) {
  ui_set_kids_intro(plays, music);
  if (handlers.save_intro) handlers.save_intro(plays, music);
}

int ui_kids_save(const struct ui_kids_rules *wanted) {
  const int failed = !handlers.save_rules || handlers.save_rules(wanted);
  ui_kids_rules_changed();
  return failed;
}

enum ui_kids_refusal ui_kids_refusal_at(int channel) {
  return ui_kids_live_refusal(&rules, ui_parental_current(), ui_channel_uuid_at(channel),
    channel_subject(channel), ui_channel_programme_known_at(channel));
}

int ui_kids_channel_locked(int channel) {
  return ui_kids_refusal_at(channel) != UI_KIDS_ALLOWED;
}

void ui_kids_say_why(enum ui_kids_refusal refusal, int waiting) {
  if (waiting && !guide_loaded()) ui_kids_head_say("The guide is still loading. Try again soon.");
  else if (waiting) ui_kids_head_say("The guide has a gap here. Choose another one.");
  else if (refusal == UI_KIDS_UNRATED) {
    ui_kids_head_say("This show has no rating. Choose another one.");
  }
  else ui_kids_head_say("This show isn't for kids. Choose another one.");
}

void ui_kids_say_not_started(void) {
  ui_kids_head_say("This one can't start now. Choose another one.");
}

static int guide_loaded(void) {
  for (int i = 0; i < ui_channel_total(); i++) if (ui_channel_programme_known_at(i)) return 1;
  return 0;
}

static int says_who_leaves(enum ui_key key, enum ui_kids_where where) {
  return shown.locked && shown.phase == UI_KIDS_OPEN && where == UI_KIDS_IN_MENU &&
    (key == UI_KEY_BACK || key == UI_KEY_EXIT);
}

int ui_kids_episode_of(const char *title) {
  int count = 0;
  const struct ui_recording *recordings = ui_recordings_all(&count);
  return ui_kids_pick_episode(recordings, count, title, episode_allowed);
}

void ui_kids_play_series(const char *title) {
  int count = 0;
  const struct ui_recording *recordings = ui_recordings_all(&count);
  const int index = ui_kids_episode_of(title);
  if (index < 0) return;
  const int resumes = recordings[index].position_seconds > 0 && !recordings[index].watched;
  ui_watch_recording(index, resumes ? UI_RECORDING_CONTINUE : UI_RECORDING_PLAY);
}

int ui_kids_built_in_game(const char *game) {
  for (int i = 0; i < UI_KIDS_BUILT_IN_GAMES; i++) {
    if (!strcmp(ui_kids_built_in_games[i], game)) return i;
  }
  return -1;
}

int ui_kids_load_picture(const struct ui_kids_picture_request *request) {
  return !handlers.load_picture || handlers.load_picture(request);
}

static void build_layer(void) {
  layer = lv_obj_create(menu);
  lv_obj_remove_style_all(layer);
  lv_obj_set_size(layer, SCREEN_WIDTH, SCREEN_HEIGHT);
  lv_obj_set_style_bg_color(layer, lv_color_hex(COLOUR_BG), 0);
  lv_obj_set_style_bg_opa(layer, LV_OPA_COVER, 0);
  lv_obj_remove_flag(layer, LV_OBJ_FLAG_SCROLLABLE);
  lv_obj_add_flag(layer, LV_OBJ_FLAG_HIDDEN);
  shelves = lv_obj_create(layer);
  lv_obj_remove_style_all(shelves);
  lv_obj_set_size(shelves, SCREEN_WIDTH, SCREEN_HEIGHT);
  lv_obj_remove_flag(shelves, LV_OBJ_FLAG_SCROLLABLE);
  ui_kids_head_create(layer);
  ui_kids_closed_create(layer);
  hints = ui_hint_bar(layer, SCREEN_WIDTH - 2 * SCREEN_PAD, 0);
  lv_obj_set_pos(hints, SCREEN_PAD, HINT_TOP);
  show_hint();
}

static void show_phase(int phase_changed) {
  if (phase_changed) {
    ui_kids_intro_end();
    ui_kids_close_questions();
    ui_kids_presses_forget(&presses);
    ui_header_status_lift(shown.phase == UI_KIDS_OPEN);
    if (shown.phase == UI_KIDS_OPEN) {
      ui_kids_closed_hide();
      lv_obj_remove_flag(shelves, LV_OBJ_FLAG_HIDDEN);
      refresh_content();
      ui_kids_shelves_focus_playable();
    } else {
      lv_obj_add_flag(shelves, LV_OBJ_FLAG_HIDDEN);
    }
    ui_scroll_thumb_hide();
  }
  if (shown.phase != UI_KIDS_OPEN) ui_kids_closed_show(&shown);
  lv_obj_remove_flag(layer, LV_OBJ_FLAG_HIDDEN);
  if (ui_kids_intro_showing()) return;
  if (stale && shown.phase == UI_KIDS_OPEN && shelves_showing()) refresh_content();
}

static void show_bedtime_message(void) {
  const int on_kids_screen = shelves_showing();
  if (shown.phase == UI_KIDS_OPEN) ui_kids_warning_show(&shown, on_kids_screen);
  else ui_kids_warning_hide();
  if (on_kids_screen) ui_kids_head_message(&shown);
  else ui_kids_head_message_hide();
  message_in_head = on_kids_screen;
}

static void open_door(enum ui_kids_phase before) {
  const enum ui_kids_entrance entrance = ui_kids_door_step(&door, before, shown.phase);
  if (entrance == UI_KIDS_NO_ENTRANCE) return;
  const int hold_ms = ui_intro_hold_left_ms();
  if (ui_intro_playing()) ui_intro_skip();
  if (!intro_plays || !intro_allowed()) return;
  const int whole = entrance == UI_KIDS_WHOLE_INTRO && handlers.next_intro;
  play_intro(whole ? handlers.next_intro() : UI_KIDS_INTRO_ENDING_ONLY, hold_ms);
}

static void play_intro(int animation, int hold_ms) {
  const struct ui_kids_intro_host host = {.menu = menu, .allowed = intro_allowed,
    .menu_ready = menu_ready, .describe = describe_ending, .ended = finish_intro,
    .sound = intro_music ? handlers.intro_sound : NULL};
  opener_held = 0;
  ui_kids_intro_play(&host, animation, hold_ms);
}

static int intro_allowed(void) {
  return shelves_showing() && !ui_pin_showing() && !ui_pair_showing() &&
    !ui_kids_sheet_showing() && !ui_updating_showing() && !ui_learning_showing() &&
    !ui_install_hold_showing() && !ui_reset_running() && !ui_uninstall_showing();
}

static int menu_ready(void) {
  if (stale) refresh_content();
  if (ui_kids_intro_moving()) return 1;
  ui_kids_shelves_load_pictures();
  return !ui_kids_shelves_pictures_waiting();
}

static void describe_ending(struct ui_kids_ending *ending) {
  lv_area_t area;
  lv_obj_update_layout(menu);
  ui_kids_shelves_describe(ending);
  on_screen = 1;
  ui_kids_head_describe(&ending->head);
  ui_header_status_area(&area);
  place_corner(&ending->corners[0], &area);
  lv_obj_get_coords(hints, &area);
  place_corner(&ending->corners[1], &area);
}

static void place_corner(struct ui_kids_ending_corner *corner, const lv_area_t *area) {
  const float unit = (float)SCREEN_WIDTH / UI_DESIGN_WIDTH;
  *corner = (struct ui_kids_ending_corner){.x = (float)area->x1 / unit, .y = (float)area->y1 / unit,
    .width = (float)lv_area_get_width(area) / unit,
    .height = (float)lv_area_get_height(area) / unit};
}

static void finish_intro(void) {
  opener_held = 0;
  if (!shelves_showing()) return;
  const int cards_shown = on_screen;
  if (stale) refresh_content();
  if (!cards_shown) ui_kids_shelves_focus_playable();
}

static void refresh_content(void) {
  stale = 0;
  if (!on_screen) ui_kids_shelves_arrange();
  ui_kids_shelves_refresh();
  if (on_screen || !ui_kids_in_use()) return;
  ui_kids_shelves_focus_playable();
}

static void note_on_screen(void) {
  const int showing = shelves_showing();
  const int went_away = on_screen && !showing;
  if (!showing) on_screen = 0;
  else if (!ui_kids_intro_showing()) on_screen = 1;
  if (went_away && shown.phase == UI_KIDS_OPEN) refresh_content();
}

static void load_pictures(lv_timer_t *timer) {
  (void)timer;
  if (ui_kids_in_use()) show_hint();
  if (ui_kids_in_use()) ui_kids_exit_note(&leaving, ui_kids_where(), lv_tick_get());
  const int shelves_moved = message_in_head != shelves_showing();
  const int answer_over = answer_shown && !ui_kids_head_said();
  answer_shown = ui_kids_head_said();
  if (shown.phase == UI_KIDS_OPEN && (shelves_moved || answer_over)) show_bedtime_message();
  if (shown.phase == UI_KIDS_OPEN && stale && !shelves_showing()) refresh_content();
  note_on_screen();
  keep_still();
  if (ui_kids_intro_showing() || (!shelves_showing() && !prepares_still())) return;
  if (stale) refresh_content();
  ui_kids_shelves_load_pictures();
}

static int shelves_showing(void) {
  return shown.phase == UI_KIDS_OPEN && ui_kids_over_menu();
}

static int preview_showing(void) {
  return preview && !ui_kids_in_use() && lv_obj_is_visible(preview) && !ui_watching() &&
    !ui_game_playing();
}

static int row_offered(void) {
  return available && handlers.read_rules && rules.opens != UI_KIDS_OFF;
}

static int prepares_still(void) {
  return preview && row_offered() && !ui_kids_in_use() && !ui_game_playing() &&
    !ui_intro_playing();
}

static void keep_still(void) {
  if (!row_offered()) ui_kids_still_forget();
  if (!prepares_still()) return;
  if (lv_tick_elaps(peeked_at) >= PEEK_MS) peek();
  const int nothing = !peeked_closed() && ui_kids_shelves_empty();
  if (nothing) ui_kids_still_forget();
  else renew_still();
  const int silent = ui_kids_still_held() && still.phase != UI_KIDS_OPEN;
  ui_kids_still_say(nothing ? UI_KIDS_STILL_NOTHING
    : silent ? UI_KIDS_STILL_SILENT : UI_KIDS_STILL_OPENS);
}

static void renew_still(void) {
  const int closed = peeked_closed();
  if (stale || (!closed && ui_kids_shelves_pictures_waiting())) return;
  const struct still_scene wanted = {closed ? 0 : ui_kids_shelves_version(), peeked.phase,
    closed ? peeked.opens_at : 0, 0};
  if (same_scene(&still, &wanted) && (ui_kids_still_held() || still.failed)) return;
  still = wanted;
  still.failed = take_still();
}

static int peeked_closed(void) {
  return peeked.phase == UI_KIDS_BEDTIME || peeked.phase == UI_KIDS_NO_CLOCK;
}

static void peek(void) {
  peeked_at = lv_tick_get();
  peeked = (struct ui_kids_state){.phase = UI_KIDS_OPEN, .seconds_left = -1};
  if (handlers.peek) handlers.peek(&peeked);
}

static int same_scene(const struct still_scene *a, const struct still_scene *b) {
  return a->version == b->version && a->phase == b->phase && a->opens_at == b->opens_at;
}

static int take_still(void) {
  const int closed = still.phase != UI_KIDS_OPEN;
  lv_display_t *display = lv_obj_get_display(layer);
  lv_display_enable_invalidation(display, false);
  lv_obj_remove_flag(layer, LV_OBJ_FLAG_HIDDEN);
  lv_obj_remove_flag(shelves, LV_OBJ_FLAG_HIDDEN);
  lv_obj_add_flag(hints, LV_OBJ_FLAG_HIDDEN);
  ui_kids_shelves_ring(0);
  ui_kids_shelves_rest();
  if (closed) ui_kids_closed_show(&peeked);
  lv_obj_update_layout(layer);
  const int failed = ui_kids_still_take(layer, closed ? CLOSED_TINT : OPEN_TINT);
  if (closed) ui_kids_closed_hide();
  ui_kids_shelves_ring(1);
  lv_obj_remove_flag(hints, LV_OBJ_FLAG_HIDDEN);
  lv_obj_add_flag(layer, LV_OBJ_FLAG_HIDDEN);
  lv_display_enable_invalidation(display, true);
  lv_obj_invalidate(preview);
  return failed;
}

static void leave_open_menu(void) {
  ui_play_menu_sound("back");
  if (handlers.leave) handlers.leave();
  if (!ui_kids_in_use()) ui_show_kids_row();
}

static void show_hint(void) {
  if (buttons_asked && lv_tick_elaps(buttons_asked_at) >= BUTTONS_HINT_MS) buttons_asked = 0;
  const enum hint wanted = !shown.locked ? HINT_BACK
    : buttons_asked ? HINT_WHERE_BUTTONS_ARE : HINT_PARENTS;
  if (wanted == hint_shown) return;
  hint_shown = wanted;
  lv_obj_clean(hints);
  if (wanted == HINT_BACK) ui_key_hint(hints, "Back", "Main menu");
  else build_parents_hint(wanted == HINT_PARENTS ? "Parents" : buttons_hint);
}

static void build_parents_hint(const char *text) {
  lv_obj_t *row = lv_obj_create(hints);
  lv_obj_remove_style_all(row);
  lv_obj_set_size(row, LV_SIZE_CONTENT, LV_SIZE_CONTENT);
  lv_obj_set_flex_flow(row, LV_FLEX_FLOW_ROW);
  lv_obj_set_flex_align(row, LV_FLEX_ALIGN_START, LV_FLEX_ALIGN_CENTER, LV_FLEX_ALIGN_CENTER);
  lv_obj_set_style_pad_column(row, ui_px(9), 0);
  lv_obj_set_style_pad_ver(row, PARENTS_ROOM, 0);
  lv_obj_t *lock = ui_glyph_create(row, ui_px(22));
  lv_obj_set_style_text_color(lock, lv_color_hex(COLOUR_TEXT_2), 0);
  lv_obj_set_style_translate_y(lock, -ui_px(1), 0);
  ui_glyph_set(lock, UI_GLYPH_LOCK, 0);
  ui_text(row, ui_fonts.meta, COLOUR_TEXT_2, text);
}

static void note_menu_press(enum ui_key key) {
  if (key != UI_KEY_MENU || presses.repeated) return;
  buttons_asked = 1;
  buttons_asked_at = lv_tick_get();
  show_hint();
}

static void ask_to_leave(void) {
  if (handlers.leave_needs_pin && !handlers.leave_needs_pin()) {
    open_sheet_after_pin(1);
    return;
  }
  ui_pin_open(UI_PIN_LEAVE_KIDS, open_sheet_after_pin);
}

static void open_sheet_after_pin(int passed) {
  if (!passed || !ui_kids_in_use()) return;
  ui_kids_sheet_open(&shown, rules.bedtime.on, rules.opens);
}

static void act_on_sheet(enum ui_key key) {
  static const int minutes[] = {
    [UI_KIDS_CHOICE_QUARTER_HOUR] = 15, [UI_KIDS_CHOICE_HALF_HOUR] = 30,
    [UI_KIDS_CHOICE_HOUR] = 60,
  };
  const enum ui_kids_choice choice = ui_kids_sheet_handle_key(key);
  if (choice == UI_KIDS_CHOICE_NONE) return;
  if (choice == UI_KIDS_CHOICE_FULL_MENU) {
    if (handlers.leave) handlers.leave();
    return;
  }
  if (handlers.add_time) handlers.add_time(minutes[choice]);
}

static int episode_allowed(const struct ui_recording *recording) {
  const struct ui_watch_subject subject = {recording->blocked,
    ui_rating_checked(recording->rating), 0};
  return ui_kids_recording_refusal(&rules, ui_parental_current(), recording->title, subject) ==
    UI_KIDS_ALLOWED;
}

static struct ui_watch_subject channel_subject(int channel) {
  return (struct ui_watch_subject){ui_channel_blocked_at(channel),
    ui_rating_checked(ui_channel_rating_at(channel)), ui_channel_radio_at(channel)};
}
