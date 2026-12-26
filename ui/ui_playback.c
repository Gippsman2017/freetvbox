#include <stdio.h>
#include "timeshift_rules.h"
#include "ui_disk_space.h"
#include "ui_playback.h"
#include "ui_playback_rules.h"
#include "ui_settings_rows.h"

#define NOTE_GAP ui_px(18)
#define NOTE_COUNT 3

enum skip_row { SKIP_ROW_BACK, SKIP_ROW_FORWARD };
enum live_pause_note { NOTE_SHORTENED, NOTE_REACH, NOTE_FREE_SPACE };

static const char *const skip_titles[UI_SKIP_ROWS] = {"Skip back", "Skip forward"};
static const char skip_note[] = "While you watch, press Left to skip back or Right to skip "
  "forward. This works in recordings and when live TV is behind.";
static const char shortened_note[] = "Up to 1 hour for now, because the disk is nearly full.";
static const char reach_note[] = "Live TV can go back this far, or to when you chose the channel.";
static const int hour_choices[UI_LIVE_PAUSE_CHOICES] = TIMESHIFT_HOUR_CHOICES;

static lv_obj_t *skip_rows[UI_SKIP_ROWS];
static lv_obj_t *hour_rows[UI_LIVE_PAUSE_CHOICES];
static lv_obj_t *notes[NOTE_COUNT];
static struct ui_playback_handlers handlers;
static int skip_lengths[UI_SKIP_ROWS] = {UI_SKIP_BACK_DEFAULT, UI_SKIP_FORWARD_DEFAULT};
static int chosen_hours = TIMESHIFT_DEFAULT_HOURS;
static int kept_hours = TIMESHIFT_DEFAULT_HOURS;

static int hours_row(int hours);
static void show_gigabytes(int row);
static void show_notes(void);

void ui_set_playback_handlers(const struct ui_playback_handlers *next) {
  handlers = *next;
}

void ui_set_skip_lengths(int back, int forward) {
  skip_lengths[SKIP_ROW_BACK] = ui_skip_choice(back, UI_SKIP_BACK_DEFAULT);
  skip_lengths[SKIP_ROW_FORWARD] = ui_skip_choice(forward, UI_SKIP_FORWARD_DEFAULT);
  ui_settings_refresh_status();
}

void ui_set_live_pause_hours(int hours) {
  chosen_hours = hour_choices[hours_row(hours)];
  kept_hours = chosen_hours;
  ui_settings_refresh_status();
}

void ui_set_live_pause_hours_kept(int hours) {
  if (kept_hours == hours) return;
  kept_hours = hours;
  ui_settings_refresh_status();
}

int ui_skip_back_seconds(void) {
  return skip_lengths[SKIP_ROW_BACK];
}

int ui_skip_forward_seconds(void) {
  return skip_lengths[SKIP_ROW_FORWARD];
}

const char *ui_skip_help(void) {
  static char text[UI_TEXT];
  ui_skip_help_text(ui_skip_back_seconds(), ui_skip_forward_seconds(), text, sizeof text);
  return text;
}

void ui_skip_length_create(lv_obj_t *page) {
  lv_obj_t *list = ui_settings_list(page, UI_SKIP_ROWS);
  for (int i = 0; i < UI_SKIP_ROWS; i++) {
    skip_rows[i] = ui_settings_row_create(list, skip_titles[i]);
  }
  ui_set_wrapped_text(ui_settings_note_create(page, UI_SKIP_ROWS), skip_note);
}

void ui_skip_length_refresh(int focused_row) {
  char text[UI_TEXT];
  for (int i = 0; i < UI_SKIP_ROWS; i++) {
    ui_skip_length_text(skip_lengths[i], text, sizeof text);
    ui_settings_row_set_value(skip_rows[i], text);
    ui_settings_row_focus(skip_rows[i], i == focused_row);
  }
}

void ui_skip_length_step(int row) {
  if (row < 0 || row >= UI_SKIP_ROWS) return;
  skip_lengths[row] = ui_skip_next(skip_lengths[row]);
  if (row == SKIP_ROW_BACK && handlers.set_skip_back) handlers.set_skip_back(skip_lengths[row]);
  if (row == SKIP_ROW_FORWARD && handlers.set_skip_forward) {
    handlers.set_skip_forward(skip_lengths[row]);
  }
}

const char *ui_skip_length_summary(void) {
  static char text[UI_TEXT];
  ui_skip_summary_text(ui_skip_back_seconds(), ui_skip_forward_seconds(), text, sizeof text);
  return text;
}

void ui_live_pause_create(lv_obj_t *page) {
  lv_obj_t *list = ui_settings_list(page, UI_LIVE_PAUSE_CHOICES);
  char title[UI_TEXT];
  for (int i = 0; i < UI_LIVE_PAUSE_CHOICES; i++) {
    ui_live_pause_length_text(hour_choices[i], title, sizeof title);
    hour_rows[i] = ui_settings_choice_create(list, title);
  }
  for (int i = 0; i < NOTE_COUNT; i++) {
    notes[i] = ui_settings_note_create(page, UI_LIVE_PAUSE_CHOICES);
  }
  lv_obj_set_style_text_color(notes[NOTE_SHORTENED], lv_color_hex(COLOUR_WARNING), 0);
  ui_set_wrapped_text(notes[NOTE_SHORTENED], shortened_note);
  ui_set_wrapped_text(notes[NOTE_REACH], reach_note);
}

void ui_live_pause_refresh(int focused_row) {
  for (int i = 0; i < UI_LIVE_PAUSE_CHOICES; i++) {
    show_gigabytes(i);
    ui_settings_row_mark_chosen(hour_rows[i], hour_choices[i] == chosen_hours);
    ui_settings_row_focus(hour_rows[i], i == focused_row);
  }
  if (focused_row >= 0) show_notes();
}

void ui_live_pause_choose(int row) {
  if (row < 0 || row >= UI_LIVE_PAUSE_CHOICES) return;
  ui_set_live_pause_hours(hour_choices[row]);
  if (handlers.set_live_pause_hours) handlers.set_live_pause_hours(chosen_hours);
}

int ui_live_pause_row(void) {
  return hours_row(chosen_hours);
}

const char *ui_live_pause_summary(void) {
  static char text[UI_TEXT];
  ui_live_pause_length_text(chosen_hours, text, sizeof text);
  return text;
}

static int hours_row(int hours) {
  for (int i = 0; i < UI_LIVE_PAUSE_CHOICES; i++) if (hour_choices[i] == hours) return i;
  return hours_row(TIMESHIFT_DEFAULT_HOURS);
}

static void show_gigabytes(int row) {
  const double rate = ui_hd_gb_per_hour(&ui_status_latest()->sensors);
  char text[UI_TEXT];
  snprintf(text, sizeof text, "About %dGB", ui_live_pause_gigabytes(hour_choices[row], rate));
  ui_settings_row_set_value(hour_rows[row], text);
}

static void show_notes(void) {
  if (kept_hours < chosen_hours) lv_obj_remove_flag(notes[NOTE_SHORTENED], LV_OBJ_FLAG_HIDDEN);
  else lv_obj_add_flag(notes[NOTE_SHORTENED], LV_OBJ_FLAG_HIDDEN);
  char free_space[UI_LONG_TEXT];
  ui_disk_space_describe(free_space, sizeof free_space);
  ui_set_wrapped_text(notes[NOTE_FREE_SPACE], free_space);
  int y = lv_obj_get_style_y(notes[NOTE_SHORTENED], 0);
  for (int i = 0; i < NOTE_COUNT; i++) {
    if (lv_obj_has_flag(notes[i], LV_OBJ_FLAG_HIDDEN)) continue;
    lv_obj_set_y(notes[i], y);
    lv_obj_update_layout(notes[i]);
    y += lv_obj_get_height(notes[i]) + NOTE_GAP;
  }
}
