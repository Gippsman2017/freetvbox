#ifndef FREETVBOX_WEB_GUIDE_API_H
#define FREETVBOX_WEB_GUIDE_API_H

#include "../freetvboxd/cjson/cJSON.h"
#include "api.h"
#include "api_answer.h"
#include "http.h"

#define GUIDE_API_TITLE_SIZE 256

struct tv_channel {
  int number;
  char uuid[40];
  char name[128];
  int radio;
  int hd;
};

void guide_api_configure(const struct api_config *config);
int guide_api_route(int client, const struct http_request *request);
int guide_api_answer(const struct http_request *request, struct api_answer *answer);
int guide_api_search(struct api_answer *answer, const char *title, int whole);
cJSON *guide_api_channels(void);
int guide_api_tv_channels(struct tv_channel *channels, int limit);

#endif
