#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/stat.h>
#include <unistd.h>
#include "release_abilities.h"

static int failures;
static char folder[96];
static char files[5][160];

static void expect(int condition, const char *what);
static void write_file(const char *path, const char *text);
static int holds(const char *path, const char *text);

int main(void) {
  snprintf(folder, sizeof folder, "/tmp/release_abilities_test.%d", (int)getpid());
  mkdir(folder, 0755);
  static const char *const names[5] = {"abilities", "version", "previous-abilities", "unsettled",
    "trial"};
  for (int i = 0; i < 5; i++) snprintf(files[i], sizeof files[i], "%s/%s", folder, names[i]);
  const struct release_paths paths = {files[0], files[1], files[2], files[3], files[4]};
  expect(!release_abilities_write(&paths, "0.129.0", 1) &&
    holds(files[0], "0.129.0\nkids-menu\n"), "a release with the kids menu says so");
  expect(!release_abilities_write(&paths, "0.130.0", 0) && holds(files[0], "0.130.0\n"),
    "a release without it leaves only its version");
  expect(!release_previous_lacks(&paths, RELEASE_ABILITY_KIDS_MENU),
    "with no previous release there is nothing to hold back");
  write_file(files[1], "0.128.0\n");
  expect(release_previous_lacks(&paths, RELEASE_ABILITY_KIDS_MENU),
    "a previous release with no abilities file lacks the kids menu");
  expect(!release_trial_holds_kids_menu(&paths), "outside a trial the kids menu can be turned on");
  write_file(files[4], "0.129.0\n");
  expect(release_trial_holds_kids_menu(&paths),
    "in the trial of the first release with the kids menu it can't be turned on");
  write_file(files[2], "kids-menu\n");
  expect(release_previous_lacks(&paths, RELEASE_ABILITY_KIDS_MENU),
    "the first line is the version, never an ability");
  write_file(files[2], "0.129.0\nkids-menu\n");
  expect(!release_previous_lacks(&paths, RELEASE_ABILITY_KIDS_MENU),
    "a previous release that lists it has the kids menu");
  expect(!release_trial_holds_kids_menu(&paths), "a later trial does not hold it");
  write_file(files[3], "2\n");
  expect(release_drop_short_boots(&paths) && access(files[3], F_OK),
    "the count of short boots starts again");
  for (int i = 0; i < 5; i++) unlink(files[i]);
  rmdir(folder);
  if (failures) return 1;
  printf("release abilities: all tests passed\n");
  return 0;
}

static void write_file(const char *path, const char *text) {
  FILE *file = fopen(path, "w");
  if (!file) exit(2);
  fputs(text, file);
  fclose(file);
}

static int holds(const char *path, const char *text) {
  char held[128] = "";
  FILE *file = fopen(path, "r");
  if (!file) return 0;
  held[fread(held, 1, sizeof held - 1, file)] = 0;
  fclose(file);
  return !strcmp(held, text);
}

static void expect(int condition, const char *what) {
  if (condition) return;
  printf("FAIL release abilities: %s\n", what);
  failures++;
}
