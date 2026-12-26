#include <ctype.h>
#include <stdio.h>
#include <string.h>
#include "installer_computer.h"

static int is_plain_name(const char *name);

int installer_computer_read(const char *path, char *name, size_t size) {
  name[0] = 0;
  FILE *file = fopen(path, "r");
  if (!file) return 0;
  const int read = fgets(name, (int)size, file) != NULL;
  fclose(file);
  name[strcspn(name, "\r\n")] = 0;
  if (read && is_plain_name(name)) return 1;
  name[0] = 0;
  return 0;
}

static int is_plain_name(const char *name) {
  if (!isalnum((unsigned char)name[0])) return 0;
  for (const char *at = name; *at; at++) {
    if (!isalnum((unsigned char)*at) && !strchr(" ._'()-", *at)) return 0;
  }
  return 1;
}
