#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/stat.h>
#include <unistd.h>
#include "licence_files.h"

const struct licence_file licence_files[] = {{"unused.txt", "", 0}};
const size_t licence_file_count = 1;

static int failures;

static void check(int condition, const char *what) {
  if (condition) return;
  printf("FAIL: %s\n", what);
  failures++;
}

static char *read_text(const char *path) {
  FILE *file = fopen(path, "rb");
  if (!file) return NULL;
  char *text = calloc(1, 4096);
  fread(text, 1, 4095, file);
  fclose(file);
  return text;
}

int main(void) {
  char directory[] = "/tmp/licence_files_test_XXXXXX";
  if (!mkdtemp(directory)) return 1;
  char target[256];
  snprintf(target, sizeof target, "%s/licences", directory);
  const struct licence_file files[] = {
    {"SOURCE-OFFER.txt", "Contact: test", 13},
    {"GPL-3.0.txt", "gpl text", 8},
  };

  check(licence_files_install(target, files, 2) == 2, "first install writes both files");
  check(licence_files_install(target, files, 2) == 0, "second install changes nothing");

  char path[300];
  snprintf(path, sizeof path, "%s/SOURCE-OFFER.txt", target);
  char *offer = read_text(path);
  check(offer && !strcmp(offer, "Contact: test"), "offer file holds its text");
  free(offer);

  FILE *changed = fopen(path, "wb");
  fputs("stale", changed);
  fclose(changed);
  check(licence_files_install(target, files, 2) == 1, "a changed file is rewritten");
  offer = read_text(path);
  check(offer && !strcmp(offer, "Contact: test"), "rewritten file holds its text");
  free(offer);

  check(licence_files_install("/proc/no/such/licences", files, 2) == LICENCE_FILES_FAILED,
    "an unwritable folder fails");

  char command[400];
  snprintf(command, sizeof command, "rm -rf '%s'", directory);
  system(command);
  if (failures) {
    printf("licence_files_test: %d failure%s\n", failures, failures == 1 ? "" : "s");
    return 1;
  }
  printf("licence_files_test: all passed\n");
  return 0;
}
