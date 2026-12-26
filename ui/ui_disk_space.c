#include <math.h>
#include <stdio.h>
#include "ui_disk_space.h"

#define FREE_GAP ui_px(18)
#define GB_PER_TB 1000

static const char purge_note[] = "When space runs low, recordings in Deleted go first, oldest to "
  "newest. Next, watched recordings go 7 days after watching. Protected recordings stay.";

static lv_obj_t *note_above;
static lv_obj_t *free_label;

static void delete_all(void);
static void delete_after_pin(int passed);
static void describe_total(double gigabytes, char *out, size_t size);
static long rounded_hours(double hours);

void ui_disk_space_create(lv_obj_t *page, lv_obj_t *note) {
  note_above = note;
  free_label = ui_text(page, ui_fonts.body, COLOUR_TEXT_2, "");
  lv_label_set_long_mode(free_label, LV_LABEL_LONG_MODE_WRAP);
  lv_obj_set_width(free_label, lv_obj_get_style_width(note, 0));
}

void ui_disk_space_refresh(void) {
  char text[UI_LONG_TEXT];
  ui_disk_space_describe(text, sizeof text);
  ui_set_wrapped_text(free_label, text);
  if (!text[0]) return;
  lv_obj_update_layout(note_above);
  lv_obj_set_pos(free_label, lv_obj_get_x(note_above),
    lv_obj_get_y(note_above) + lv_obj_get_height(note_above) + FREE_GAP);
}

void ui_disk_space_describe(char *out, size_t size) {
  const struct ui_status *status = ui_status_latest();
  out[0] = 0;
  if (status->disk_total_gb <= 0) return;
  char total[UI_TEXT];
  describe_total(status->disk_total_gb, total, sizeof total);
  snprintf(out, size, "%.0fGB free of %s. About %ld hours of HD recordings.",
    status->disk_free_gb, total,
    rounded_hours(status->disk_free_gb / ui_hd_gb_per_hour(&status->sensors)));
}

const char *ui_disk_space_summary(void) {
  static char text[UI_TEXT];
  const struct ui_status *status = ui_status_latest();
  if (status->disk_total_gb <= 0) return "";
  snprintf(text, sizeof text, "%.0fGB free", status->disk_free_gb);
  return text;
}

const char *ui_disk_space_note(void) {
  return purge_note;
}

void ui_disk_space_ask_delete_all(int keep_deleted) {
  const int count = ui_recordings_deletable_count();
  if (!count) return;
  const char *noun = count == 1 ? "recording" : "recordings";
  char detail[UI_LONG_TEXT];
  if (keep_deleted) {
    snprintf(detail, sizeof detail, "%d %s %s to Deleted. Protected ones stay.", count, noun,
      count == 1 ? "moves" : "move");
  } else {
    snprintf(detail, sizeof detail, "%d %s. Protected ones stay. This can’t be undone.", count,
      noun);
  }
  ui_confirm_show(&(struct ui_confirm){.title = "Delete all recordings?", .detail = detail,
    .action = "Delete all recordings", .confirmed = delete_all});
}

static void delete_all(void) {
  if (ui_settings_lock_on()) ui_pin_open(UI_PIN_DELETE_RECORDINGS, delete_after_pin);
  else ui_recordings_delete_all();
}

static void delete_after_pin(int passed) {
  if (passed) ui_recordings_delete_all();
}

static void describe_total(double gigabytes, char *out, size_t size) {
  const double terabytes = round(gigabytes / GB_PER_TB * 10) / 10;
  if (terabytes >= 1) snprintf(out, size, "%gTB", terabytes);
  else snprintf(out, size, "%.0fGB", gigabytes);
}

static long rounded_hours(double hours) {
  return hours < 100 ? lround(hours) : lround(hours / 10) * 10;
}
