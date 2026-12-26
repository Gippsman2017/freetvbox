#ifndef FREETVBOX_REMINDERS_H
#define FREETVBOX_REMINDERS_H

#include "ui.h"

#define REMINDER_GRACE_SECONDS 300

void reminders_load(const char *path);
int reminders_add(const struct ui_reminder *reminder);
int reminders_cancel(const struct ui_reminder *reminder);
int reminders_count(void);
int reminders_copy(struct ui_reminder *out, int limit);
unsigned reminders_generation(void);
int reminders_take_due(int64_t now, int can_show, struct ui_reminder *out);
int reminders_same(const struct ui_reminder *a, const struct ui_reminder *b);

#endif
