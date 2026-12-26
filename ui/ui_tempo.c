#include <stdio.h>
#include "ui_internal.h"
#include "ui_tempo.h"

#define NORMAL_STEP 0

struct tempo_step {
  int percent;
  const char *text;
};

static const struct tempo_step steps[] = {
  {100, "Normal speed"}, {125, "1.25× speed"}, {150, "1.5× speed"}, {175, "1.75× speed"},
};

static void (*set_tempo)(int percent);
static int allowed;
static int step;

void ui_set_tempo_handler(void (*handler)(int percent)) {
  set_tempo = handler;
}

void ui_player_set_tempo_allowed(int next) {
  allowed = next != 0;
  if (!allowed) ui_player_end_tempo();
}

void ui_player_end_tempo(void) {
  if (step == NORMAL_STEP) return;
  step = NORMAL_STEP;
  set_tempo(steps[step].percent);
  ui_tempo_ended(steps[step].text);
}

int ui_tempo_offered(void) {
  return set_tempo != NULL;
}

void ui_tempo_start_recording(void) {
  step = NORMAL_STEP;
  allowed = 0;
}

const char *ui_tempo_press(void) {
  if (!set_tempo || !allowed) return NULL;
  step = (step + 1) % (int)(sizeof steps / sizeof steps[0]);
  set_tempo(steps[step].percent);
  return steps[step].text;
}

const char *ui_tempo_banner_detail(const char *channel, char *out, size_t size) {
  if (step == NORMAL_STEP) return channel;
  snprintf(out, size, "%s · %s", channel, steps[step].text);
  return out;
}
