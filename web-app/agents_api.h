#ifndef FREETVBOX_WEB_AGENTS_API_H
#define FREETVBOX_WEB_AGENTS_API_H

#include "api.h"
#include "http.h"

void agents_api_configure(const struct api_config *config);
int agents_api_list(int client);
int agents_api_add(int client, const struct http_request *request);
int agents_api_remove(int client, const char *id);

#endif
