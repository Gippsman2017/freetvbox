#ifndef FREETVBOX_WEB_BACKUP_API_H
#define FREETVBOX_WEB_BACKUP_API_H

#include "api.h"
#include "http.h"

int backup_api_route(int client, const struct http_request *request,
  const struct api_config *config);

#endif
