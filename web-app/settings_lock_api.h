#ifndef FREETVBOX_WEB_SETTINGS_LOCK_API_H
#define FREETVBOX_WEB_SETTINGS_LOCK_API_H

#include "api.h"
#include "http.h"

void settings_lock_api_configure(const struct api_config *config);
int settings_lock_api_state(int client, const struct http_request *request, const char *token);
int settings_lock_api_set(int client, const struct http_request *request, const char *token);
int settings_lock_api_clear(int client, const struct http_request *request, const char *token);
int settings_lock_api_unlock(int client, const struct http_request *request, const char *token);
int settings_lock_api_relock(int client, const struct http_request *request, const char *token);
int settings_lock_api_refuses(int client, const struct http_request *request, const char *token);
int settings_lock_api_open(const struct http_request *request, const char *token);

#endif
