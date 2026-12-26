#include <stdlib.h>
#include "api_answer.h"
#include "http.h"

int api_answer_json(struct api_answer *answer, int status, cJSON *json) {
  cJSON_Delete(answer->json);
  *answer = (struct api_answer){status, json};
  return status;
}

int api_answer_fail(struct api_answer *answer, int status, const char *message) {
  cJSON *json = cJSON_CreateObject();
  cJSON_AddStringToObject(json, "error", message);
  return api_answer_json(answer, status, json);
}

int api_answer_relay(struct api_answer *answer, int failed, struct upstream_response *response) {
  if (failed) return api_answer_fail(answer, 502, "No response from the box");
  const int status = response->status;
  cJSON *json = cJSON_Parse(response->body);
  upstream_response_free(response);
  if (cJSON_IsObject(json)) return api_answer_json(answer, status, json);
  cJSON_Delete(json);
  return api_answer_fail(answer, 502, "The box sent an unexpected reply");
}

int api_answer_send(int client, struct api_answer *answer) {
  char *text = cJSON_PrintUnformatted(answer->json);
  const int status = text ? answer->status : 503;
  if (text) http_reply_json(client, status, text);
  else http_reply_error(client, status, "Out of memory");
  free(text);
  api_answer_free(answer);
  return status;
}

void api_answer_free(struct api_answer *answer) {
  cJSON_Delete(answer->json);
  *answer = (struct api_answer){0, NULL};
}
