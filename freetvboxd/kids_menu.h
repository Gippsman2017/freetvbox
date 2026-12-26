#ifndef FREETVBOX_KIDS_MENU_H
#define FREETVBOX_KIDS_MENU_H

#include "ui_kids_rules.h"

void kids_menu_load(const char *rules_path, const char *open_path);
int kids_menu_chosen(void);
void kids_menu_copy(struct ui_kids_rules *out);
void kids_menu_saved_copy(struct ui_kids_rules *out);
int kids_menu_locked(void);
int kids_menu_find(const struct ui_channel *channels, int channel_count,
  const struct ui_recording *recordings, int recording_count);
int kids_menu_locks_too_soon(const struct ui_kids_rules *wanted, int lists_read);
int kids_menu_replace(const struct ui_kids_rules *rules);
int kids_menu_forget_channel(const char *uuid);

void kids_menu_step(int enabled, const struct ui_kids_moment *moment, struct ui_kids_state *out);
void kids_menu_peek(const struct ui_kids_moment *moment, struct ui_kids_state *out);
void kids_menu_state(struct ui_kids_state *out);
int kids_menu_controls(void);
int kids_menu_open(void);
int kids_menu_leave(void);
int kids_menu_add_time(const struct ui_kids_moment *moment, int minutes);
int kids_menu_note_standby(void);
void kids_menu_note_key(int64_t monotonic);
int kids_menu_standby_due(int64_t monotonic);
int kids_menu_phone_refused(const char *channel_uuid, const char *title);

#endif
