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

int main(void) {
  char path[] = "/tmp/settings-sort-XXXXXX";
  const int descriptor = mkstemp(path);
  close(descriptor);
  settings_load(path);
  expect(settings_recordings_sort() == 0 && settings_games_sort() == 0, "sorts start at zero");
  settings_set_sorts(3, 5);
  settings_load(path);
  expect(settings_recordings_sort() == 3, "the Recordings sort is kept");
  expect(settings_games_sort() == 5, "the Your games sort is kept");
  settings_set_sorts(9, -1);
  expect(settings_recordings_sort() == 0 && settings_games_sort() == 0, "out of range sorts reset");
  unlink(path);
  durable_save_flush();
  if (failures) return 1;
  printf("settings sort tests passed\n");
  return 0;
}
