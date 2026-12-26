#include <stdio.h>
#include <string.h>
#include <unistd.h>
#include "durable_file.h"
#include "release_abilities.h"

#define TEXT_SIZE 256
#define LINE_SIZE 64

const struct release_paths release_paths_on_box = {
  .abilities = "/root/freetvbox/update/abilities",
  .previous_version = "/tmp/sda1/freetvbox/update/previous/version",
  .previous_abilities = "/tmp/sda1/freetvbox/update/previous/abilities",
  .unsettled_boots = "/root/freetvbox/update/unsettled-boots",
  .trial = "/root/freetvbox/update/trial",
};

static int file_holds(const char *path, const char *text);

int release_abilities_write(const struct release_paths *paths, const char *version,
  int kids_menu) {
  char text[TEXT_SIZE];
  snprintf(text, sizeof text, "%s\n%s", version, kids_menu ? RELEASE_ABILITY_KIDS_MENU "\n" : "");
  if (file_holds(paths->abilities, text)) return 0;
  char temporary[DURABLE_FILE_TEMPORARY_LIMIT];
  FILE *file = durable_file_open(paths->abilities, temporary, sizeof temporary);
  if (!file) return 1;
  fputs(text, file);
  return durable_file_commit(file, temporary, paths->abilities) != 0;
}

int release_previous_lacks(const struct release_paths *paths, const char *ability) {
  if (access(paths->previous_version, F_OK)) return 0;
  FILE *file = fopen(paths->previous_abilities, "r");
  if (!file) return 1;
  char line[LINE_SIZE];
  int lacks = 1;
  if (!fgets(line, sizeof line, file)) line[0] = 0;
  while (lacks && fgets(line, sizeof line, file)) {
    line[strcspn(line, "\r\n")] = 0;
    lacks = strcmp(line, ability) != 0;
  }
  fclose(file);
  return lacks;
}

int release_trial_holds_kids_menu(const struct release_paths *paths) {
  return !access(paths->trial, F_OK) && release_previous_lacks(paths, RELEASE_ABILITY_KIDS_MENU);
}

int release_drop_short_boots(const struct release_paths *paths) {
  return !unlink(paths->unsettled_boots);
}

static int file_holds(const char *path, const char *text) {
  FILE *file = fopen(path, "r");
  if (!file) return 0;
  char held[TEXT_SIZE];
  const size_t size = fread(held, 1, sizeof held - 1, file);
  fclose(file);
  held[size] = 0;
  return !strcmp(held, text);
}
