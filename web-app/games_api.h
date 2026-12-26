#ifndef FREETVBOX_WEB_GAMES_API_H
#define FREETVBOX_WEB_GAMES_API_H

#include "http.h"

struct games_api_config {
  const char *games_dir;
  const char *disk_path;
};

void games_api_remove_stopped_uploads(const char *games_dir);
int games_api_route(int client, const struct http_request *request,
  const struct games_api_config *config);

#endif
