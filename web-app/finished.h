#ifndef FREETVBOX_WEB_FINISHED_H
#define FREETVBOX_WEB_FINISHED_H

#include "../freetvboxd/cjson/cJSON.h"
#include "api.h"

void finished_configure(const struct api_config *config);
cJSON *finished_recordings(void);
cJSON *finished_deleted(void);
int finished_in_deleted(const char *uuid);

#endif
