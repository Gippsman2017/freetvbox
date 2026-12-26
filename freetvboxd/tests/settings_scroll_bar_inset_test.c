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
  char path[] = "/tmp/settings-scroll-bar-inset-XXXXXX";
  const int descriptor = mkstemp(path);
  close(descriptor);
  write_settings(path, "clock=12\nhide_scroll_bars=1\n");
  settings_load(path);
  expect(settings_scroll_bar_inset() == UI_SCROLL_BAR_INSET_DEFAULT,
    "a box with no saved choice shortens the bar by the default");
  settings_set_scroll_bar_inset(0);
  settings_load(path);
  expect(settings_scroll_bar_inset() == 0, "level with the rows is kept");
  settings_set_scroll_bar_inset(12);
  settings_load(path);
  expect(settings_scroll_bar_inset() == 12, "12 pixels shorter is kept");
  expect(settings_hide_scroll_bars(), "saving the choice keeps Hide scroll bars on");
  write_settings(path, "scroll_bar_inset=7\n");
  settings_load(path);
  expect(settings_scroll_bar_inset() == UI_SCROLL_BAR_INSET_DEFAULT,
    "an unknown saved value falls back to the default");
  settings_set_scroll_bar_inset(-2);
  expect(settings_scroll_bar_inset() == UI_SCROLL_BAR_INSET_DEFAULT,
    "an unknown chosen value falls back to the default");
  durable_save_flush();
  unlink(path);
  if (failures) return 1;
  printf("settings scroll bar inset tests passed\n");
  return 0;
}
