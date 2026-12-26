#ifndef FREETVBOX_CHANNEL_SCAN_WEAK_H
#define FREETVBOX_CHANNEL_SCAN_WEAK_H

#include <stdint.h>
#include "channel_scan_rules.h"

void weak_groups_load(const char *path);
int weak_groups_copy(struct ui_weak_group *out, int limit);
int weak_groups_find(uint32_t frequency_hz, struct ui_weak_group *out);
void weak_groups_note(uint32_t frequency_hz, const struct channel_scan_reading *reading,
  int checked_again, int64_t now);
void weak_groups_name(uint32_t frequency_hz, const char *name, const char *names, int channels);
void weak_groups_remove(uint32_t frequency_hz);

#endif
