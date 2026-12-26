#ifndef FREETVBOX_WEB_API_ANSWER_H
#define FREETVBOX_WEB_API_ANSWER_H

#include "../freetvboxd/cjson/cJSON.h"
#include "upstream.h"

struct api_answer {
  int status;
  cJSON *json;
};

int api_answer_json(struct api_answer *answer, int status, cJSON *json);
int api_answer_fail(struct api_answer *answer, int status, const char *message);
int api_answer_relay(struct api_answer *answer, int failed, struct upstream_response *response);
int api_answer_send(int client, struct api_answer *answer);
void api_answer_free(struct api_answer *answer);

#endif
