#include <stdio.h>
#include <stdlib.h>
#include "ui_playback_rules.h"

#define SECONDS_PER_MINUTE 60
#define MINUTES_PER_HOUR 60
#define LIVE_PAUSE_FILE_MINUTES 10

static const int choices[] = UI_SKIP_CHOICES;
static const int choice_count = sizeof choices / sizeof choices[0];

static int choice_index(int seconds);
static void short_text(int seconds, char *out, size_t size);

int ui_skip_choice(int seconds, int fallback) {
  return choice_index(seconds) < 0 ? fallback : seconds;
}

int ui_skip_next(int seconds) {
  return choices[(choice_index(seconds) + 1) % choice_count];
}

int ui_skip_ring_number(int seconds) {
  return seconds < SECONDS_PER_MINUTE ? seconds : 0;
}

void ui_skip_length_text(int seconds, char *out, size_t size) {
  if (seconds < SECONDS_PER_MINUTE) snprintf(out, size, "%d seconds", seconds);
  else snprintf(out, size, "%d minutes", seconds / SECONDS_PER_MINUTE);
}

void ui_skip_banner_text(int signed_seconds, char *out, size_t size) {
  const char *direction = signed_seconds < 0 ? "Back" : "Forward";
  const int seconds = abs(signed_seconds);
  if (seconds < SECONDS_PER_MINUTE) snprintf(out, size, "%s %ds", direction, seconds);
  else snprintf(out, size, "%s %d min", direction, seconds / SECONDS_PER_MINUTE);
}

void ui_skip_summary_text(int back, int forward, char *out, size_t size) {
  char back_text[16];
  char forward_text[16];
  short_text(back, back_text, sizeof back_text);
  short_text(forward, forward_text, sizeof forward_text);
  snprintf(out, size, "%s back, %s forward", back_text, forward_text);
}

void ui_skip_help_text(int back, int forward, char *out, size_t size) {
  char back_text[24];
  char forward_text[24];
  ui_skip_length_text(back, back_text, sizeof back_text);
  ui_skip_length_text(forward, forward_text, sizeof forward_text);
  snprintf(out, size, "Back %s, forward %s", back_text, forward_text);
}

void ui_live_pause_length_text(int hours, char *out, size_t size) {
  snprintf(out, size, "Up to %d hour%s", hours, hours == 1 ? "" : "s");
}

int ui_live_pause_gigabytes(int hours, double gigabytes_per_hour) {
  const int minutes = hours * MINUTES_PER_HOUR + LIVE_PAUSE_FILE_MINUTES;
  const double needed = gigabytes_per_hour * minutes / MINUTES_PER_HOUR;
  const int whole = (int)needed;
  return needed > whole ? whole + 1 : whole;
}

static int choice_index(int seconds) {
  for (int i = 0; i < choice_count; i++) {
    if (choices[i] == seconds) return i;
  }
  return -1;
}

static void short_text(int seconds, char *out, size_t size) {
  if (seconds < SECONDS_PER_MINUTE) snprintf(out, size, "%d s", seconds);
  else snprintf(out, size, "%d min", seconds / SECONDS_PER_MINUTE);
}
