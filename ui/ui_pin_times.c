#include <stdio.h>
#include "ui_pin_times.h"
#include "ui_settings_rows.h"

#define TIME_TEXT 16
#define NOON 720

enum when_row { WHEN_ALWAYS, WHEN_SET_HOURS };
enum hours_row { HOURS_FROM, HOURS_UNTIL };

static const char *const when_titles[UI_PIN_WHEN_ROWS] = {"Always", "Between set hours"};
static const char *const hours_titles[UI_PIN_HOURS_ROWS] = {"From", "Until"};
static const char *const duration_titles[UI_UNLOCK_CHOICE_COUNT] = {
  "Until the programme ends", "15 minutes", "30 minutes", "1 hour", "2 hours", "3 hours",
};
static const int durations[UI_UNLOCK_CHOICE_COUNT] = UI_UNLOCK_CHOICES;
static const char when_note[] = "Outside the set hours, blocked channels and programmes play "
  "without the PIN. Settings stay locked.";
static const char no_clock_note[] = "The clock is not set, so the PIN is needed at all times.";

static lv_obj_t *when_rows[UI_PIN_WHEN_ROWS];
static lv_obj_t *hours_rows[UI_PIN_HOURS_ROWS];
static lv_obj_t *hours_note;
static lv_obj_t *duration_rows[UI_UNLOCK_CHOICE_COUNT];

static void show_hours(int focus);
static void describe_hours(char *out, size_t size);
static void time_text(int minute, char *out, size_t size);

void ui_pin_times_create(const struct ui_pin_times_pages *pages) {
  lv_obj_t *when_list = ui_settings_list(pages->when, UI_PIN_WHEN_ROWS);
  for (int i = 0; i < UI_PIN_WHEN_ROWS; i++) {
    when_rows[i] = ui_settings_choice_create(when_list, when_titles[i]);
  }
  ui_set_wrapped_text(ui_settings_note_create(pages->when, UI_PIN_WHEN_ROWS), when_note);
  lv_obj_t *hours_list = ui_settings_list(pages->hours, UI_PIN_HOURS_ROWS);
  for (int i = 0; i < UI_PIN_HOURS_ROWS; i++) {
    hours_rows[i] = ui_settings_row_create(hours_list, hours_titles[i]);
  }
  hours_note = ui_settings_note_create(pages->hours, UI_PIN_HOURS_ROWS);
  lv_obj_t *duration_list = ui_settings_list(pages->duration, UI_UNLOCK_CHOICE_COUNT);
  for (int i = 0; i < UI_UNLOCK_CHOICE_COUNT; i++) {
    duration_rows[i] = ui_settings_choice_create(duration_list, duration_titles[i]);
  }
}

void ui_pin_times_refresh(const struct ui_pin_times_focus *focus) {
  for (int i = 0; i < UI_PIN_WHEN_ROWS; i++) {
    ui_settings_row_mark_chosen(when_rows[i], i == ui_pin_when_row());
    ui_settings_row_focus(when_rows[i], i == focus->when);
  }
  show_hours(focus->hours);
  for (int i = 0; i < UI_UNLOCK_CHOICE_COUNT; i++) {
    ui_settings_row_mark_chosen(duration_rows[i], i == ui_unlock_duration_row());
    ui_settings_row_focus(duration_rows[i], i == focus->duration);
  }
}

const char *ui_pin_when_summary(void) {
  static char text[UI_TEXT];
  if (!ui_parental_current()->hours.limited) return when_titles[WHEN_ALWAYS];
  describe_hours(text, sizeof text);
  return text;
}

const char *ui_unlock_duration_summary(void) {
  return duration_titles[ui_unlock_duration_row()];
}

int ui_pin_when_row(void) {
  return ui_parental_current()->hours.limited ? WHEN_SET_HOURS : WHEN_ALWAYS;
}

int ui_unlock_duration_row(void) {
  for (int i = 0; i < UI_UNLOCK_CHOICE_COUNT; i++) {
    if (durations[i] == ui_parental_current()->unlock_minutes) return i;
  }
  return 0;
}

int ui_pin_when_choose(int row) {
  struct ui_pin_hours hours = ui_parental_current()->hours;
  hours.limited = row == WHEN_SET_HOURS;
  ui_settings_save_pin_hours(&hours);
  return hours.limited;
}

void ui_pin_hours_change(int row, int step) {
  struct ui_pin_hours hours = ui_parental_current()->hours;
  if (row == HOURS_FROM) hours.from = ui_pin_hours_step(hours.from, hours.until, step);
  else hours.until = ui_pin_hours_step(hours.until, hours.from, step);
  ui_settings_save_pin_hours(&hours);
}

void ui_unlock_duration_choose(int row) {
  if (row >= 0 && row < UI_UNLOCK_CHOICE_COUNT) ui_settings_save_unlock_minutes(durations[row]);
}

static void show_hours(int focus) {
  const struct ui_pin_hours *hours = &ui_parental_current()->hours;
  const int minutes[UI_PIN_HOURS_ROWS] = {hours->from, hours->until};
  for (int i = 0; i < UI_PIN_HOURS_ROWS; i++) {
    char at[TIME_TEXT];
    char value[TIME_TEXT + 16];
    time_text(minutes[i], at, sizeof at);
    snprintf(value, sizeof value, "\xe2\x80\xb9  %s  \xe2\x80\xba", at);
    ui_settings_row_set_value(hours_rows[i], value);
    ui_settings_row_focus(hours_rows[i], i == focus);
  }
  const int clock_known = ui_parental_clock_known();
  lv_obj_set_style_text_color(hours_note,
    lv_color_hex(clock_known ? COLOUR_TEXT_2 : COLOUR_WARNING), 0);
  if (!clock_known) {
    ui_set_wrapped_text(hours_note, no_clock_note);
    return;
  }
  char range[UI_TEXT];
  char note[UI_LONG_TEXT];
  describe_hours(range, sizeof range);
  snprintf(note, sizeof note, "The PIN is needed from %s. Each press changes the time by %d minutes.",
    range, UI_PIN_HOURS_STEP);
  ui_set_wrapped_text(hours_note, note);
}

static void describe_hours(char *out, size_t size) {
  char from[TIME_TEXT];
  char until[TIME_TEXT];
  time_text(ui_parental_current()->hours.from, from, sizeof from);
  time_text(ui_parental_current()->hours.until, until, sizeof until);
  snprintf(out, size, "%s until %s", from, until);
}

static void time_text(int minute, char *out, size_t size) {
  const int hour = minute / 60;
  if (ui_settings_clock_24_hour()) {
    snprintf(out, size, "%02d:%02d", hour, minute % 60);
    return;
  }
  snprintf(out, size, "%d:%02d%s", hour % 12 ? hour % 12 : 12, minute % 60,
    minute < NOON ? "am" : "pm");
}
