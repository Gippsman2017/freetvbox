#ifndef FREETVBOX_GUIDE_GRAB_H
#define FREETVBOX_GUIDE_GRAB_H

#include <stddef.h>
#include <stdint.h>
#include "cjson/cJSON.h"

#define GUIDE_GRAB_TITLE "epggrab"
#define RECORDING_TITLE_PREFIX "DVR:"

int guide_grab_holds_every_tuner(const cJSON *subscriptions);
int subscriptions_record_on(const cJSON *subscriptions, uint32_t frequency_hz);
int subscriptions_recording_channel_on(const cJSON *subscriptions, uint32_t frequency_hz,
  char *channel, size_t size);
uint32_t subscriptions_grab_only_frequency(const cJSON *subscriptions);

#endif
