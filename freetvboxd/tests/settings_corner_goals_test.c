#include <stdio.h>
#include <stdlib.h>
#include <unistd.h>
#include "durable_save.h"
#include "settings.h"

static int failures;

static void expect(int condition, const char *name) {
  if (condition) return;
  printf("FAIL %s\n", name);
  failures++;
}

static void write_settings(const char *path, const char *text) {
  durable_save_flush();
  FILE *file = fopen(path, "w");
  if (!file) return;
  fputs(text, file);
  fclose(file);
}

int main(void) {
  char path[] = "/tmp/settings-corner-goals-XXXXXX";
  const int descriptor = mkstemp(path);
  close(descriptor);
  write_settings(path, "clock=12\nscreensaver=1\n");
  settings_load(path);
  expect(settings_corner_goals() == UI_CORNER_GOALS_SOMETIMES,
    "a box with no saved choice shows goals Sometimes");
  settings_set_corner_goals(UI_CORNER_GOALS_OFF);
  settings_load(path);
  expect(settings_corner_goals() == UI_CORNER_GOALS_OFF, "Off is kept");
  settings_set_corner_goals(UI_CORNER_GOALS_OFTEN);
  settings_load(path);
  expect(settings_corner_goals() == UI_CORNER_GOALS_OFTEN, "Often is kept");
  settings_set_corner_goals(UI_CORNER_GOALS_RARELY);
  settings_load(path);
  expect(settings_corner_goals() == UI_CORNER_GOALS_RARELY, "Rarely is kept");
  expect(settings_screensaver(), "saving the choice keeps the screensaver on");
  write_settings(path, "screensaver_corner_goals=9\n");
  settings_load(path);
  expect(settings_corner_goals() == UI_CORNER_GOALS_SOMETIMES,
    "an unknown saved choice falls back to Sometimes");
  settings_set_corner_goals(-1);
  expect(settings_corner_goals() == UI_CORNER_GOALS_SOMETIMES,
    "an unknown chosen value falls back to Sometimes");
  durable_save_flush();
  unlink(path);
  if (failures) return 1;
  printf("settings corner goals tests passed\n");
  return 0;
}
