#include <math.h>
#include <stdio.h>
#include <string.h>
#include "../freetvboxd/recording_damage.h"
#include "finished.h"
#include "media.h"
#include "recordings_api.h"

#define LARGEST_NUMBER 1e15
#define TVHEADEND_KEEP_FOREVER 2147483647
#define FREETVBOXD_DELETED "/recordings/deleted/"
#define UUID_HEX 32

static const struct api_config *settings;

static int change_deleted(struct api_answer *answer, const char *method, const char *uuid,
  const char *suffix);
static cJSON *recording_json(const cJSON *entry);
static const char *string_of(const cJSON *object, const char *name);
static double number_of(const cJSON *object, const char *name);
static int valid_uuid(const char *text);

void recordings_api_configure(const struct api_config *config) {
  settings = config;
}

int recordings_api_list(struct api_answer *answer, int deleted) {
  cJSON *grid = deleted ? finished_deleted() : finished_recordings();
  if (!grid) return api_answer_fail(answer, 502, "No response from the TV service");
  cJSON *root = cJSON_CreateObject();
  cJSON *list = cJSON_AddArrayToObject(root, "recordings");
  const cJSON *entry;
  cJSON_ArrayForEach(entry, cJSON_GetObjectItem(grid, "entries")) {
    cJSON_AddItemToArray(list, recording_json(entry));
  }
  cJSON_Delete(grid);
  return api_answer_json(answer, 200, root);
}

int recordings_api_protect(struct api_answer *answer, const char *uuid, const char *body_text) {
  if (!valid_uuid(uuid)) return api_answer_fail(answer, 400, "Bad recording id");
  const int deleted = finished_in_deleted(uuid);
  if (deleted < 0) return api_answer_fail(answer, 502, "No response from the box");
  if (deleted) return api_answer_fail(answer, 404, "No recording with that id");
  cJSON *body = cJSON_Parse(body_text);
  const cJSON *wanted = cJSON_GetObjectItem(body, "protected");
  const int valid = cJSON_IsBool(wanted);
  const int protected = cJSON_IsTrue(wanted);
  cJSON_Delete(body);
  if (!valid) return api_answer_fail(answer, 400, "Send protected as true or false");
  char form[192];
  snprintf(form, sizeof form,
    "node=%%7B%%22uuid%%22%%3A%%22%s%%22%%2C%%22removal%%22%%3A%d%%7D", uuid,
    protected ? TVHEADEND_KEEP_FOREVER : 0);
  struct upstream_response saved;
  if (upstream_post_form(&settings->tvheadend, "/api/idnode/save", form, &saved)) {
    return api_answer_fail(answer, 502, "No response from the TV service");
  }
  const int status = saved.status;
  upstream_response_free(&saved);
  if (status != 200) {
    return api_answer_fail(answer, status == 404 ? 404 : 502, "The TV service could not change it");
  }
  cJSON *json = cJSON_CreateObject();
  cJSON_AddStringToObject(json, "uuid", uuid);
  cJSON_AddBoolToObject(json, "protected", protected);
  return api_answer_json(answer, 200, json);
}

int recordings_api_move_to_deleted(struct api_answer *answer, const char *uuid) {
  return change_deleted(answer, "POST", uuid, "");
}

int recordings_api_delete_now(struct api_answer *answer, const char *uuid) {
  return change_deleted(answer, "DELETE", uuid, "");
}

int recordings_api_restore(struct api_answer *answer, const char *uuid) {
  return change_deleted(answer, "POST", uuid, "/restore");
}

static int change_deleted(struct api_answer *answer, const char *method, const char *uuid,
  const char *suffix) {
  if (!valid_uuid(uuid)) return api_answer_fail(answer, 400, "Bad recording id");
  char path[96];
  snprintf(path, sizeof path, "%s%s%s", FREETVBOXD_DELETED, uuid, suffix);
  struct upstream_response response;
  const int failed = upstream_send(&settings->freetvboxd, method, path, NULL, NULL, &response);
  return api_answer_relay(answer, failed, &response);
}

static cJSON *recording_json(const cJSON *entry) {
  const int recorded_seconds = media_recorded_seconds(entry);
  cJSON *json = cJSON_CreateObject();
  cJSON_AddStringToObject(json, "uuid", string_of(entry, "uuid"));
  cJSON_AddStringToObject(json, "title", string_of(entry, "disp_title"));
  cJSON_AddStringToObject(json, "subtitle", string_of(entry, "disp_subtitle"));
  cJSON_AddStringToObject(json, "episode", string_of(entry, "episode_disp"));
  cJSON_AddStringToObject(json, "description", string_of(entry, "disp_description"));
  cJSON_AddStringToObject(json, "channel", string_of(entry, "channelname"));
  cJSON_AddNumberToObject(json, "start", number_of(entry, "start"));
  cJSON_AddNumberToObject(json, "stop", number_of(entry, "stop"));
  cJSON_AddNumberToObject(json, "duration", recorded_seconds);
  cJSON_AddNumberToObject(json, "size", number_of(entry, "filesize"));
  cJSON_AddNumberToObject(json, "errors", number_of(entry, "errors"));
  cJSON_AddNumberToObject(json, "data_errors", number_of(entry, "data_errors"));
  cJSON_AddBoolToObject(json, "damaged", recording_damaged(entry, recorded_seconds));
  cJSON_AddBoolToObject(json, "protected", number_of(entry, "removal") == TVHEADEND_KEEP_FOREVER);
  const cJSON *deleted_at = cJSON_GetObjectItem(entry, "deleted_at");
  if (deleted_at) cJSON_AddNumberToObject(json, "deleted_at", deleted_at->valuedouble);
  return json;
}

static const char *string_of(const cJSON *object, const char *name) {
  const cJSON *item = cJSON_GetObjectItem(object, name);
  return cJSON_IsString(item) ? item->valuestring : "";
}

static double number_of(const cJSON *object, const char *name) {
  const cJSON *item = cJSON_GetObjectItem(object, name);
  return cJSON_IsNumber(item) && fabs(item->valuedouble) <= LARGEST_NUMBER ? item->valuedouble : 0;
}

static int valid_uuid(const char *text) {
  return strlen(text) == UUID_HEX && strspn(text, "0123456789abcdef") == UUID_HEX;
}
