#ifndef FREETVBOX_GUIDE_EVENT_H
#define FREETVBOX_GUIDE_EVENT_H

#include <stdint.h>
#include "cjson/cJSON.h"

cJSON *guide_event_load(cJSON *(*get)(const char *path), uint32_t event_id);
const cJSON *guide_event_recording(const cJSON *upcoming, const cJSON *event);

#endif
