#include <errno.h>
#include <stdio.h>
#include <string.h>
#include <sys/socket.h>
#include "../freetvboxd/cjson/cJSON.h"
#include "../freetvboxd/pin_gate.h"
#include "api_answer.h"
#include "settings_lock_api.h"
#include "settings_unlocks.h"
#include "upstream.h"

#define LOCK_PATH "/settings-lock"
#define CHECK_PATH "/settings-lock/check"
#define PIN_DIGITS 4
#define DISCARD_LIMIT (1024 * 1024)

struct lock_state {
  int on;
  int wait_seconds;
  char pin_id[SETTINGS_UNLOCK_PIN_ID];
};

static const struct api_config *settings;

static int change_lock(int client, const char *method, const struct http_request *request,
  const char *token);
static const char *change_problem(const cJSON *body, int needs_new_pin);
static void change_text(char *text, size_t size, const char *pin, const char *old_pin);
static int ask_box(struct api_answer *answer, const char *method, const char *path,
  const char *body);
static int read_lock(struct lock_state *lock);
static void lock_from(const cJSON *json, struct lock_state *lock);
static int reply_lock(int client, const struct lock_state *lock, const struct http_request *request,
  const char *token);
static int open_to(const struct lock_state *lock, const struct http_request *request,
  const char *token);
static void discard_body(int client, const struct http_request *request);
static const char *string_of(const cJSON *object, const char *name);
static int valid_pin(const char *pin);
static void wipe_pin(const cJSON *body, const char *name);
static int fail(int client, int status, const char *message);

void settings_lock_api_configure(const struct api_config *config) {
  settings = config;
}

int settings_lock_api_state(int client, const struct http_request *request, const char *token) {
  struct lock_state lock;
  if (read_lock(&lock)) return fail(client, 502, "No response from the box");
  return reply_lock(client, &lock, request, token);
}

int settings_lock_api_set(int client, const struct http_request *request, const char *token) {
  return change_lock(client, "PUT", request, token);
}

int settings_lock_api_clear(int client, const struct http_request *request, const char *token) {
  return change_lock(client, "DELETE", request, token);
}

int settings_lock_api_unlock(int client, const struct http_request *request, const char *token) {
  cJSON *body = cJSON_Parse(request->body);
  const int valid = valid_pin(string_of(body, "pin"));
  char text[32] = "";
  if (valid) change_text(text, sizeof text, "", string_of(body, "pin"));
  wipe_pin(body, "pin");
  cJSON_Delete(body);
  if (!valid) return fail(client, 400, "Send a pin of 4 digits");
  struct api_answer answer = {0, NULL};
  const int status = ask_box(&answer, "POST", CHECK_PATH, text);
  memset(text, 0, sizeof text);
  if (status != 200) return api_answer_send(client, &answer);
  struct lock_state lock;
  lock_from(answer.json, &lock);
  api_answer_free(&answer);
  if (lock.on) settings_unlocks_add(token, request->visit.text, lock.pin_id, pin_gate_now());
  return reply_lock(client, &lock, request, token);
}

int settings_lock_api_relock(int client, const struct http_request *request, const char *token) {
  settings_unlocks_drop(token, request->visit.text);
  return settings_lock_api_state(client, request, token);
}

int settings_lock_api_refuses(int client, const struct http_request *request, const char *token) {
  struct lock_state lock;
  const int unread = read_lock(&lock);
  if (!unread && open_to(&lock, request, token)) {
    settings_unlocks_extend(token, request->visit.text, pin_gate_now());
    return 0;
  }
  discard_body(client, request);
  if (unread) return fail(client, 502, "No response from the box");
  struct api_answer answer = {0, NULL};
  api_answer_fail(&answer, 403, "Type the Settings PIN");
  cJSON_AddNumberToObject(answer.json, "wait_seconds", lock.wait_seconds);
  cJSON_AddTrueToObject(answer.json, "settings_locked");
  return api_answer_send(client, &answer);
}

int settings_lock_api_open(const struct http_request *request, const char *token) {
  struct lock_state lock;
  return !read_lock(&lock) && open_to(&lock, request, token);
}

static int change_lock(int client, const char *method, const struct http_request *request,
  const char *token) {
  const int sets = !strcmp(method, "PUT");
  cJSON *body = request->body[0] ? cJSON_Parse(request->body) : cJSON_CreateObject();
  const char *problem = change_problem(body, sets);
  char text[64] = "";
  if (!problem) {
    change_text(text, sizeof text, sets ? string_of(body, "pin") : "", string_of(body, "old_pin"));
  }
  wipe_pin(body, "pin");
  wipe_pin(body, "old_pin");
  cJSON_Delete(body);
  if (problem) return fail(client, 400, problem);
  struct api_answer answer = {0, NULL};
  const int status = ask_box(&answer, method, LOCK_PATH, text);
  memset(text, 0, sizeof text);
  if (status != 200) return api_answer_send(client, &answer);
  struct lock_state lock;
  lock_from(answer.json, &lock);
  api_answer_free(&answer);
  if (lock.on) settings_unlocks_add(token, request->visit.text, lock.pin_id, pin_gate_now());
  return reply_lock(client, &lock, request, token);
}

static const char *change_problem(const cJSON *body, int needs_new_pin) {
  if (!cJSON_IsObject(body)) return "Send a JSON object";
  if (needs_new_pin && !valid_pin(string_of(body, "pin"))) return "Send a pin of 4 digits";
  const cJSON *old_pin = cJSON_GetObjectItem(body, "old_pin");
  if (old_pin && !valid_pin(string_of(body, "old_pin"))) return "Send an old_pin of 4 digits";
  return NULL;
}

static void change_text(char *text, size_t size, const char *pin, const char *old_pin) {
  const char *between = *pin && *old_pin ? "," : "";
  snprintf(text, size, "{%s%s%s%s%s%s%s}", *pin ? "\"pin\":\"" : "", pin, *pin ? "\"" : "",
    between, *old_pin ? "\"old_pin\":\"" : "", old_pin, *old_pin ? "\"" : "");
}

static int ask_box(struct api_answer *answer, const char *method, const char *path,
  const char *body) {
  struct upstream_response response;
  const int failed = upstream_send(&settings->freetvboxd_control, method, path,
    body ? "application/json" : NULL, body, &response);
  return api_answer_relay(answer, failed, &response);
}

static int read_lock(struct lock_state *lock) {
  struct api_answer answer = {0, NULL};
  const int status = ask_box(&answer, "GET", LOCK_PATH, NULL);
  const int known = status == 200 && cJSON_IsBool(cJSON_GetObjectItem(answer.json, "on"));
  if (known) lock_from(answer.json, lock);
  api_answer_free(&answer);
  return known ? 0 : -1;
}

static void lock_from(const cJSON *json, struct lock_state *lock) {
  const cJSON *wait = cJSON_GetObjectItem(json, "wait_seconds");
  lock->on = cJSON_IsTrue(cJSON_GetObjectItem(json, "on"));
  lock->wait_seconds = cJSON_IsNumber(wait) ? wait->valueint : 0;
  snprintf(lock->pin_id, sizeof lock->pin_id, "%s", string_of(json, "pin_id"));
}

static int reply_lock(int client, const struct lock_state *lock, const struct http_request *request,
  const char *token) {
  cJSON *json = cJSON_CreateObject();
  cJSON_AddBoolToObject(json, "on", lock->on);
  cJSON_AddNumberToObject(json, "wait_seconds", lock->wait_seconds);
  cJSON_AddBoolToObject(json, "unlocked", open_to(lock, request, token));
  struct api_answer answer = {0, NULL};
  api_answer_json(&answer, 200, json);
  return api_answer_send(client, &answer);
}

static int open_to(const struct lock_state *lock, const struct http_request *request,
  const char *token) {
  return !lock->on ||
    settings_unlocks_held(token, request->visit.text, lock->pin_id, pin_gate_now());
}

static void discard_body(int client, const struct http_request *request) {
  char scratch[4096];
  long left = request->content_length - (long)request->body_size;
  if (left > DISCARD_LIMIT) return;
  while (left > 0) {
    const ssize_t got = recv(client, scratch, sizeof scratch, 0);
    if (got < 0 && errno == EINTR) continue;
    if (got <= 0) return;
    left -= got;
  }
}

static const char *string_of(const cJSON *object, const char *name) {
  const cJSON *item = cJSON_GetObjectItem(object, name);
  return cJSON_IsString(item) ? item->valuestring : "";
}

static int valid_pin(const char *pin) {
  return strlen(pin) == PIN_DIGITS && strspn(pin, "0123456789") == PIN_DIGITS;
}

static void wipe_pin(const cJSON *body, const char *name) {
  const cJSON *item = cJSON_GetObjectItem(body, name);
  if (cJSON_IsString(item)) memset(item->valuestring, 0, strlen(item->valuestring));
}

static int fail(int client, int status, const char *message) {
  http_reply_error(client, status, message);
  return status;
}
