#ifndef FREETVBOX_RECORDING_LIGHT_H
#define FREETVBOX_RECORDING_LIGHT_H

#include <stddef.h>

void recording_light_update(int recording, int standing_by);
void recording_light_led_experiment(const char *path, char *out, size_t size);

#endif
