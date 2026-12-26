#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <strings.h>
#include "mcp_actions.h"
#include "recordings_api.h"

#define ROW_LIMIT 2000
#define LIST_SECONDS 30

enum watched { WATCHED_NO, WATCHED_PART, WATCHED_YES };

struct recording {
  const cJSON *json;
  enum watched watched;
  int position_minutes;
};

struct show {
  const cJSON *newest;
  int count;
  int unwatched;
  double bytes;
};

struct library {
  struct recording rows[ROW_LIMIT];
  struct show shows[ROW_LIMIT];
  int count;
  int show_count;
};

struct media_rows {
  const cJSON *list;
  int offset;
};

static int read_recordings(struct mcp_call *call, int deleted, struct api_answer *answer);
static void collect(struct library *library, const struct mcp_call *call, const cJSON *recordings,
  const cJSON *states);
static void read_watched(struct recording *recording, const cJSON *states);
static void sort_rows(struct library *library, const char *order);
static void group_shows(struct library *library);
static cJSON *recording_row(const void *context, int index);
static cJSON *show_row(const void *context, int index);
static int newest_first(const void *a, const void *b);
static int oldest_first(const void *a, const void *b);
static int by_title(const void *a, const void *b);
static int largest_first(const void *a, const void *b);
static int compare(double a, double b);
static const cJSON *find_recording(const struct api_answer *answer, const char *uuid);
static int read_recording_id(struct mcp_call *call, const char **uuid);
static int list_places(struct mcp_call *call);
static int list_folder(struct mcp_call *call, const char *place);
static int refuse_folder(struct mcp_call *call, const struct api_answer *answer);
static cJSON *place_row(const void *context, int index);
static cJSON *entry_row(const void *context, int index);

int mcp_list_recordings(struct mcp_call *call) {
  const int deleted = mcp_switch(call, "in_deleted", 0);
  struct api_answer answer = {0, NULL};
  struct library *library = calloc(1, sizeof *library);
  int refused = library ? read_recordings(call, deleted, &answer) : mcp_refuse(call, "box_busy");
  if (!refused) {
    cJSON *states = mcp_peek_box(call, "/agent/recording-states");
    const int by_show = mcp_switch(call, "by_show", 0);
    collect(library, call, cJSON_GetObjectItemCaseSensitive(answer.json, "recordings"),
      cJSON_GetObjectItemCaseSensitive(states, "states"));
    sort_rows(library, mcp_text(call, "order"));
    if (by_show) group_shows(library);
    const struct mcp_page page = {by_show ? "shows" : "recordings",
      by_show ? library->show_count : library->count, 20, MCP_PAGE_BYTES,
      by_show ? show_row : recording_row, library};
    refused = mcp_add_page(call, &page);
    cJSON_Delete(states);
  }
  free(library);
  api_answer_free(&answer);
  return refused;
}

int mcp_change_recording(struct mcp_call *call) {
  const char *change = mcp_text(call, "change");
  const char *uuid = NULL;
  if (read_recording_id(call, &uuid)) return 1;
  if (!strcmp(change, "unprotect") && !call->agent->delete_allowed) {
    return mcp_refuse(call, "delete_not_allowed");
  }
  struct api_answer answer = {0, NULL};
  if (!strcmp(change, "restore")) recordings_api_restore(&answer, uuid);
  else {
    recordings_api_protect(&answer, uuid, !strcmp(change, "protect") ? "{\"protected\":true}"
      : "{\"protected\":false}");
  }
  int refused = 0;
  if (answer.status == 404) refused = mcp_refuse(call, "no_recording");
  else if (answer.status != 200) refused = mcp_recorder_silent(call, &answer) ||
    mcp_refuse_answer(call, &answer);
  if (!refused) {
    cJSON_AddStringToObject(call->output, "recording_id", uuid);
    cJSON_AddStringToObject(call->output, "result", !strcmp(change, "restore") ? "restored"
      : !strcmp(change, "protect") ? "protected" : "unprotected");
  }
  api_answer_free(&answer);
  return refused;
}

int mcp_delete_recording(struct mcp_call *call) {
  const char *uuid = NULL;
  if (read_recording_id(call, &uuid)) return 1;
  if (!call->agent->delete_allowed) return mcp_refuse(call, "delete_not_allowed");
  struct api_answer settings = {0, NULL};
  struct api_answer recordings = {0, NULL};
  struct api_answer moved = {0, NULL};
  int refused = mcp_ask_box(call, "GET", "/settings", NULL, MCP_BOX_SECONDS, &settings);
  if (!refused && !mcp_true_of(settings.json, "keep_deleted_recordings")) {
    refused = mcp_refuse(call, "delete_is_final");
  }
  if (!refused) refused = read_recordings(call, 0, &recordings);
  const cJSON *recording = refused ? NULL : find_recording(&recordings, uuid);
  if (!refused && !recording) refused = mcp_refuse(call, "no_recording");
  if (!refused && mcp_true_of(recording, "protected")) refused = mcp_refuse(call, "protected");
  if (!refused) refused = mcp_key_refused(call);
  if (!refused && !call->agent->delete_allowed) {
    refused = mcp_refuse(call, "delete_not_allowed");
  }
  if (!refused) {
    recordings_api_move_to_deleted(&moved, uuid);
    if (moved.status == 404) refused = mcp_refuse(call, "no_recording");
    else if (moved.status != 200) refused = mcp_refuse_answer(call, &moved);
  }
  if (!refused) {
    cJSON_AddTrueToObject(call->output, "moved");
    mcp_add_text(call->output, "title", mcp_string_of(recording, "title"), MCP_TITLE_CHARACTERS);
    cJSON_AddStringToObject(call->output, "restore_with", "change_recording");
  }
  api_answer_free(&settings);
  api_answer_free(&recordings);
  api_answer_free(&moved);
  return refused;
}

int mcp_list_own_media(struct mcp_call *call) {
  const char *place = mcp_text(call, "place");
  if (!place[0] && mcp_has(call, "path")) return mcp_refuse_field(call, "path", "needs place.");
  return place[0] ? list_folder(call, place) : list_places(call);
}

static int read_recordings(struct mcp_call *call, int deleted, struct api_answer *answer) {
  recordings_api_list(answer, deleted);
  return mcp_recorder_silent(call, answer);
}

static void collect(struct library *library, const struct mcp_call *call, const cJSON *recordings,
  const cJSON *states) {
  const char *text = mcp_text(call, "text");
  const int unwatched_only = mcp_switch(call, "unwatched_only", 0);
  const cJSON *json;
  cJSON_ArrayForEach(json, recordings) {
    if (library->count == ROW_LIMIT) return;
    const int found = mcp_contains(mcp_string_of(json, "title"), text) ||
      mcp_contains(mcp_string_of(json, "subtitle"), text) ||
      mcp_contains(mcp_string_of(json, "channel"), text);
    struct recording recording = {json, WATCHED_NO, 0};
    read_watched(&recording, states);
    if (!found || (unwatched_only && recording.watched == WATCHED_YES)) continue;
    library->rows[library->count++] = recording;
  }
}

static void read_watched(struct recording *recording, const cJSON *states) {
  const char *uuid = mcp_string_of(recording->json, "uuid");
  const cJSON *state;
  cJSON_ArrayForEach(state, states) {
    if (strcmp(mcp_string_of(state, "uuid"), uuid)) continue;
    const double position = mcp_number_of(state, "position_seconds");
    const char *word = mcp_string_of(state, "watched");
    const int whole = mcp_true_of(state, "watched") || !strcmp(word, "yes");
    recording->watched = whole ? WATCHED_YES : position > 0 ? WATCHED_PART : WATCHED_NO;
    recording->position_minutes = mcp_minutes(position);
    return;
  }
}

static void sort_rows(struct library *library, const char *order) {
  int (*rule)(const void *, const void *) = !strcmp(order, "oldest") ? oldest_first
    : !strcmp(order, "title") ? by_title : !strcmp(order, "largest") ? largest_first
    : newest_first;
  qsort(library->rows, (size_t)library->count, sizeof library->rows[0], rule);
}

static void group_shows(struct library *library) {
  for (int i = 0; i < library->count; i++) {
    const struct recording *row = &library->rows[i];
    const char *title = mcp_string_of(row->json, "title");
    int at = 0;
    while (at < library->show_count &&
      strcasecmp(mcp_string_of(library->shows[at].newest, "title"), title)) at++;
    struct show *show = &library->shows[at];
    if (at == library->show_count) {
      library->show_count++;
      show->newest = row->json;
    }
    if (mcp_number_of(row->json, "start") > mcp_number_of(show->newest, "start")) {
      show->newest = row->json;
    }
    show->count++;
    show->unwatched += row->watched != WATCHED_YES;
    show->bytes += mcp_number_of(row->json, "size");
  }
}

static cJSON *recording_row(const void *context, int index) {
  static const char *const watched[] = {"no", "part", "yes"};
  const struct recording *row = &((const struct library *)context)->rows[index];
  const cJSON *from = row->json;
  cJSON *json = cJSON_CreateObject();
  cJSON_AddStringToObject(json, "recording_id", mcp_string_of(from, "uuid"));
  mcp_add_text(json, "title", mcp_string_of(from, "title"), MCP_TITLE_CHARACTERS);
  mcp_add_text(json, "subtitle", mcp_string_of(from, "subtitle"), MCP_TITLE_CHARACTERS);
  mcp_add_text(json, "episode", mcp_string_of(from, "episode"), MCP_TITLE_CHARACTERS);
  mcp_add_text(json, "description", mcp_string_of(from, "description"), MCP_SYNOPSIS_CHARACTERS);
  mcp_add_text(json, "channel_name", mcp_string_of(from, "channel"), MCP_TITLE_CHARACTERS);
  mcp_add_time(json, "recorded", mcp_number_of(from, "start"));
  cJSON_AddNumberToObject(json, "minutes", mcp_minutes(mcp_number_of(from, "duration")));
  cJSON_AddNumberToObject(json, "size_gb", mcp_gigabytes(mcp_number_of(from, "size")));
  cJSON_AddStringToObject(json, "watched", watched[row->watched]);
  if (row->watched == WATCHED_PART) {
    cJSON_AddNumberToObject(json, "position_minutes", row->position_minutes);
  }
  mcp_add_true(json, "protected", mcp_true_of(from, "protected"));
  mcp_add_true(json, "damaged", mcp_true_of(from, "damaged"));
  return json;
}

static cJSON *show_row(const void *context, int index) {
  const struct show *show = &((const struct library *)context)->shows[index];
  cJSON *json = cJSON_CreateObject();
  mcp_add_text(json, "title", mcp_string_of(show->newest, "title"), MCP_TITLE_CHARACTERS);
  cJSON_AddNumberToObject(json, "count", show->count);
  cJSON_AddNumberToObject(json, "unwatched", show->unwatched);
  mcp_add_time(json, "newest", mcp_number_of(show->newest, "start"));
  cJSON_AddNumberToObject(json, "size_gb", mcp_gigabytes(show->bytes));
  return json;
}

static int newest_first(const void *a, const void *b) {
  return compare(mcp_number_of(((const struct recording *)b)->json, "start"),
    mcp_number_of(((const struct recording *)a)->json, "start"));
}

static int oldest_first(const void *a, const void *b) {
  return newest_first(b, a);
}

static int by_title(const void *a, const void *b) {
  const int order = strcasecmp(mcp_string_of(((const struct recording *)a)->json, "title"),
    mcp_string_of(((const struct recording *)b)->json, "title"));
  return order ? order : newest_first(a, b);
}

static int largest_first(const void *a, const void *b) {
  return compare(mcp_number_of(((const struct recording *)b)->json, "size"),
    mcp_number_of(((const struct recording *)a)->json, "size"));
}

static int compare(double a, double b) {
  return (a > b) - (a < b);
}

static const cJSON *find_recording(const struct api_answer *answer, const char *uuid) {
  const cJSON *recording;
  cJSON_ArrayForEach(recording, cJSON_GetObjectItemCaseSensitive(answer->json, "recordings")) {
    if (!strcmp(mcp_string_of(recording, "uuid"), uuid)) return recording;
  }
  return NULL;
}

static int read_recording_id(struct mcp_call *call, const char **uuid) {
  *uuid = mcp_text(call, "recording_id");
  if (mcp_is_uuid(*uuid)) return 0;
  return mcp_refuse_field(call, "recording_id", "must be a recording_id from list_recordings.");
}

static int list_places(struct mcp_call *call) {
  struct api_answer answer = {0, NULL};
  int refused = mcp_ask_box(call, "GET", "/media/places", NULL, LIST_SECONDS, &answer);
  if (!refused) {
    const struct media_rows rows = {cJSON_GetObjectItemCaseSensitive(answer.json, "places"), 0};
    const struct mcp_page page = {"places", cJSON_GetArraySize(rows.list), 50, MCP_PAGE_BYTES,
      place_row, &rows};
    refused = mcp_add_page(call, &page);
  }
  api_answer_free(&answer);
  return refused;
}

static int list_folder(struct mcp_call *call, const char *place) {
  struct api_answer answer = {0, NULL};
  const char *order = mcp_text(call, "order");
  int offset = 0;
  if (mcp_page_start(call, &offset)) return 1;
  cJSON *body = cJSON_CreateObject();
  cJSON_AddStringToObject(body, "place", place);
  cJSON_AddStringToObject(body, "path", mcp_text(call, "path"));
  cJSON_AddStringToObject(body, "order", order[0] ? order : "name");
  cJSON_AddNumberToObject(body, "offset", offset);
  cJSON_AddNumberToObject(body, "limit", mcp_whole(call, "limit", 50));
  if (mcp_try_box(call, "POST", "/media/list", body, LIST_SECONDS, &answer) != 200) {
    const int refused = refuse_folder(call, &answer);
    api_answer_free(&answer);
    return refused;
  }
  const struct media_rows rows = {cJSON_GetObjectItemCaseSensitive(answer.json, "entries"),
    offset};
  const struct mcp_page page = {"entries", mcp_whole_of(answer.json, "count"), 50,
    MCP_PAGE_BYTES, entry_row, &rows};
  const int refused = mcp_add_page(call, &page);
  mcp_add_true(call->output, "folder_cut_short", mcp_true_of(answer.json, "more"));
  api_answer_free(&answer);
  return refused;
}

static int refuse_folder(struct mcp_call *call, const struct api_answer *answer) {
  const char *word = mcp_string_of(answer->json, "error");
  if (!strcmp(word, "gone") || !strcmp(word, "not_found")) return mcp_refuse(call, "place_gone");
  if (!strcmp(word, "locked")) return mcp_refuse(call, "blocked");
  if (!strcmp(word, "unreadable")) {
    return mcp_refuse_with(call, "unreadable", "The box cannot read that folder.");
  }
  return mcp_refuse_answer(call, answer);
}

static cJSON *place_row(const void *context, int index) {
  const cJSON *place = cJSON_GetArrayItem(((const struct media_rows *)context)->list, index);
  cJSON *json = cJSON_CreateObject();
  cJSON_AddStringToObject(json, "place", mcp_string_of(place, "id"));
  mcp_add_text(json, "name", mcp_string_of(place, "name"), MCP_TITLE_CHARACTERS);
  cJSON_AddStringToObject(json, "kind", strcmp(mcp_string_of(place, "kind"), "usb")
    ? "home_server" : "usb");
  cJSON_AddBoolToObject(json, "readable", mcp_true_of(place, "readable"));
  return json;
}

static cJSON *entry_row(const void *context, int index) {
  const struct media_rows *rows = context;
  const cJSON *entry = cJSON_GetArrayItem(rows->list, index - rows->offset);
  const cJSON *progress = cJSON_GetObjectItemCaseSensitive(entry, "progress");
  const double bytes = mcp_number_of(entry, "bytes");
  const int finished = mcp_true_of(progress, "finished");
  const int minutes = mcp_minutes(mcp_number_of(progress, "position_seconds"));
  cJSON *json = cJSON_CreateObject();
  cJSON_AddStringToObject(json, "path", mcp_string_of(entry, "path"));
  mcp_add_text(json, "name", mcp_string_of(entry, "name"), MCP_TITLE_CHARACTERS);
  mcp_add_text(json, "kind", mcp_string_of(entry, "kind"), MCP_TITLE_CHARACTERS);
  if (bytes > 0) cJSON_AddNumberToObject(json, "size_gb", mcp_gigabytes(bytes));
  if (minutes && !finished) cJSON_AddNumberToObject(json, "position_minutes", minutes);
  mcp_add_true(json, "finished", finished);
  mcp_add_text(json, "cannot_play", mcp_string_of(progress, "refusal"), MCP_TITLE_CHARACTERS);
  return json;
}
