#include <stdio.h>
#include <string.h>
#include <unistd.h>
#include "box_name.h"
#include "settings.h"
#include "ui_title_text.h"

#define NAME_FILE "/tmp/sda1/freetvbox/dlna-name"

static const char *name_file = NAME_FILE;

static int published_name_is(const char *name);
static int write_name(const char *name);

void box_name_use_file(const char *path) {
  name_file = path;
}

void box_name_title(char *out, size_t size) {
  const int custom = settings_menu_title() == UI_MENU_TITLE_CUSTOM;
  const char *name = settings_menu_title_name();
  snprintf(out, size, "%s", custom && name[0] ? name : UI_TITLE_FALLBACK_NAME);
}

void box_name_network(char *out, size_t size) {
  char title[UI_TITLE_TEXT_BYTES];
  box_name_title(title, sizeof title);
  ui_title_network_name(title, out, size);
}

int box_name_publish(void) {
  char name[UI_TITLE_TEXT_BYTES];
  box_name_network(name, sizeof name);
  if (published_name_is(name)) return 0;
  const int failed = write_name(name);
  printf("FREETVBOXD DLNA_NAME %s%s\n", name, failed ? " FAILED" : "");
  return failed ? -1 : 0;
}

static int published_name_is(const char *name) {
  FILE *file = fopen(name_file, "r");
  if (!file) return 0;
  char line[UI_TITLE_TEXT_BYTES + 2] = "";
  const int read = fgets(line, sizeof line, file) != NULL;
  fclose(file);
  line[strcspn(line, "\n")] = '\0';
  return read && !strcmp(line, name);
}

static int write_name(const char *name) {
  char temporary[256];
  snprintf(temporary, sizeof temporary, "%s.new", name_file);
  FILE *file = fopen(temporary, "w");
  if (!file) return -1;
  fprintf(file, "%s\n", name);
  const int failed = fflush(file) || fsync(fileno(file));
  if (fclose(file) || failed) return -1;
  return rename(temporary, name_file);
}
