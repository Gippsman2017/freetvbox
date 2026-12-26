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
  char path[] = "/tmp/settings-surround-sound-XXXXXX";
  const int descriptor = mkstemp(path);
  close(descriptor);
  write_settings(path, "clock=12\n");
  settings_load(path);
  expect(settings_surround_sound() == UI_SURROUND_AUTOMATIC,
    "a box with no saved choice uses Automatic");
  settings_set_surround_sound(UI_SURROUND_STEREO_ONLY);
  settings_load(path);
  expect(settings_surround_sound() == UI_SURROUND_STEREO_ONLY, "Stereo only is kept");
  expect(!settings_clock_24_hour(), "saving the choice keeps the clock");
  settings_set_surround_sound(UI_SURROUND_AUTOMATIC);
  settings_load(path);
  expect(settings_surround_sound() == UI_SURROUND_AUTOMATIC, "Automatic is kept");
  write_settings(path, "surround_sound=7\n");
  settings_load(path);
  expect(settings_surround_sound() == UI_SURROUND_AUTOMATIC,
    "an unknown saved choice falls back to Automatic");
  settings_set_surround_sound(-1);
  expect(settings_surround_sound() == UI_SURROUND_AUTOMATIC,
    "an unknown chosen value falls back to Automatic");
  durable_save_flush();
  unlink(path);
  if (failures) return 1;
  printf("settings surround sound tests passed\n");
  return 0;
}
