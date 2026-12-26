#include <stdlib.h>
#include <string.h>
#include "finished.h"
#include "upstream.h"

#define FINISHED_GRID "/api/dvr/entry/grid_finished?limit=2000&sort=start&dir=DESC"
#define DELETED_LIST "/recordings/deleted"

static struct api_config settings;

static cJSON *read_json(const struct upstream *target, const char *path);
static cJSON *read_grid(int want_deleted);
static const cJSON *deleted_entry(const cJSON *deleted, const char *uuid);
static int wanted(const cJSON *gone, int want_deleted);
static const char *uuid_of(const cJSON *entry);

void finished_configure(const struct api_config *config) {
  settings = *config;
}

cJSON *finished_recordings(void) {
  return read_grid(0);
}

cJSON *finished_deleted(void) {
  return read_grid(1);
}

int finished_in_deleted(const char *uuid) {
  cJSON *deleted = read_json(&settings.freetvboxd, DELETED_LIST);
  if (!deleted) return -1;
  const int found = deleted_entry(deleted, uuid) != NULL;
  cJSON_Delete(deleted);
  return found;
}

static cJSON *read_grid(int want_deleted) {
  cJSON *deleted = read_json(&settings.freetvboxd, DELETED_LIST);
  cJSON *grid = deleted ? read_json(&settings.tvheadend, FINISHED_GRID) : NULL;
  cJSON *entry = cJSON_GetArrayItem(cJSON_GetObjectItem(grid, "entries"), 0);
  while (entry) {
    cJSON *next = entry->next;
    const cJSON *gone = deleted_entry(deleted, uuid_of(entry));
    if (!wanted(gone, want_deleted)) {
      cJSON_Delete(cJSON_DetachItemViaPointer(cJSON_GetObjectItem(grid, "entries"), entry));
    } else if (gone) {
      cJSON_AddItemToObject(entry, "deleted_at",
        cJSON_Duplicate(cJSON_GetObjectItem(gone, "deleted_at"), 1));
    }
    entry = next;
  }
  cJSON_Delete(deleted);
  return grid;
}

static int wanted(const cJSON *gone, int want_deleted) {
  if (!want_deleted) return !gone;
  return gone && cJSON_IsTrue(cJSON_GetObjectItem(gone, "restorable"));
}

static const cJSON *deleted_entry(const cJSON *deleted, const char *uuid) {
  const cJSON *entry;
  cJSON_ArrayForEach(entry, cJSON_GetObjectItem(deleted, "recordings")) {
    if (!strcmp(uuid_of(entry), uuid)) return entry;
  }
  return NULL;
}

static const char *uuid_of(const cJSON *entry) {
  const cJSON *uuid = cJSON_GetObjectItem(entry, "uuid");
  return cJSON_IsString(uuid) ? uuid->valuestring : "";
}

static cJSON *read_json(const struct upstream *target, const char *path) {
  struct upstream_response response;
  if (upstream_get(target, path, &response)) return NULL;
  cJSON *json = response.status == 200 ? cJSON_Parse(response.body) : NULL;
  upstream_response_free(&response);
  return json;
}
