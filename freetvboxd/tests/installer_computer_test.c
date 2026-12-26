#include <stdio.h>
#include <string.h>
#include <unistd.h>
#include "installer_computer.h"

static int failures;

static void check(const char *content, const char *expected) {
  char path[64];
  char name[48];
  snprintf(path, sizeof path, "/tmp/installer-computer-%d", (int)getpid());
  FILE *file = fopen(path, "w");
  fputs(content, file);
  fclose(file);
  const int read = installer_computer_read(path, name, sizeof name);
  unlink(path);
  if (!strcmp(name, expected) && read == (expected[0] != 0)) return;
  fprintf(stderr, "FAIL installer computer: \"%s\" gives \"%s\"\n", content, name);
  failures++;
}

int main(void) {
  char name[48];
  check("Lounge-iMac\n", "Lounge-iMac");
  check("Sam's PC (work)\n", "Sam's PC (work)");
  check("", "");
  check("\n", "");
  check("bad `name`\n", "");
  check(" leading\n", "");
  if (installer_computer_read("/tmp/no-such-file", name, sizeof name) || name[0]) failures++;
  if (!failures) printf("installer_computer_test passed\n");
  return failures != 0;
}
