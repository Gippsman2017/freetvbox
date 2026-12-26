#ifndef FREETVBOX_WEB_MEDIA_H
#define FREETVBOX_WEB_MEDIA_H

#include "../freetvboxd/cjson/cJSON.h"
#include "api.h"
#include "http.h"

void media_configure(const struct api_config *config);
int media_route(int client, const struct http_request *request);
int media_recorded_seconds(const cJSON *entry);
int media_reply_links(int client, const struct http_request *request);
void media_base_url(int client, const struct http_request *request, char *out, size_t size);
int media_parental_refusal(int client, const char *kind, const char *uuid);

#endif
