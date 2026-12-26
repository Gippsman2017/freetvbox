#include <pthread.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <strings.h>
#include "agents_api.h"
#include "api_answer.h"

#define AGENTS_PATH "/agents"
#define AGENT_ID_HEX 16

static const struct api_config *settings;
static pthread_mutex_t add_lock = PTHREAD_MUTEX_INITIALIZER;

static int ask(struct api_answer *answer, const char *method, const char *path, const char *body);
static int name_taken(const cJSON *agents, const char *name);
static int refuse(struct api_answer *answer, int status, const char *code, const char *message);

void agents_api_configure(const struct api_config *config) {
  settings = config;
}

int agents_api_list(int client) {
  struct api_answer answer = {0, NULL};
  ask(&answer, "GET", AGENTS_PATH, NULL);
  return api_answer_send(client, &answer);
}

int agents_api_add(int client, const struct http_request *request) {
  struct api_answer answer = {0, NULL};
  cJSON *body = cJSON_Parse(request->body);
  const cJSON *name = cJSON_GetObjectItemCaseSensitive(body, "name");
  if (!cJSON_IsString(name)) refuse(&answer, 400, "bad_input", "Send a name");
  else {
    cJSON *forwarded = cJSON_CreateObject();
    cJSON_AddStringToObject(forwarded, "name", name->valuestring);
    char *text = cJSON_PrintUnformatted(forwarded);
    cJSON_Delete(forwarded);
    pthread_mutex_lock(&add_lock);
    const int listed = ask(&answer, "GET", AGENTS_PATH, NULL) == 200;
    if (listed && name_taken(answer.json, name->valuestring)) {
      refuse(&answer, 409, "name_taken", "Another key has this name");
    }
    else if (listed) ask(&answer, "POST", AGENTS_PATH, text);
    pthread_mutex_unlock(&add_lock);
    free(text);
  }
  cJSON_Delete(body);
  return api_answer_send(client, &answer);
}

int agents_api_remove(int client, const char *id) {
  struct api_answer answer = {0, NULL};
  char path[64];
  snprintf(path, sizeof path, AGENTS_PATH "/%s", id);
  const int shaped = strlen(id) == AGENT_ID_HEX && strspn(id, "0123456789abcdef") == AGENT_ID_HEX;
  if (shaped) ask(&answer, "DELETE", path, NULL);
  else refuse(&answer, 404, "no_agent", "No key with that id");
  return api_answer_send(client, &answer);
}

static int ask(struct api_answer *answer, const char *method, const char *path, const char *body) {
  struct upstream_response response;
  const int failed = upstream_send(&settings->freetvboxd, method, path,
    body ? "application/json" : NULL, body, &response);
  return api_answer_relay(answer, failed, &response);
}

static int name_taken(const cJSON *agents, const char *name) {
  const cJSON *agent;
  cJSON_ArrayForEach(agent, cJSON_GetObjectItemCaseSensitive(agents, "agents")) {
    const cJSON *known = cJSON_GetObjectItemCaseSensitive(agent, "name");
    if (cJSON_IsString(known) && !strcasecmp(known->valuestring, name)) return 1;
  }
  return 0;
}

static int refuse(struct api_answer *answer, int status, const char *code, const char *message) {
  api_answer_fail(answer, status, message);
  cJSON_AddStringToObject(answer->json, "code", code);
  return status;
}
