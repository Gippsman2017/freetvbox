#include <stdio.h>
#include <string.h>
#include "ui_internal.h"
#include "ui_up_next_rules.h"

#define CARD_WIDTH ui_px(640)
#define CARD_PAD ui_px(32)
#define TEXT_WIDTH (CARD_WIDTH - 2 * CARD_PAD)
#define TICK_MS 100
#define COUNTDOWN_MS (UP_NEXT_COUNTDOWN_SECONDS * 1000)
#define BAR_HEIGHT ui_px(4)
#define BAR_STEPS 1000
#define LOCK_SIZE ui_px(20)
#define STATUS_GAP ui_px(10)

static lv_obj_t *tint;
static lv_obj_t *card;
static lv_obj_t *heading;
static lv_obj_t *title;
static lv_obj_t *episode;
static lv_obj_t *detail;
static lv_obj_t *bar;
static lv_obj_t *status;
static lv_obj_t *status_lock;
static lv_obj_t *status_text;
static lv_obj_t *hints;
static lv_timer_t *timer;
static char watching_uuid[UI_TEXT];
static char next_uuid[UI_TEXT];
static int armed;
static int last_position;
static int last_length;
static int shown;
static uint32_t shown_at;
static int counting;
static int locked;
static int elapsed_ms;
static int waited_ms;
static int automatic = 1;
static int played_in_row;
static int playing_all;
static int all_with_watched;
static char expected_uuid[UI_TEXT];

static int still_records(void);
static int offer_next(void);
static const struct ui_recording *next_episode(void);
static void build_card(void);
static lv_obj_t *single_line(const lv_font_t *font, uint32_t colour);
static void build_status(void);
static void offer(const struct ui_recording *next);
static void hide(void);
static void render(void);
static void render_text(const struct ui_recording *next);
static void render_countdown(void);
static void render_hints(void);
static void fit(lv_obj_t *label, const char *text);
static int next_locked(const struct ui_recording *next);
static void tick(lv_timer_t *unused);
static void wait_for_ok(void);
static void stop_timer(void);
static int covered(void);
static void play_next(void);
static int seconds_left(void);

void ui_up_next_create(lv_obj_t *screen) {
  tint = ui_modal_tint(screen);
  build_card();
}

void ui_set_play_next_episode(int enabled) {
  automatic = enabled != 0;
  ui_settings_set_play_next_episode(automatic);
}

void ui_up_next_play_all(const char *uuid, int include_watched) {
  playing_all = 1;
  all_with_watched = include_watched;
  snprintf(expected_uuid, sizeof expected_uuid, "%s", uuid);
}

void ui_up_next_watch(const char *uuid) {
  hide();
  if (strcmp(uuid, expected_uuid)) playing_all = 0;
  snprintf(watching_uuid, sizeof watching_uuid, "%s", uuid);
  armed = 1;
  last_position = 0;
  last_length = 0;
}

int ui_up_next_progress(int position_seconds, int length_seconds) {
  last_position = position_seconds;
  last_length = length_seconds;
  if (!watching_uuid[0] || shown) return 0;
  if (!armed) {
    armed = ui_up_next_rearmed(position_seconds, length_seconds);
    return 0;
  }
  return ui_up_next_at_end(position_seconds, length_seconds) && !still_records() && offer_next();
}

void ui_up_next_recording_ended(void) {
  const int offers = watching_uuid[0] && armed && !shown &&
    ui_up_next_ended_near(last_position, last_length);
  if (offers) offer_next();
}

static int still_records(void) {
  const struct ui_recording *current = ui_recordings_find(watching_uuid);
  return current && current->recording_now;
}

static int offer_next(void) {
  if (!ui_recordings_find(watching_uuid)) return 0;
  armed = 0;
  const struct ui_recording *next = next_episode();
  if (!next) return 0;
  offer(next);
  return 1;
}

int ui_up_next_holds_keys(void) {
  return shown && ui_key_guard_running(shown_at);
}

int ui_up_next_handle_key(enum ui_key key) {
  if (!shown) return 0;
  if (key == UI_KEY_OK || key == UI_KEY_PLAY_PAUSE) {
    play_next();
    return 1;
  }
  const int leaving = key == UI_KEY_EXIT || key == UI_KEY_MENU || key == UI_KEY_STOP ||
    key == UI_KEY_GUIDE;
  if (key == UI_KEY_BACK || leaving) hide();
  return !leaving;
}

void ui_up_next_note_key(void) {
  played_in_row = 0;
}

void ui_up_next_recordings_changed(void) {
  if (!shown) return;
  const struct ui_recording *next = next_episode();
  if (!next) {
    hide();
    return;
  }
  if (strcmp(next->uuid, next_uuid)) {
    offer(next);
    return;
  }
  locked = next_locked(next);
  if (locked) counting = 0;
  render();
}

int ui_up_next_showing(void) {
  return shown;
}

int ui_up_next_counting(void) {
  return shown && counting;
}

static const struct ui_recording *next_episode(void) {
  return ui_recordings_next_episode(watching_uuid, playing_all && all_with_watched);
}

static void build_card(void) {
  card = ui_card(tint, CARD_WIDTH, LV_SIZE_CONTENT);
  lv_obj_set_style_pad_all(card, CARD_PAD, 0);
  lv_obj_set_style_bg_color(card, lv_color_hex(COLOUR_SURFACE_2), 0);
  lv_obj_set_flex_flow(card, LV_FLEX_FLOW_COLUMN);
  lv_obj_set_style_pad_row(card, ui_px(6), 0);
  heading = ui_text(card, ui_fonts.meta, COLOUR_TEXT_3, "Next episode");
  title = single_line(ui_fonts.title, COLOUR_TEXT_1);
  episode = single_line(ui_fonts.body, COLOUR_TEXT_1);
  detail = single_line(ui_fonts.meta, COLOUR_TEXT_2);
  lv_obj_set_style_margin_bottom(detail, ui_px(14), 0);
  bar = lv_bar_create(card);
  lv_bar_set_range(bar, 0, BAR_STEPS);
  lv_obj_set_size(bar, TEXT_WIDTH, BAR_HEIGHT);
  lv_obj_set_style_bg_color(bar, lv_color_hex(COLOUR_TEXT_3), LV_PART_MAIN);
  lv_obj_set_style_bg_opa(bar, LV_OPA_30, LV_PART_MAIN);
  lv_obj_set_style_bg_color(bar, lv_color_hex(COLOUR_PRIMARY), LV_PART_INDICATOR);
  lv_obj_set_style_radius(bar, LV_RADIUS_CIRCLE, LV_PART_MAIN);
  lv_obj_set_style_radius(bar, LV_RADIUS_CIRCLE, LV_PART_INDICATOR);
  lv_obj_set_style_margin_top(bar, ui_px(4), 0);
  lv_obj_set_style_margin_bottom(bar, ui_px(4), 0);
  build_status();
  hints = ui_hint_bar(card, TEXT_WIDTH, 0);
  lv_obj_set_style_margin_top(hints, ui_px(14), 0);
  lv_obj_center(card);
}

static lv_obj_t *single_line(const lv_font_t *font, uint32_t colour) {
  lv_obj_t *label = ui_text(card, font, colour, "");
  lv_label_set_long_mode(label, LV_LABEL_LONG_MODE_CLIP);
  lv_obj_set_size(label, TEXT_WIDTH, lv_font_get_line_height(font));
  return label;
}

static void build_status(void) {
  status = lv_obj_create(card);
  lv_obj_remove_style_all(status);
  lv_obj_remove_flag(status, LV_OBJ_FLAG_SCROLLABLE);
  lv_obj_set_flex_flow(status, LV_FLEX_FLOW_ROW);
  lv_obj_set_flex_align(status, LV_FLEX_ALIGN_START, LV_FLEX_ALIGN_CENTER, LV_FLEX_ALIGN_CENTER);
  lv_obj_set_style_pad_column(status, STATUS_GAP, 0);
  lv_obj_set_size(status, LV_SIZE_CONTENT, lv_font_get_line_height(ui_fonts.body));
  status_lock = ui_glyph_create(status, LOCK_SIZE);
  lv_obj_set_style_text_color(status_lock, lv_color_hex(COLOUR_TEXT_2), 0);
  status_text = ui_text(status, ui_fonts.body, COLOUR_TEXT_1, "");
}

static void offer(const struct ui_recording *next) {
  stop_timer();
  ui_subtitles_close_sheet();
  snprintf(next_uuid, sizeof next_uuid, "%s", next->uuid);
  locked = next_locked(next);
  counting = ui_up_next_counts_down(automatic || playing_all, locked,
    playing_all ? 0 : played_in_row);
  elapsed_ms = 0;
  waited_ms = 0;
  if (!shown) shown_at = lv_tick_get();
  shown = 1;
  render();
  lv_obj_remove_flag(tint, LV_OBJ_FLAG_HIDDEN);
  timer = lv_timer_create(tick, TICK_MS, NULL);
}

static void hide(void) {
  stop_timer();
  shown = 0;
  counting = 0;
  next_uuid[0] = 0;
  if (tint) lv_obj_add_flag(tint, LV_OBJ_FLAG_HIDDEN);
}

static void render(void) {
  const struct ui_recording *next = ui_recordings_find(next_uuid);
  if (!next) return;
  render_text(next);
  render_countdown();
  render_hints();
}

static void render_text(const struct ui_recording *next) {
  struct ui_episode_text text;
  ui_recordings_describe_episode(next, &text);
  fit(title, next->title);
  fit(episode, text.episode);
  fit(detail, text.detail);
}

static void render_countdown(void) {
  if (counting) lv_obj_remove_flag(bar, LV_OBJ_FLAG_HIDDEN);
  else lv_obj_add_flag(bar, LV_OBJ_FLAG_HIDDEN);
  lv_bar_set_value(bar, elapsed_ms * BAR_STEPS / COUNTDOWN_MS, LV_ANIM_OFF);
  ui_glyph_set(status_lock, locked ? UI_GLYPH_LOCK : UI_GLYPH_NONE, 0);
  if (counting) {
    const int seconds = seconds_left();
    lv_label_set_text_fmt(status_text, "Playing in %d %s", seconds,
      seconds == 1 ? "second" : "seconds");
  } else {
    lv_label_set_text(status_text, locked ? "Needs the PIN to watch" : "");
  }
  if (counting || locked) lv_obj_remove_flag(status, LV_OBJ_FLAG_HIDDEN);
  else lv_obj_add_flag(status, LV_OBJ_FLAG_HIDDEN);
}

static void render_hints(void) {
  lv_obj_clean(hints);
  ui_key_hint(hints, "OK", counting ? "Play now" : "Play");
  ui_key_hint(hints, "Back", "Cancel");
}

static void fit(lv_obj_t *label, const char *text) {
  char fitted[UI_LONG_TEXT * 2 + 8];
  ui_text_fit(fitted, sizeof fitted, label, text, TEXT_WIDTH, 1);
  lv_label_set_text(label, fitted);
}

static int next_locked(const struct ui_recording *next) {
  const struct ui_watch_subject subject = {next->blocked, ui_rating_checked(next->rating), 0};
  char key[UI_UNLOCK_KEY_SIZE];
  snprintf(key, sizeof key, "recording:%.*s", (int)(sizeof key - 11), next->uuid);
  return ui_parental_lock_reason(subject, key) != UI_LOCK_NONE;
}

static void tick(lv_timer_t *unused) {
  (void)unused;
  if (!shown || covered()) return;
  if (!counting) {
    wait_for_ok();
    return;
  }
  elapsed_ms += TICK_MS;
  if (elapsed_ms < COUNTDOWN_MS) {
    render_countdown();
    return;
  }
  played_in_row++;
  play_next();
}

static void wait_for_ok(void) {
  if (!ui_recording_over()) return;
  waited_ms += TICK_MS;
  if (waited_ms < UP_NEXT_WAIT_SECONDS * 1000) return;
  hide();
  ui_leave_ended_recording();
}

static void stop_timer(void) {
  if (timer) lv_timer_delete(timer);
  timer = NULL;
}

static int covered(void) {
  return ui_help_showing() || ui_notice_shown() != UI_NOTICE_NONE || ui_sleep_sheet_open() ||
    ui_extra_time_showing() || ui_pin_showing() || ui_lock_screen_showing() ||
    ui_search_showing() || ui_subtitles_sheet_open() || ui_voice_showing_results();
}

static void play_next(void) {
  const int index = ui_recordings_index_of(next_uuid);
  const struct ui_recording *next = index < 0 ? NULL : ui_recordings_find(next_uuid);
  const int resumes = next && next->position_seconds > 0 && !next->watched;
  snprintf(expected_uuid, sizeof expected_uuid, "%s", next_uuid);
  hide();
  if (index < 0) return;
  ui_watch_recording(index, resumes ? UI_RECORDING_CONTINUE : UI_RECORDING_PLAY);
}

static int seconds_left(void) {
  return (COUNTDOWN_MS - elapsed_ms + 999) / 1000;
}
