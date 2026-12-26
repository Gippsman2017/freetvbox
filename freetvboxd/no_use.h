#ifndef FREETVBOX_NO_USE_H
#define FREETVBOX_NO_USE_H

#include <stdint.h>

#define NO_USE_WARNING_SECONDS 60
#define NO_USE_DEFAULT_MINUTES 240
#define NO_USE_CHOICES {0, 60, 120, 240}

enum no_use_phase {
  NO_USE_OFF,
  NO_USE_RUNNING,
  NO_USE_WARNING,
  NO_USE_DUE,
};

struct no_use {
  int minutes;
  int64_t last_use;
  int64_t held_since;
};

void no_use_start(struct no_use *clock, int minutes, int64_t now);
void no_use_note(struct no_use *clock, int64_t now);
void no_use_hold(struct no_use *clock, int held, int64_t now);
enum no_use_phase no_use_phase(const struct no_use *clock, int64_t now);
int no_use_seconds_left(const struct no_use *clock, int64_t now);
int no_use_choice(int minutes);

#endif
