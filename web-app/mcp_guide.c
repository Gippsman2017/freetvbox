#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include "guide_api.h"
#include "mcp_actions.h"
#include "mcp_guide.h"
#include "mcp_text.h"

#define GUIDE_PATH "/api/v1/guide"
#define EVENTS_PATH "/api/v1/guide/events/"
#define HOUR (60 * 60)
#define DAY (24 * HOUR)
#define GUIDE_DAYS 9
#define NOW_AND_NEXT_HOURS 6
#define CHANNEL_HOURS 4
#define EVENING_HOUR 18
#define MOMENT_TEXT 384
#define CHANNEL_LIMIT 200
#define EVENT_LIMIT 5000
#define UUID_HEX 32

struct guide_list {
  const cJSON *events;
  const cJSON *channels;
  const cJSON *favourites;
  const cJSON *rows[EVENT_LIMIT];
  int count;
  time_t at;
};

static int list_channels(struct mcp_call *call, const cJSON *guide, const cJSON *favourites,
  time_t at);
static int list_channel(struct mcp_call *call, const cJSON *guide, const char *uuid);
static cJSON *channel_row(const void *context, int index);
static cJSON *programme_row(const void *context, int index);
static cJSON *found_row(const void *context, int index);
static int channel_wanted(const struct mcp_call *call, const cJSON *channel,
  const cJSON *favourites);
static int is_favourite(const cJSON *favourites, const char *uuid);
static int describe_programme(struct mcp_call *call, const char *programme_id);
static int search_titles(struct mcp_call *call, const char *text);
static int read_span(struct mcp_call *call, time_t *from, time_t *to);
static int event_id_path(const cJSON *event, char *out, size_t size);

int mcp_whats_on(struct mcp_call *call) {
  struct mcp_time at = {call->now, 0, MCP_TIME_NOW};
  const char *wanted = mcp_text(call, "channel");
  if (mcp_clock_missing(call)) return 1;
  if (mcp_has(call, "at") && mcp_read_time(call, "at", &at)) return 1;
  if (mcp_has(call, "hours") && !wanted[0]) {
    return mcp_refuse_field(call, "hours", "needs channel.");
  }
  if (!wanted[0] && at.word == MCP_TIME_TOMORROW) {
    at.start = mcp_time_local_hour(call->now, 1, EVENING_HOUR);
  }
  if (at.start < call->now - DAY || at.start > call->now + GUIDE_DAYS * DAY) {
    return mcp_refuse(call, "outside_guide");
  }
  char uuid[UUID_HEX + 1] = "";
  if (wanted[0]) {
    cJSON *channels = guide_api_channels();
    const cJSON *channel = NULL;
    const int refused = channels ? mcp_take_channel(call, channels, &channel)
      : mcp_refuse(call, "recorder_silent");
    if (!refused) snprintf(uuid, sizeof uuid, "%s", mcp_string_of(channel, "uuid"));
    cJSON_Delete(channels);
    if (refused) return 1;
  }
  time_t to = at.start + NOW_AND_NEXT_HOURS * HOUR;
  if (uuid[0]) {
    to = at.stop && !mcp_has(call, "hours") ? at.stop
      : at.start + mcp_whole(call, "hours", CHANNEL_HOURS) * HOUR;
  }
  char query[64];
  snprintf(query, sizeof query, "from=%lld&to=%lld", (long long)at.start, (long long)to);
  struct api_answer guide = {0, NULL};
  int refused = mcp_ask_guide(call, "GET", GUIDE_PATH, query, NULL, &guide);
  if (!refused && guide.status != 200) refused = mcp_refuse(call, "outside_guide");
  if (!refused) {
    mcp_add_true(call->output, "cut_short", mcp_true_of(guide.json, "cut_short"));
  }
  if (!refused && at.word != MCP_TIME_NOW) mcp_add_time(call->output, "at", (double)at.start);
  if (!refused && uuid[0]) refused = list_channel(call, guide.json, uuid);
  else if (!refused) {
    cJSON *favourites = mcp_peek_box(call, "/favourites");
    refused = !favourites && mcp_switch(call, "favourites_only", 0) ? mcp_refuse(call, "box_busy")
      : list_channels(call, guide.json, favourites, at.start);
    cJSON_Delete(favourites);
  }
  api_answer_free(&guide);
  return refused;
}

int mcp_search_guide(struct mcp_call *call) {
  const char *text = mcp_text(call, "text");
  const char *programme_id = mcp_text(call, "programme_id");
  if (mcp_clock_missing(call)) return 1;
  if (!text[0] == !programme_id[0]) {
    return mcp_refuse_field(call, "text", "or programme_id is needed. Give one of them.");
  }
  return text[0] ? search_titles(call, text) : describe_programme(call, programme_id);
}

int mcp_take_channel(struct mcp_call *call, const cJSON *channels, const cJSON **found) {
  if (mcp_find_channel(call, channels, mcp_text(call, "channel"), found)) return 1;
  cJSON_AddItemToObject(call->output, "channel", mcp_channel_choice(*found));
  return 0;
}


int mcp_resolve_programme(struct mcp_call *call, const char *programme_id,
  struct mcp_programme *out) {
  memset(out, 0, sizeof *out);
  char uuid[UUID_HEX + 1];
  snprintf(uuid, sizeof uuid, "%s", programme_id);
  const char *start = strlen(programme_id) > UUID_HEX + 1 ? programme_id + UUID_HEX + 1 : "";
  const size_t digits = strspn(start, "0123456789");
  if (!mcp_is_uuid(uuid) || programme_id[UUID_HEX] != ':' || !digits || digits > 11 ||
    start[digits]) {
    return mcp_refuse_field(call, "programme_id",
      "must be a programme_id from whats_on or search_guide.");
  }
  char query[64];
  snprintf(query, sizeof query, "from=%s&to=%lld", start, atoll(start) + 1);
  struct api_answer guide = {0, NULL};
  if (mcp_ask_guide(call, "GET", GUIDE_PATH, query, NULL, &guide)) {
    api_answer_free(&guide);
    return 1;
  }
  const cJSON *event;
  cJSON_ArrayForEach(event, cJSON_GetObjectItemCaseSensitive(guide.json, "events")) {
    if (strcmp(mcp_string_of(event, "channel"), uuid)) continue;
    if ((long long)mcp_number_of(event, "start") != atoll(start)) continue;
    const cJSON *channel = mcp_channel_of(
      cJSON_GetObjectItemCaseSensitive(guide.json, "channels"), uuid);
    out->event = cJSON_Duplicate(event, 1);
    out->hd = !strcmp(mcp_string_of(channel, "definition"), "hd");
    out->radio = mcp_true_of(channel, "radio");
    snprintf(out->channel_name, sizeof out->channel_name, "%s", mcp_string_of(channel, "name"));
    break;
  }
  api_answer_free(&guide);
  return out->event ? 0 : mcp_refuse(call, "programme_moved");
}

cJSON *mcp_programme_json(const cJSON *event) {
  char id[UUID_HEX + 32];
  cJSON *json = cJSON_CreateObject();
  snprintf(id, sizeof id, "%s:%lld", mcp_string_of(event, "channel"),
    (long long)mcp_number_of(event, "start"));
  cJSON_AddStringToObject(json, "programme_id", id);
  mcp_add_text(json, "title", mcp_string_of(event, "title"), MCP_TITLE_CHARACTERS);
  mcp_add_text(json, "subtitle", mcp_string_of(event, "subtitle"), MCP_SYNOPSIS_CHARACTERS);
  mcp_add_time(json, "start", mcp_number_of(event, "start"));
  mcp_add_time(json, "stop", mcp_number_of(event, "stop"));
  const char *mark = mcp_string_of(event, "mark");
  cJSON_AddStringToObject(json, "booked", mark[0] ? mark : "no");
  if (mark[0]) {
    snprintf(id, sizeof id, "one:%s", mcp_string_of(event, "recording_uuid"));
    cJSON_AddStringToObject(json, "booking_id", id);
  }
  return json;
}

cJSON *mcp_channel_choice(const cJSON *channel) {
  cJSON *json = cJSON_CreateObject();
  cJSON_AddStringToObject(json, "channel", mcp_string_of(channel, "uuid"));
  cJSON_AddNumberToObject(json, "number", mcp_number_of(channel, "number"));
  mcp_add_text(json, "name", mcp_string_of(channel, "name"), MCP_TITLE_CHARACTERS);
  return json;
}

const cJSON *mcp_channel_of(const cJSON *channels, const char *uuid) {
  const cJSON *channel;
  cJSON_ArrayForEach(channel, channels) {
    if (!strcmp(mcp_string_of(channel, "uuid"), uuid)) return channel;
  }
  return NULL;
}

int mcp_read_time(struct mcp_call *call, const char *field, struct mcp_time *out) {
  const enum mcp_time_answer answer = mcp_time_read(mcp_text(call, field), call->now, out);
  if (answer == MCP_TIME_READ) return 0;
  if (answer != MCP_TIME_WRONG) return mcp_refuse(call, "no_such_time");
  return mcp_refuse_field(call, field, "must be a time such as 2026-12-24T20:30, "
    "2026-12-24T20:30+11:00, now, today, tonight or tomorrow.");
}

int mcp_read_moment(struct mcp_call *call, const char *field, int now_fits, time_t *out) {
  struct mcp_time read;
  const char *sent = mcp_text(call, field);
  const char *or_now = now_fits ? ", or now" : "";
  const enum mcp_time_answer answer = mcp_time_read(sent, call->now, &read);
  char rule[MOMENT_TEXT];
  if (answer == MCP_TIME_WRONG) {
    snprintf(rule, sizeof rule, "must be a time such as 2026-12-24T20:30 or "
      "2026-12-24T20:30+11:00%s.", or_now);
    return mcp_refuse_field(call, field, rule);
  }
  if (answer != MCP_TIME_READ) return mcp_refuse(call, "no_such_time");
  *out = read.start;
  if (read.word == MCP_TIME_EXACT || (now_fits && read.word == MCP_TIME_NOW)) return 0;
  const time_t midnight = read.stop ? read.stop : mcp_time_local_hour(call->now, 1, 0);
  char local[MCP_TIME_LOCAL_SIZE];
  mcp_time_local(midnight, local, sizeof local);
  snprintf(rule, sizeof rule, "cannot be \"%s\", because that is not one exact time. Ask the "
    "person for the time, then send it such as 2026-12-24T20:30%s. The end of that day is %s.",
    sent, or_now, local);
  return mcp_refuse_field(call, field, rule);
}

static int list_channels(struct mcp_call *call, const cJSON *guide, const cJSON *favourites,
  time_t at) {
  struct guide_list *list = calloc(1, sizeof *list);
  if (!list) return mcp_refuse(call, "box_busy");
  list->events = cJSON_GetObjectItemCaseSensitive(guide, "events");
  list->favourites = cJSON_GetObjectItemCaseSensitive(favourites, "channels");
  list->at = at;
  const cJSON *channel;
  cJSON_ArrayForEach(channel, cJSON_GetObjectItemCaseSensitive(guide, "channels")) {
    if (list->count == CHANNEL_LIMIT) break;
    if (channel_wanted(call, channel, list->favourites)) list->rows[list->count++] = channel;
  }
  const struct mcp_page page = {"channels", list->count, 50, MCP_PAGE_BYTES, channel_row, list};
  const int refused = mcp_add_page(call, &page);
  free(list);
  return refused;
}

static int list_channel(struct mcp_call *call, const cJSON *guide, const char *uuid) {
  struct guide_list *list = calloc(1, sizeof *list);
  if (!list) return mcp_refuse(call, "box_busy");
  const cJSON *event;
  cJSON_ArrayForEach(event, cJSON_GetObjectItemCaseSensitive(guide, "events")) {
    if (list->count == EVENT_LIMIT) break;
    if (!strcmp(mcp_string_of(event, "channel"), uuid)) list->rows[list->count++] = event;
  }
  const struct mcp_page page = {"programmes", list->count, 50, MCP_PAGE_BYTES, programme_row,
    list};
  const int refused = mcp_add_page(call, &page);
  free(list);
  return refused;
}

static cJSON *channel_row(const void *context, int index) {
  const struct guide_list *list = context;
  const cJSON *channel = list->rows[index];
  const char *uuid = mcp_string_of(channel, "uuid");
  cJSON *json = mcp_channel_choice(channel);
  mcp_add_true(json, "hd", !strcmp(mcp_string_of(channel, "definition"), "hd"));
  mcp_add_true(json, "radio", mcp_true_of(channel, "radio"));
  mcp_add_true(json, "hidden", mcp_true_of(channel, "hidden"));
  mcp_add_true(json, "favourite", is_favourite(list->favourites, uuid));
  const cJSON *now = NULL;
  const cJSON *next = NULL;
  const cJSON *event;
  cJSON_ArrayForEach(event, list->events) {
    if (strcmp(mcp_string_of(event, "channel"), uuid)) continue;
    if (mcp_number_of(event, "stop") <= (double)list->at) continue;
    if (mcp_number_of(event, "start") <= (double)list->at) now = event;
    else if (!next) next = event;
  }
  if (now) cJSON_AddItemToObject(json, "now", mcp_programme_json(now));
  if (next) cJSON_AddItemToObject(json, "next", mcp_programme_json(next));
  return json;
}

static cJSON *programme_row(const void *context, int index) {
  return mcp_programme_json(((const struct guide_list *)context)->rows[index]);
}

static cJSON *found_row(const void *context, int index) {
  const struct guide_list *list = context;
  const char *uuid = mcp_string_of(list->rows[index], "channel");
  cJSON *json = mcp_programme_json(list->rows[index]);
  cJSON_AddStringToObject(json, "channel", uuid);
  mcp_add_text(json, "channel_name", mcp_string_of(mcp_channel_of(list->channels, uuid), "name"),
    MCP_TITLE_CHARACTERS);
  return json;
}

static int channel_wanted(const struct mcp_call *call, const cJSON *channel,
  const cJSON *favourites) {
  const char *kind = mcp_text(call, "kind");
  const int radio = mcp_true_of(channel, "radio");
  if (strcmp(kind, "all") && radio != !strcmp(kind, "radio")) return 0;
  if (mcp_true_of(channel, "hidden") && !mcp_switch(call, "include_hidden", 0)) return 0;
  return !mcp_switch(call, "favourites_only", 0) ||
    is_favourite(favourites, mcp_string_of(channel, "uuid"));
}

static int is_favourite(const cJSON *favourites, const char *uuid) {
  return mcp_channel_of(favourites, uuid) != NULL;
}

static int describe_programme(struct mcp_call *call, const char *programme_id) {
  struct mcp_programme programme;
  if (mcp_resolve_programme(call, programme_id, &programme)) return 1;
  char path[64];
  struct api_answer answer = {0, NULL};
  int refused = event_id_path(programme.event, path, sizeof path) ? mcp_refuse(call,
    "programme_moved") : mcp_ask_guide(call, "GET", path, NULL, NULL, &answer);
  if (!refused && answer.status != 200) refused = mcp_refuse(call, "programme_moved");
  if (!refused) {
    const char *description = mcp_string_of(answer.json, "description");
    const char *summary = mcp_string_of(answer.json, "summary");
    cJSON *json = mcp_programme_json(answer.json);
    cJSON_AddStringToObject(json, "channel", mcp_string_of(answer.json, "channel"));
    mcp_add_text(json, "channel_name", mcp_string_of(answer.json, "channel_name"),
      MCP_TITLE_CHARACTERS);
    mcp_add_text(json, "episode", mcp_string_of(answer.json, "episode"), MCP_TITLE_CHARACTERS);
    mcp_add_lines(json, "description", description[0] ? description : summary,
      MCP_DESCRIPTION_CHARACTERS);
    cJSON *list = cJSON_AddArrayToObject(call->output, "programmes");
    cJSON_AddItemToArray(list, json);
  }
  api_answer_free(&answer);
  cJSON_Delete(programme.event);
  return refused;
}

static int search_titles(struct mcp_call *call, const char *text) {
  time_t from = 0;
  time_t to = 0;
  if (read_span(call, &from, &to)) return 1;
  struct api_answer guide = {0, NULL};
  if (mcp_search(call, text, 0, &guide)) {
    api_answer_free(&guide);
    return 1;
  }
  struct guide_list *list = calloc(1, sizeof *list);
  const cJSON *events = cJSON_GetObjectItemCaseSensitive(guide.json, "events");
  const cJSON *only = NULL;
  int refused = list ? 0 : mcp_refuse(call, "box_busy");
  if (!refused) list->channels = cJSON_GetObjectItemCaseSensitive(guide.json, "channels");
  if (!refused && mcp_has(call, "channel")) {
    refused = mcp_take_channel(call, list->channels, &only);
  }
  const cJSON *event;
  if (!refused) cJSON_ArrayForEach(event, events) {
    const cJSON *channel = mcp_channel_of(list->channels, mcp_string_of(event, "channel"));
    if (only ? channel != only : mcp_true_of(channel, "hidden")) continue;
    if (from && mcp_number_of(event, "stop") <= (double)from) continue;
    if (to && mcp_number_of(event, "start") >= (double)to) continue;
    if (list->count < EVENT_LIMIT) list->rows[list->count++] = event;
  }
  if (!refused) {
    const struct mcp_page page = {"programmes", list->count, 20, MCP_PAGE_BYTES, found_row, list};
    refused = mcp_add_page(call, &page);
  }
  if (!refused && mcp_true_of(guide.json, "cut_short")) {
    cJSON_AddTrueToObject(call->output, "cut_short");
    cJSON_AddStringToObject(call->output, "note",
      "Only the 60 earliest showings are listed. Search with a longer title.");
  }
  else if (!refused && !list->count) {
    cJSON_AddStringToObject(call->output, "note", "No showing in the guide. To record it when it "
      "appears, call record_programme with this title and scope \"when_shown\".");
  }
  free(list);
  api_answer_free(&guide);
  return refused;
}

int mcp_search(struct mcp_call *call, const char *text, int whole, struct api_answer *guide) {
  guide_api_search(guide, text, whole);
  if (mcp_recorder_silent(call, guide)) return 1;
  return guide->status == 200 ? 0 : mcp_refuse_answer(call, guide);
}

static int read_span(struct mcp_call *call, time_t *from, time_t *to) {
  struct mcp_time time = {0, 0, MCP_TIME_EXACT};
  if (mcp_has(call, "from")) {
    if (mcp_read_time(call, "from", &time)) return 1;
    *from = time.start;
  }
  if (mcp_has(call, "to")) {
    if (mcp_read_time(call, "to", &time)) return 1;
    *to = time.stop ? time.stop : time.start;
  }
  return *from && *to && *to <= *from ? mcp_refuse_field(call, "to", "must be after from.") : 0;
}

static int event_id_path(const cJSON *event, char *out, size_t size) {
  const double id = mcp_number_of(event, "id");
  snprintf(out, size, "%s%.0f", EVENTS_PATH, id);
  return id <= 0;
}
