#include <stdio.h>
#include <stdlib.h>
#include <string.h>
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
  char path[] = "/tmp/settings-film-XXXXXX";
  const int descriptor = mkstemp(path);
  close(descriptor);
  settings_load(path);
  struct film_choices choices = settings_film_choices();
  expect(!choices.sound_language[0] && !choices.subtitle_language[0] && !choices.sound_described,
    "no language at first");
  settings_set_film_choices(&(struct film_choices){"fre", "pt-BR", 1, 1, 1});
  settings_load(path);
  choices = settings_film_choices();
  expect(!strcmp(choices.sound_language, "fre") && choices.sound_described,
    "the language of the sound is kept");
  expect(!strcmp(choices.subtitle_language, "pt-BR"), "the language of the subtitles is kept");
  expect(choices.subtitle_hearing_impaired && choices.subtitle_inside, "the kind is kept");
  settings_set_film_choices(&(struct film_choices){.subtitle_language = "a\nb=1"});
  settings_load(path);
  choices = settings_film_choices();
  expect(!strcmp(choices.subtitle_language, "a") && !choices.sound_language[0],
    "a language of a file adds no line to the settings");
  unlink(path);
  durable_save_flush();
  if (failures) return 1;
  printf("settings film tests passed\n");
  return 0;
}
