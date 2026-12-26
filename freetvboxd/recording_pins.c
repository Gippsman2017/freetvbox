#include <ctype.h>
#include <string.h>
#include "recording_pins.h"

#define RECORDING_KEY "recording:"
#define SERIES_KEY "series:"

static void set_key(struct recording_pins *pins, const char *key, int pinned);
static int find_key(const struct recording_pins *pins, const char *key);
static void series_key(const char *title, char out[RECORDING_PIN_TEXT]);
static void recording_key(const char *uuid, char out[RECORDING_PIN_TEXT]);

void recording_pins_set_recording(struct recording_pins *pins, const char *uuid, int pinned) {
  char key[RECORDING_PIN_TEXT];
  recording_key(uuid, key);
  if (uuid[0]) set_key(pins, key, pinned);
}

void recording_pins_set_series(struct recording_pins *pins, const char *title, int pinned) {
  char key[RECORDING_PIN_TEXT];
  series_key(title, key);
  if (title[0]) set_key(pins, key, pinned);
}

int recording_pins_has_recording(const struct recording_pins *pins, const char *uuid) {
  char key[RECORDING_PIN_TEXT];
  recording_key(uuid, key);
  return find_key(pins, key) >= 0;
}

int recording_pins_has_series(const struct recording_pins *pins, const char *title) {
  char key[RECORDING_PIN_TEXT];
  series_key(title, key);
  return find_key(pins, key) >= 0;
}

void recording_pins_read(struct recording_pins *pins, FILE *file) {
  char line[RECORDING_PIN_TEXT + 2];
  pins->count = 0;
  while (fgets(line, sizeof line, file)) {
    line[strcspn(line, "\r\n")] = 0;
    const int known = !strncmp(line, RECORDING_KEY, strlen(RECORDING_KEY)) ||
      !strncmp(line, SERIES_KEY, strlen(SERIES_KEY));
    if (known) set_key(pins, line, 1);
  }
}

void recording_pins_write(const struct recording_pins *pins, FILE *file) {
  for (int i = 0; i < pins->count; i++) fprintf(file, "%s\n", pins->keys[i]);
}

static void set_key(struct recording_pins *pins, const char *key, int pinned) {
  const int at = find_key(pins, key);
  if ((at >= 0) == (pinned != 0)) return;
  const int leaving = pinned ? 0 : at;
  if (!pinned || pins->count == RECORDING_PIN_LIMIT) {
    memmove(pins->keys[leaving], pins->keys[leaving + 1],
      sizeof pins->keys[0] * (size_t)(pins->count - leaving - 1));
    pins->count--;
  }
  if (pinned) snprintf(pins->keys[pins->count++], RECORDING_PIN_TEXT, "%s", key);
}

static int find_key(const struct recording_pins *pins, const char *key) {
  for (int i = 0; i < pins->count; i++) if (!strcmp(pins->keys[i], key)) return i;
  return -1;
}

static void series_key(const char *title, char out[RECORDING_PIN_TEXT]) {
  snprintf(out, RECORDING_PIN_TEXT, SERIES_KEY "%s", title);
  for (char *at = out; *at; at++) *at = (char)tolower((unsigned char)*at);
}

static void recording_key(const char *uuid, char out[RECORDING_PIN_TEXT]) {
  snprintf(out, RECORDING_PIN_TEXT, RECORDING_KEY "%s", uuid);
}
