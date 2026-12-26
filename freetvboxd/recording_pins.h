#ifndef FREETVBOX_RECORDING_PINS_H
#define FREETVBOX_RECORDING_PINS_H

#include <stdio.h>
#include "ui.h"

#define RECORDING_PIN_LIMIT 128
#define RECORDING_PIN_TEXT (UI_LONG_TEXT + 16)

struct recording_pins {
  char keys[RECORDING_PIN_LIMIT][RECORDING_PIN_TEXT];
  int count;
};

void recording_pins_set_recording(struct recording_pins *pins, const char *uuid, int pinned);
void recording_pins_set_series(struct recording_pins *pins, const char *title, int pinned);
int recording_pins_has_recording(const struct recording_pins *pins, const char *uuid);
int recording_pins_has_series(const struct recording_pins *pins, const char *title);
void recording_pins_read(struct recording_pins *pins, FILE *file);
void recording_pins_write(const struct recording_pins *pins, FILE *file);

#endif
