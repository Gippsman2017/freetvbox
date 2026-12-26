#include <string.h>
#include "ui_internal.h"

static struct ui_reminder reminders[UI_REMINDER_LIMIT];
static int reminder_count;
static ui_reminder_fn reminder_handler;

static int index_of(const struct ui_reminder *reminder);
static void add_local(const struct ui_reminder *reminder);
static void remove_local(const struct ui_reminder *reminder);

void ui_set_reminders(const struct ui_reminder *fresh, int count) {
  reminder_count = count < UI_REMINDER_LIMIT ? count : UI_REMINDER_LIMIT;
  memcpy(reminders, fresh, sizeof reminders[0] * (size_t)reminder_count);
  ui_guide_reminders_changed();
  ui_scheduled_reminders_changed();
}

void ui_set_reminder_handler(ui_reminder_fn handler) {
  reminder_handler = handler;
}

int ui_reminder_index(int channel_number, int64_t start, const char *title) {
  for (int i = 0; i < reminder_count; i++) {
    const struct ui_reminder *entry = &reminders[i];
    const int same = entry->channel_number == channel_number && entry->start == start &&
      !strcmp(entry->title, title);
    if (same) return i;
  }
  return -1;
}

int ui_reminder_count(void) {
  return reminder_count;
}

const struct ui_reminder *ui_reminder_at(int index) {
  return index >= 0 && index < reminder_count ? &reminders[index] : NULL;
}

void ui_request_reminder(enum ui_reminder_action action, const struct ui_reminder *reminder) {
  if (action == UI_REMINDER_ADD) add_local(reminder);
  else remove_local(reminder);
  if (reminder_handler) reminder_handler(action, reminder);
  ui_scheduled_reminders_changed();
}

static int index_of(const struct ui_reminder *reminder) {
  return ui_reminder_index(reminder->channel_number, reminder->start, reminder->title);
}

static void add_local(const struct ui_reminder *reminder) {
  if (index_of(reminder) >= 0 || reminder_count == UI_REMINDER_LIMIT) return;
  reminders[reminder_count++] = *reminder;
}

static void remove_local(const struct ui_reminder *reminder) {
  const int index = index_of(reminder);
  if (index < 0) return;
  memmove(&reminders[index], &reminders[index + 1],
    sizeof reminders[0] * (size_t)(reminder_count - index - 1));
  reminder_count--;
}
