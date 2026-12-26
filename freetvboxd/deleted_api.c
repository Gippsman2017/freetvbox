#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include "deleted_api.h"
#include "recording_state.h"
#include "tvh.h"

#define LIST_PATH DELETED_API_PREFIX "deleted"
#define ANSWER_TEXT 128

static int remove_from_library(const char *uuid, int keep_deleted, char **json);
static int answer(int done, const char *word, const char *uuid, char **json);
static int refuse(int status, const char *message, char **json);

enum deleted_api_action deleted_api_action_of(const char *method, const char *path,
  char uuid[DELETED_API_UUID]) {
  uuid[0] = 0;
  const size_t length = strlen(LIST_PATH);
  if (strncmp(path, LIST_PATH, length)) return DELETED_API_NONE;
  const char *rest = path + length;
  if (*rest == ' ') return strcmp(method, "GET") ? DELETED_API_NONE : DELETED_API_LIST;
  const size_t digits = *rest == '/' ? strspn(rest + 1, "0123456789abcdef") : 0;
  if (digits != DELETED_API_UUID - 1) return DELETED_API_NONE;
  snprintf(uuid, DELETED_API_UUID, "%s", rest + 1);
  rest += 1 + digits;
  if (!strcmp(method, "POST") && *rest == ' ') return DELETED_API_MOVE;
  if (!strcmp(method, "POST") && !strncmp(rest, "/restore ", 9)) return DELETED_API_RESTORE;
  if (!strcmp(method, "DELETE") && *rest == ' ') return DELETED_API_DELETE_NOW;
  return DELETED_API_NONE;
}

int deleted_api_run(enum deleted_api_action action, const char *uuid, int keep_deleted,
  char **json) {
  *json = NULL;
  if (action == DELETED_API_LIST) {
    *json = recording_state_deleted_json();
    return *json ? 200 : refuse(503, "The list of deleted recordings is not ready", json);
  }
  if (action == DELETED_API_MOVE) return remove_from_library(uuid, keep_deleted, json);
  if (action == DELETED_API_RESTORE) {
    return answer(recording_state_restore(uuid), "restored", uuid, json);
  }
  if (action == DELETED_API_DELETE_NOW) {
    const int queued = recording_state_kept_in_deleted(uuid) &&
      recording_state_delete_now(uuid, "");
    return answer(queued, "deleted", uuid, json);
  }
  return refuse(404, "Use GET " LIST_PATH ", POST or DELETE " LIST_PATH "/<uuid>, or POST "
    LIST_PATH "/<uuid>/restore", json);
}

static int remove_from_library(const char *uuid, int keep_deleted, char **json) {
  struct tvh_finished recording;
  const enum tvh_finding finding = tvh_find_finished(uuid, &recording);
  if (finding == TVH_NO_ANSWER) return refuse(503, "No response from the TV service", json);
  if (finding != TVH_FOUND) return answer(0, "", uuid, json);
  if (!keep_deleted) {
    return answer(recording_state_delete_now(uuid, recording.path), "deleted", uuid, json);
  }
  return answer(recording_state_move_to_deleted(uuid, recording.path), "moved", uuid, json);
}

static int answer(int done, const char *word, const char *uuid, char **json) {
  if (!done) return refuse(404, "No recording with that id", json);
  *json = malloc(ANSWER_TEXT);
  if (*json) snprintf(*json, ANSWER_TEXT, "{\"%s\":\"%s\"}", word, uuid);
  return *json ? 200 : 503;
}

static int refuse(int status, const char *message, char **json) {
  const size_t size = strlen(message) + 16;
  *json = malloc(size);
  if (*json) snprintf(*json, size, "{\"error\":\"%s\"}", message);
  return status;
}
