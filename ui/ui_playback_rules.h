#ifndef FREETVBOX_UI_PLAYBACK_RULES_H
#define FREETVBOX_UI_PLAYBACK_RULES_H

#include <stddef.h>

#define UI_SKIP_CHOICES {10, 30, 120, 300}
#define UI_SKIP_BACK_DEFAULT 10
#define UI_SKIP_FORWARD_DEFAULT 30

int ui_skip_choice(int seconds, int fallback);
int ui_skip_next(int seconds);
int ui_skip_ring_number(int seconds);
void ui_skip_length_text(int seconds, char *out, size_t size);
void ui_skip_banner_text(int signed_seconds, char *out, size_t size);
void ui_skip_summary_text(int back, int forward, char *out, size_t size);
void ui_skip_help_text(int back, int forward, char *out, size_t size);
void ui_live_pause_length_text(int hours, char *out, size_t size);
int ui_live_pause_gigabytes(int hours, double gigabytes_per_hour);

#endif
