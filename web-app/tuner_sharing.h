#ifndef FREETVBOX_WEB_TUNER_SHARING_H
#define FREETVBOX_WEB_TUNER_SHARING_H

#include "api.h"
#include "http.h"

void tuner_sharing_configure(const struct api_config *config);
int tuner_sharing_route(int client, const struct http_request *request);

#endif
