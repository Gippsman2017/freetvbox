#ifndef FREETVBOX_SENSORS_H
#define FREETVBOX_SENSORS_H

#include <stddef.h>
#include "ui.h"

typedef void (*sensors_read_signal_fn)(int *strength, int *quality, int count);

int sensors_start(sensors_read_signal_fn read_signal, int has_display);
void sensors_copy(struct ui_sensors *sensors);
void sensors_describe_json(char *out, size_t size);
int sensors_box_celsius_now(void);
void sensors_check_now(void);
int sensors_checking(void);

#endif
