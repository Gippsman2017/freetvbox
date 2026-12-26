#include <pthread.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include "cjson/cJSON.h"
#include "text_field.h"

static pthread_mutex_t state_lock = PTHREAD_MUTEX_INITIALIZER;
static struct ui_text_field shown;
static struct ui_text_fill waiting;
static int fill_waiting;

static cJSON *describe_json(const struct ui_text_field *field);
static int number_in(const cJSON *json, const char *name, double *value);

void text_field_publish(const struct ui_text_field *field) {
  pthread_mutex_lock(&state_lock);
  shown = *field;
  if (!shown.active) memset(shown.text, 0, sizeof shown.text);
  if (fill_waiting && (!shown.active || waiting.session != shown.session)) {
    memset(&waiting, 0, sizeof waiting);
    fill_waiting = 0;
  }
  pthread_mutex_unlock(&state_lock);
}

int text_field_describe(char *out, size_t size) {
  pthread_mutex_lock(&state_lock);
  cJSON *json = describe_json(&shown);
  pthread_mutex_unlock(&state_lock);
  char *text = json ? cJSON_PrintUnformatted(json) : NULL;
  cJSON_Delete(json);
  const int fits = text && strlen(text) + 2 <= size;
  if (fits) snprintf(out, size, "%s\n", text);
  if (text) memset(text, 0, strlen(text));
  free(text);
  return fits ? 0 : -1;
}

enum text_field_answer text_field_offer(const char *body) {
  cJSON *json = body ? cJSON_Parse(body) : NULL;
  const cJSON *text = cJSON_GetObjectItem(json, "text");
  const cJSON *submit = cJSON_GetObjectItem(json, "submit");
  double session = 0;
  const int submit_only = !text && cJSON_IsTrue(submit);
  const int valid = (cJSON_IsString(text) || submit_only) && number_in(json, "id", &session) &&
    (!submit || cJSON_IsBool(submit));
  if (!valid) {
    cJSON_Delete(json);
    return TEXT_FIELD_BAD;
  }
  enum text_field_answer answer = TEXT_FIELD_TAKEN;
  pthread_mutex_lock(&state_lock);
  if (!shown.active) answer = TEXT_FIELD_CLOSED;
  else if ((unsigned)session != shown.session) answer = TEXT_FIELD_STALE;
  else {
    const int submitted = cJSON_IsTrue(submit) || (fill_waiting && waiting.submit);
    const int keep_waiting_text = submit_only && fill_waiting;
    waiting.session = shown.session;
    waiting.submit = submitted;
    const char *typed = submit_only ? shown.text : text->valuestring;
    if (!keep_waiting_text) {
      text_field_clean(typed, shown.max_length, waiting.text, sizeof waiting.text);
    }
    fill_waiting = 1;
  }
  pthread_mutex_unlock(&state_lock);
  if (text) memset(text->valuestring, 0, strlen(text->valuestring));
  cJSON_Delete(json);
  return answer;
}

int text_field_take(struct ui_text_fill *fill) {
  pthread_mutex_lock(&state_lock);
  const int taken = fill_waiting;
  if (taken) *fill = waiting;
  memset(&waiting, 0, sizeof waiting);
  fill_waiting = 0;
  pthread_mutex_unlock(&state_lock);
  return taken;
}

void text_field_clean(const char *text, int max_length, char *out, size_t size) {
  const size_t limit = max_length > 0 && (size_t)max_length < size ? (size_t)max_length : size - 1;
  size_t used = 0;
  for (const unsigned char *at = (const unsigned char *)text; *at && used < limit; at++) {
    if (*at >= 0x20 && *at < 0x7f) out[used++] = (char)*at;
  }
  memset(out + used, 0, size - used);
}

const char *text_field_kind_name(enum ui_text_kind kind) {
  if (kind == UI_TEXT_PASSWORD) return "password";
  return kind == UI_TEXT_SEARCH ? "search" : "text";
}

static cJSON *describe_json(const struct ui_text_field *field) {
  cJSON *json = cJSON_CreateObject();
  if (!json) return NULL;
  cJSON_AddBoolToObject(json, "active", field->active);
  if (!field->active) return json;
  const int secret = field->kind == UI_TEXT_PASSWORD;
  cJSON_AddNumberToObject(json, "id", field->session);
  cJSON_AddStringToObject(json, "kind", text_field_kind_name(field->kind));
  cJSON_AddStringToObject(json, "label", field->label);
  cJSON_AddStringToObject(json, "done", field->done);
  cJSON_AddNumberToObject(json, "max", field->max_length);
  cJSON_AddStringToObject(json, "text", secret ? "" : field->text);
  cJSON_AddNumberToObject(json, "length", (double)strlen(field->text));
  return json;
}

static int number_in(const cJSON *json, const char *name, double *value) {
  const cJSON *item = cJSON_GetObjectItem(json, name);
  if (!cJSON_IsNumber(item) || item->valuedouble < 0) return 0;
  *value = item->valuedouble;
  return 1;
}
