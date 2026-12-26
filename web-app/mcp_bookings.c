#include <math.h>
#include <pthread.h>
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <strings.h>
#include <unistd.h>
#include "api.h"
#include "control_api.h"
#include "guide_api.h"
#include "mcp_actions.h"
#include "mcp_guide.h"
#include "mcp_text.h"

#define NO_RADIO "must be on a TV channel. The box does not record radio."
#define SCHEDULED_PATH "/api/v1/scheduled"
#define BY_TIME_PATH "/schedule/by-time"
#define BOOKING_LIMIT 1000
#define CHOICE_LIMIT 10
#define TITLE_BYTES (60 * 4 + 16)
#define MINUTE 60
#define HOUR (60 * MINUTE)
#define DAY (24 * HOUR)
#define LONGEST_HOURS 12
#define DAYS_AHEAD 14
#define LOW_DISK_BYTES 10e9
#define CLASH_CHECK_MS 1000
#define NEW_RECORDING_ID "new"
#define ONE_PREFIX "one:"
#define SERIES_PREFIX "series:"
#define UUID_HEX 32
#define PATH_SIZE 96
#define LISTED_LIMIT 1024
#define SAME_START_SECONDS 120

enum title_match { TITLE_EQUAL, TITLE_STARTS, TITLE_HOLDS };

struct booking_list {
  const cJSON *rows[BOOKING_LIMIT];
  const cJSON *priority;
  int count;
};

struct booking {
  char uuid[UUID_HEX + 1];
  int series;
};

struct listed_recording {
  char uuid[UUID_HEX + 1];
  uint64_t programme;
  double start;
};

struct span {
  time_t start;
  time_t stop;
  char channel[UUID_HEX + 1];
  char channel_name[128];
};

static pthread_mutex_t listed_lock = PTHREAD_MUTEX_INITIALIZER;
static struct listed_recording listed[LISTED_LIMIT];
static int next_listed;

static void collect(struct booking_list *list, const cJSON *rows, const char *text);
static cJSON *recording_row(const void *context, int index);
static cJSON *series_row(const void *context, int index);
static cJSON *clash_row(const void *context, int index);
static cJSON *recording_json(const cJSON *row);
static cJSON *series_json(const cJSON *row, const cJSON *priority);
static int priority_of(const cJSON *priority, const char *uuid);
static void add_booking_id(cJSON *json, const char *name, const char *prefix, const char *uuid);
static int read_scheduled(struct mcp_call *call, struct api_answer *scheduled);
static const cJSON *row_of(const struct api_answer *scheduled, const char *list,
  const char *uuid);
static const cJSON *booking_row(const struct api_answer *scheduled, struct booking *booking);
static const cJSON *booked_again(const struct api_answer *scheduled, const char *uuid);
static void remember_listed(const struct api_answer *scheduled);
static struct listed_recording *listed_with(const char *uuid);
static uint64_t programme_of(const cJSON *row);
static int choose_showing(struct mcp_call *call, const char *title, struct mcp_programme *out);
static int pick_channel(struct mcp_call *call, const cJSON *guide, const cJSON **only);
static cJSON *showings_named(const struct mcp_call *call, const cJSON *guide, const char *title,
  const cJSON *only);
static int may_be_cut_off(const cJSON *guide, const cJSON *event, time_t now);
static int refuse_title(struct mcp_call *call, const char *title);
static int showing_wanted(const cJSON *channels, const cJSON *event, const cJSON *only);
static enum title_match compare_title(const cJSON *event, const char *title);
static cJSON *title_choices(const struct mcp_call *call, const cJSON *guide, const char *title,
  const cJSON *only, int *more);
static cJSON *title_choice(const cJSON *channels, const cJSON *event);
static int has_title(const cJSON *choices, const char *title);
static const cJSON *next_showing(const cJSON *showings, const cJSON *channels, time_t now);
static int is_hd(const cJSON *channels, const cJSON *event);
static cJSON *padding_json(const struct mcp_call *call);
static int book_once(struct mcp_call *call, const struct mcp_programme *programme);
static int book_series(struct mcp_call *call, const struct mcp_programme *programme);
static int book_when_shown(struct mcp_call *call, const char *title);
static int post_booking(struct mcp_call *call, const char *path, cJSON *body, int *already);
static const cJSON *find_series(const cJSON *rows, const char *title, const char *channel,
  int watch);
static cJSON *check_clash(const struct mcp_call *call, const cJSON *event);
static cJSON *series_clashes(const struct api_answer *scheduled, const char *uuid);
static int overlaps(const cJSON *a, const cJSON *b);
static void note_low_disk(struct mcp_call *call);
static int read_span(struct mcp_call *call, struct span *span);
static int read_tv_channel(struct mcp_call *call, struct span *span);
static cJSON *span_json(const struct mcp_call *call, const struct span *span);
static int span_refused(struct mcp_call *call, const struct span *span, const cJSON *check);
static int skips_refused(struct mcp_call *call, const cJSON *check);
static int read_booking(struct mcp_call *call, struct booking *out);
static int change_one(struct mcp_call *call, const struct booking *booking, const cJSON *row,
  struct api_answer *changed);
static int cancel_one(struct mcp_call *call, const char *uuid, const cJSON *row,
  struct api_answer *changed);
static int stop_one(struct mcp_call *call, const cJSON *row, struct api_answer *changed);
static int change_series(struct mcp_call *call, const char *uuid, struct api_answer *changed);

int mcp_list_bookings(struct mcp_call *call) {
  const char *show = mcp_text(call, "show");
  const char *text = mcp_text(call, "text");
  const int all = !show[0] || !strcmp(show, "all");
  if (mcp_clock_missing(call)) return 1;
  struct api_answer scheduled = {0, NULL};
  struct booking_list *list = calloc(1, sizeof *list);
  int refused = list ? read_scheduled(call, &scheduled) : mcp_refuse(call, "box_busy");
  const size_t bytes = all ? MCP_SMALL_PAGE_BYTES : MCP_PAGE_BYTES;
  static const struct {
    const char *name;
    const char *source;
    const char *total;
    cJSON *(*build)(const void *context, int index);
  } parts[] = {
    {"series", "series", "series_total", series_row},
    {"clashes", "clashes", "clashes_total", clash_row},
  };
  if (!refused) list->priority = cJSON_GetObjectItemCaseSensitive(scheduled.json, "priority");
  for (size_t i = 0; !refused && i < sizeof parts / sizeof parts[0]; i++) {
    if (!all && strcmp(show, parts[i].name)) continue;
    collect(list, cJSON_GetObjectItemCaseSensitive(scheduled.json, parts[i].source),
      i ? "" : text);
    const struct mcp_page page = {parts[i].name, list->count, 64, bytes, parts[i].build, list};
    mcp_add_whole(call, &page, parts[i].total);
  }
  if (!refused && (all || !strcmp(show, "recordings"))) {
    collect(list, cJSON_GetObjectItemCaseSensitive(scheduled.json, "recordings"), text);
    const struct mcp_page page = {"recordings", list->count, 20, bytes, recording_row, list};
    refused = mcp_add_page(call, &page);
  }
  free(list);
  api_answer_free(&scheduled);
  return refused;
}

int mcp_record_programme(struct mcp_call *call) {
  const char *programme_id = mcp_text(call, "programme_id");
  char title[TITLE_BYTES];
  const char *scope = mcp_text(call, "scope");
  const int when_shown = !strcmp(scope, "when_shown");
  mcp_text_clean(mcp_text(call, "title"), MCP_TITLE_CHARACTERS, MCP_TEXT_ONE_LINE, title,
    sizeof title);
  if (mcp_clock_missing(call)) return 1;
  if (mcp_has(call, "title") && mcp_text_length(title) < 2) {
    return mcp_refuse_field(call, "title", "needs at least 2 letters.");
  }
  if (!programme_id[0] == !title[0]) {
    return mcp_refuse_field(call, "programme_id", "or title is needed. Give one of them.");
  }
  if (mcp_has(call, "channel") && (!title[0] || when_shown)) {
    return mcp_refuse_field(call, "channel", "goes only with title, and not with scope "
      "when_shown.");
  }
  if (when_shown && !title[0]) return mcp_refuse_field(call, "scope", "when_shown needs title.");
  if (when_shown) return book_when_shown(call, title);
  struct mcp_programme programme;
  const int refused = title[0] ? choose_showing(call, title, &programme)
    : mcp_resolve_programme(call, programme_id, &programme);
  if (refused) return 1;
  const time_t start = mcp_time_of(programme.event, "start");
  const time_t stop = mcp_time_of(programme.event, "stop");
  const int failed = programme.radio ? mcp_refuse_field(call, "programme_id", NO_RADIO)
    : stop <= call->now ? mcp_refuse(call, "already_aired")
    : !strcmp(scope, "series") ? book_series(call, &programme) : book_once(call, &programme);
  if (!failed) {
    mcp_add_true(call->output, "already_started", start <= call->now);
    note_low_disk(call);
  }
  cJSON_Delete(programme.event);
  return failed;
}

int mcp_record_time_span(struct mcp_call *call) {
  struct span span;
  memset(&span, 0, sizeof span);
  if (mcp_clock_missing(call) || read_span(call, &span) || read_tv_channel(call, &span)) return 1;
  struct api_answer check = {0, NULL};
  struct api_answer booked = {0, NULL};
  cJSON *request = span_json(call, &span);
  int refused = mcp_ask_box(call, "POST", BY_TIME_PATH "/check", cJSON_Duplicate(request, 1),
    MCP_BOX_SECONDS, &check);
  if (!refused) refused = span_refused(call, &span, check.json);
  if (!refused) refused = mcp_key_refused(call) || mcp_over_limit(call, MCP_LIMIT_BOOKINGS);
  if (!refused) {
    refused = mcp_ask_box(call, "POST", BY_TIME_PATH, request, MCP_BOX_SECONDS, &booked);
    request = NULL;
  }
  if (!refused) {
    const cJSON *guide = cJSON_GetObjectItemCaseSensitive(check.json, "guide");
    const cJSON *disk = cJSON_GetObjectItemCaseSensitive(check.json, "disk");
    cJSON *json = cJSON_AddObjectToObject(call->output, "booked");
    add_booking_id(json, "booking_id", ONE_PREFIX, mcp_string_of(booked.json, "uuid"));
    mcp_add_text(json, "title", mcp_string_of(booked.json, "name"), MCP_TITLE_CHARACTERS);
    mcp_add_text(json, "channel_name", span.channel_name, MCP_TITLE_CHARACTERS);
    mcp_add_time(json, "start", mcp_number_of(check.json, "start"));
    mcp_add_time(json, "stop", mcp_number_of(check.json, "stop"));
    cJSON_AddNumberToObject(call->output, "programmes_in_span", mcp_number_of(guide, "count"));
    cJSON_AddNumberToObject(call->output, "needed_gb", mcp_number_of(disk, "needed_gb"));
    cJSON_AddNumberToObject(call->output, "free_gb", mcp_number_of(disk, "free_gb"));
  }
  cJSON_Delete(request);
  api_answer_free(&check);
  api_answer_free(&booked);
  return refused;
}

int mcp_change_booking(struct mcp_call *call) {
  const char *change = mcp_text(call, "change");
  const int extra_time = !strcmp(change, "extra_time");
  const int has_minutes = mcp_has(call, "start_early") || mcp_has(call, "finish_late");
  struct booking booking;
  if (mcp_clock_missing(call) || read_booking(call, &booking)) return 1;
  if (extra_time != has_minutes) {
    return mcp_refuse_field(call, "extra_time", "needs start_early or finish_late, and no other "
      "change takes them.");
  }
  struct api_answer scheduled = {0, NULL};
  struct api_answer changed = {0, NULL};
  int refused = read_scheduled(call, &scheduled);
  const cJSON *row = refused ? NULL : booking_row(&scheduled, &booking);
  if (!refused && !row) refused = mcp_refuse(call, "no_booking");
  if (!refused) refused = mcp_key_refused(call);
  if (!refused) {
    refused = booking.series ? change_series(call, booking.uuid, &changed)
      : change_one(call, &booking, row, &changed);
  }
  if (!refused && changed.status == 404) refused = mcp_refuse(call, "no_booking");
  if (!refused && changed.status != 200) refused = mcp_refuse_answer(call, &changed);
  if (!refused) {
    mcp_add_text(call->output, "result", mcp_string_of(changed.json, "result"),
      MCP_TITLE_CHARACTERS);
  }
  if (!refused && strcmp(change, "cancel")) {
    refused = read_scheduled(call, &scheduled);
    row = refused ? NULL : booking_row(&scheduled, &booking);
    const cJSON *priority = cJSON_GetObjectItemCaseSensitive(scheduled.json, "priority");
    if (row) {
      cJSON_AddItemToObject(call->output, "booking",
        booking.series ? series_json(row, priority) : recording_json(row));
    }
  }
  api_answer_free(&scheduled);
  api_answer_free(&changed);
  return refused;
}

static void collect(struct booking_list *list, const cJSON *rows, const char *text) {
  list->count = 0;
  const cJSON *row;
  cJSON_ArrayForEach(row, rows) {
    if (list->count == BOOKING_LIMIT) return;
    if (mcp_contains(mcp_string_of(row, "title"), text)) list->rows[list->count++] = row;
  }
}

static cJSON *recording_row(const void *context, int index) {
  return recording_json(((const struct booking_list *)context)->rows[index]);
}

static cJSON *series_row(const void *context, int index) {
  const struct booking_list *list = context;
  return series_json(list->rows[index], list->priority);
}

static cJSON *clash_row(const void *context, int index) {
  const cJSON *row = ((const struct booking_list *)context)->rows[index];
  cJSON *json = cJSON_CreateObject();
  mcp_add_time(json, "start", mcp_number_of(row, "start"));
  mcp_add_time(json, "stop", mcp_number_of(row, "stop"));
  cJSON_AddNumberToObject(json, "tuners", mcp_number_of(row, "tuners"));
  cJSON *records = cJSON_AddArrayToObject(json, "records");
  cJSON *skips = cJSON_AddArrayToObject(json, "skips");
  const cJSON *network;
  cJSON_ArrayForEach(network, cJSON_GetObjectItemCaseSensitive(row, "networks")) {
    cJSON *item = cJSON_CreateObject();
    mcp_add_text(item, "network", mcp_string_of(network, "name"), MCP_TITLE_CHARACTERS);
    mcp_add_text(item, "titles", mcp_string_of(network, "shows"), MCP_TITLE_CHARACTERS);
    cJSON_AddItemToArray(mcp_true_of(network, "skipped") ? skips : records, item);
  }
  return json;
}

static cJSON *recording_json(const cJSON *row) {
  const char *series = mcp_string_of(row, "series");
  cJSON *json = cJSON_CreateObject();
  add_booking_id(json, "booking_id", ONE_PREFIX, mcp_string_of(row, "uuid"));
  mcp_add_text(json, "title", mcp_string_of(row, "title"), MCP_TITLE_CHARACTERS);
  mcp_add_text(json, "subtitle", mcp_string_of(row, "subtitle"), MCP_TITLE_CHARACTERS);
  mcp_add_text(json, "channel_name", mcp_string_of(row, "channel"), MCP_TITLE_CHARACTERS);
  mcp_add_time(json, "start", mcp_number_of(row, "start"));
  mcp_add_time(json, "stop", mcp_number_of(row, "stop"));
  mcp_add_true(json, "recording_now", mcp_true_of(row, "recording"));
  if (series[0]) add_booking_id(json, "series_booking_id", SERIES_PREFIX, series);
  cJSON_AddNumberToObject(json, "start_early", mcp_number_of(row, "start_early"));
  cJSON_AddNumberToObject(json, "finish_late", mcp_number_of(row, "finish_late"));
  mcp_add_true(json, "by_time", mcp_true_of(row, "by_time"));
  mcp_add_true(json, "will_not_record", mcp_true_of(row, "clash_skipped"));
  return json;
}

static cJSON *series_json(const cJSON *row, const cJSON *priority) {
  const char *uuid = mcp_string_of(row, "uuid");
  const int place = priority_of(priority, uuid);
  cJSON *json = cJSON_CreateObject();
  add_booking_id(json, "booking_id", SERIES_PREFIX, uuid);
  mcp_add_text(json, "title", mcp_string_of(row, "title"), MCP_TITLE_CHARACTERS);
  mcp_add_text(json, "channel_name", mcp_string_of(row, "channel"), MCP_TITLE_CHARACTERS);
  mcp_add_true(json, "paused", mcp_true_of(row, "paused"));
  cJSON_AddNumberToObject(json, "upcoming", mcp_number_of(row, "upcoming"));
  mcp_add_time(json, "next_start", mcp_number_of(row, "next_start"));
  if (place) cJSON_AddNumberToObject(json, "priority", place);
  return json;
}

static int priority_of(const cJSON *priority, const char *uuid) {
  int place = 0;
  const cJSON *item;
  cJSON_ArrayForEach(item, priority) {
    place++;
    if (!strcmp(mcp_string_of(item, "id"), uuid)) return place;
  }
  return 0;
}

static void add_booking_id(cJSON *json, const char *name, const char *prefix, const char *uuid) {
  char id[UUID_HEX + 16];
  snprintf(id, sizeof id, "%s%s", prefix, uuid);
  if (uuid[0]) cJSON_AddStringToObject(json, name, id);
}

static int read_scheduled(struct mcp_call *call, struct api_answer *scheduled) {
  api_answer_free(scheduled);
  const int refused = mcp_ask_guide(call, "GET", SCHEDULED_PATH, NULL, NULL, scheduled);
  if (!refused) remember_listed(scheduled);
  return refused;
}

static const cJSON *row_of(const struct api_answer *scheduled, const char *list,
  const char *uuid) {
  const cJSON *row;
  cJSON_ArrayForEach(row, cJSON_GetObjectItemCaseSensitive(scheduled->json, list)) {
    if (!strcmp(mcp_string_of(row, "uuid"), uuid)) return row;
  }
  return NULL;
}

static const cJSON *booking_row(const struct api_answer *scheduled, struct booking *booking) {
  if (booking->series) return row_of(scheduled, "series", booking->uuid);
  const cJSON *row = row_of(scheduled, "recordings", booking->uuid);
  if (!row) row = booked_again(scheduled, booking->uuid);
  if (row) snprintf(booking->uuid, sizeof booking->uuid, "%s", mcp_string_of(row, "uuid"));
  return row;
}

static const cJSON *booked_again(const struct api_answer *scheduled, const char *uuid) {
  pthread_mutex_lock(&listed_lock);
  const struct listed_recording *known = listed_with(uuid);
  const struct listed_recording before = known ? *known : (struct listed_recording){0};
  pthread_mutex_unlock(&listed_lock);
  if (!before.uuid[0]) return NULL;
  const cJSON *found = NULL;
  const cJSON *row;
  cJSON_ArrayForEach(row, cJSON_GetObjectItemCaseSensitive(scheduled->json, "recordings")) {
    if (fabs(mcp_number_of(row, "start") - before.start) > SAME_START_SECONDS) continue;
    if (programme_of(row) != before.programme) continue;
    if (found) return NULL;
    found = row;
  }
  return found;
}

static void remember_listed(const struct api_answer *scheduled) {
  pthread_mutex_lock(&listed_lock);
  const cJSON *row;
  cJSON_ArrayForEach(row, cJSON_GetObjectItemCaseSensitive(scheduled->json, "recordings")) {
    const char *uuid = mcp_string_of(row, "uuid");
    if (!mcp_is_uuid(uuid)) continue;
    struct listed_recording *known = listed_with(uuid);
    if (!known) {
      known = &listed[next_listed];
      next_listed = (next_listed + 1) % LISTED_LIMIT;
    }
    snprintf(known->uuid, sizeof known->uuid, "%s", uuid);
    known->programme = programme_of(row);
    known->start = mcp_number_of(row, "start");
  }
  pthread_mutex_unlock(&listed_lock);
}

static struct listed_recording *listed_with(const char *uuid) {
  for (int i = 0; i < LISTED_LIMIT; i++) {
    if (!strcmp(listed[i].uuid, uuid)) return &listed[i];
  }
  return NULL;
}

static uint64_t programme_of(const cJSON *row) {
  static const char *const names[] = {"channel", "title", "subtitle"};
  uint64_t key = 14695981039346656037u;
  for (size_t i = 0; i < sizeof names / sizeof names[0]; i++) {
    const char *text = mcp_string_of(row, names[i]);
    do key = (key ^ (unsigned char)*text) * 1099511628211u;
    while (*text++);
  }
  return key;
}

static int choose_showing(struct mcp_call *call, const char *title, struct mcp_programme *out) {
  memset(out, 0, sizeof *out);
  struct api_answer guide = {0, NULL};
  const cJSON *only = NULL;
  int refused = mcp_search(call, title, 1, &guide) || pick_channel(call, guide.json, &only);
  const cJSON *channels = cJSON_GetObjectItemCaseSensitive(guide.json, "channels");
  cJSON *showings = refused ? NULL : showings_named(call, guide.json, title, only);
  const cJSON *event = next_showing(showings, channels, call->now);
  if (event && !may_be_cut_off(guide.json, event, call->now)) {
    const cJSON *channel = mcp_channel_of(channels, mcp_string_of(event, "channel"));
    out->event = cJSON_Duplicate(event, 1);
    out->hd = is_hd(channels, event);
    snprintf(out->channel_name, sizeof out->channel_name, "%s", mcp_string_of(channel, "name"));
  }
  else if (!refused) refused = refuse_title(call, title);
  cJSON_Delete(showings);
  api_answer_free(&guide);
  return refused;
}

static int pick_channel(struct mcp_call *call, const cJSON *guide, const cJSON **only) {
  if (!mcp_has(call, "channel")) return 0;
  if (mcp_take_channel(call, cJSON_GetObjectItemCaseSensitive(guide, "channels"), only)) return 1;
  return mcp_true_of(*only, "radio") ? mcp_refuse_field(call, "channel", NO_RADIO) : 0;
}

static cJSON *showings_named(const struct mcp_call *call, const cJSON *guide, const char *title,
  const cJSON *only) {
  const cJSON *channels = cJSON_GetObjectItemCaseSensitive(guide, "channels");
  cJSON *showings = cJSON_CreateArray();
  const cJSON *event;
  cJSON_ArrayForEach(event, cJSON_GetObjectItemCaseSensitive(guide, "events")) {
    if (mcp_number_of(event, "stop") <= (double)call->now) continue;
    if (!showing_wanted(channels, event, only) || compare_title(event, title) != TITLE_EQUAL) {
      continue;
    }
    cJSON_AddItemToArray(showings, cJSON_Duplicate(event, 1));
  }
  return showings;
}

static int may_be_cut_off(const cJSON *guide, const cJSON *event, time_t now) {
  if (!mcp_true_of(guide, "cut_short")) return 0;
  const cJSON *events = cJSON_GetObjectItemCaseSensitive(guide, "events");
  const cJSON *last = cJSON_GetArrayItem(events, cJSON_GetArraySize(events) - 1);
  const double start = mcp_number_of(event, "start");
  return start <= (double)now || start >= mcp_number_of(last, "start");
}

static int refuse_title(struct mcp_call *call, const char *title) {
  struct api_answer guide = {0, NULL};
  const cJSON *only = NULL;
  int refused = mcp_search(call, title, 0, &guide) || pick_channel(call, guide.json, &only);
  int more = mcp_true_of(guide.json, "cut_short");
  cJSON *choices = refused ? NULL : title_choices(call, guide.json, title, only, &more);
  if (!refused && only && !cJSON_GetArraySize(choices)) {
    cJSON_Delete(choices);
    choices = title_choices(call, guide.json, title, NULL, &more);
  }
  if (!refused && (cJSON_GetArraySize(choices) || more)) {
    refused = mcp_refuse_choices(call, "title_unclear", choices, more);
    choices = NULL;
  }
  cJSON_Delete(choices);
  api_answer_free(&guide);
  return refused || mcp_refuse(call, "not_in_guide");
}

static int showing_wanted(const cJSON *channels, const cJSON *event, const cJSON *only) {
  const cJSON *channel = mcp_channel_of(channels, mcp_string_of(event, "channel"));
  if (mcp_true_of(channel, "radio")) return 0;
  if (!only) return !mcp_true_of(channel, "hidden");
  return channel && !strcmp(mcp_string_of(channel, "uuid"), mcp_string_of(only, "uuid"));
}

static enum title_match compare_title(const cJSON *event, const char *title) {
  char name[TITLE_BYTES * 4];
  mcp_text_clean(mcp_string_of(event, "title"), MCP_TITLE_CHARACTERS, MCP_TEXT_ONE_LINE, name,
    sizeof name);
  if (!strcasecmp(name, title)) return TITLE_EQUAL;
  return strncasecmp(name, title, strlen(title)) ? TITLE_HOLDS : TITLE_STARTS;
}

static cJSON *title_choices(const struct mcp_call *call, const cJSON *guide, const char *title,
  const cJSON *only, int *more) {
  const cJSON *channels = cJSON_GetObjectItemCaseSensitive(guide, "channels");
  cJSON *choices = cJSON_CreateArray();
  for (enum title_match match = TITLE_EQUAL; match <= TITLE_HOLDS; match++) {
    const cJSON *event;
    cJSON_ArrayForEach(event, cJSON_GetObjectItemCaseSensitive(guide, "events")) {
      if (mcp_number_of(event, "stop") <= (double)call->now) continue;
      if (!showing_wanted(channels, event, only) || compare_title(event, title) != match) continue;
      cJSON *choice = title_choice(channels, event);
      const int full = cJSON_GetArraySize(choices) == CHOICE_LIMIT;
      const int listed = has_title(choices, mcp_string_of(choice, "title"));
      *more |= full && !listed;
      if (full || listed) cJSON_Delete(choice);
      else cJSON_AddItemToArray(choices, choice);
    }
  }
  return choices;
}

static cJSON *title_choice(const cJSON *channels, const cJSON *event) {
  cJSON *choice = mcp_programme_json(event);
  cJSON_DeleteItemFromObject(choice, "stop");
  cJSON_DeleteItemFromObject(choice, "subtitle");
  mcp_add_text(choice, "channel_name", mcp_string_of(mcp_channel_of(channels,
    mcp_string_of(event, "channel")), "name"), MCP_TITLE_CHARACTERS);
  return choice;
}

static int has_title(const cJSON *choices, const char *title) {
  const cJSON *choice;
  cJSON_ArrayForEach(choice, choices) {
    if (!strcasecmp(mcp_string_of(choice, "title"), title)) return 1;
  }
  return 0;
}

static const cJSON *next_showing(const cJSON *showings, const cJSON *channels, time_t now) {
  const cJSON *found = NULL;
  const cJSON *event;
  cJSON_ArrayForEach(event, showings) {
    const double start = mcp_number_of(event, "start");
    const double found_start = mcp_number_of(found, "start");
    if (start <= (double)now) continue;
    const int better = start == found_start && is_hd(channels, event) && !is_hd(channels, found);
    if (!found || start < found_start || better) found = event;
  }
  if (found) return found;
  cJSON_ArrayForEach(event, showings) {
    if (!found || (is_hd(channels, event) && !is_hd(channels, found))) found = event;
  }
  return found;
}

static int is_hd(const cJSON *channels, const cJSON *event) {
  const cJSON *channel = mcp_channel_of(channels, mcp_string_of(event, "channel"));
  return !strcmp(mcp_string_of(channel, "definition"), "hd");
}

static cJSON *padding_json(const struct mcp_call *call) {
  static const char *const names[] = {"start_early", "finish_late"};
  cJSON *json = cJSON_CreateObject();
  for (size_t i = 0; i < sizeof names / sizeof names[0]; i++) {
    if (mcp_has(call, names[i])) {
      cJSON_AddNumberToObject(json, names[i], mcp_whole(call, names[i], 0));
    }
  }
  return json;
}

static int book_once(struct mcp_call *call, const struct mcp_programme *programme) {
  const double event_id = mcp_number_of(programme->event, "id");
  char path[PATH_SIZE];
  snprintf(path, sizeof path, "/api/v1/guide/events/%.0f/record", event_id);
  int already = 0;
  cJSON *clash = check_clash(call, programme->event);
  int refused = post_booking(call, path, padding_json(call), &already);
  if (!refused && already && mcp_number_of(programme->event, "stop") <= (double)time(NULL)) {
    refused = mcp_refuse(call, "already_aired");
  }
  if (refused) {
    cJSON_Delete(clash);
    return 1;
  }
  struct api_answer scheduled = {0, NULL};
  refused = read_scheduled(call, &scheduled);
  const cJSON *row;
  if (!refused) cJSON_ArrayForEach(row,
    cJSON_GetObjectItemCaseSensitive(scheduled.json, "recordings")) {
    if (mcp_number_of(row, "event_id") != event_id) continue;
    cJSON_AddItemToObject(call->output, "booked", recording_json(row));
    if (already && !mcp_true_of(row, "clash_skipped")) {
      cJSON_Delete(clash);
      clash = NULL;
    }
    break;
  }
  if (clash && !refused) cJSON_AddItemToObject(call->output, "clash", clash);
  else cJSON_Delete(clash);
  if (!refused) mcp_add_true(call->output, "already_booked", already);
  api_answer_free(&scheduled);
  return refused;
}

static int book_series(struct mcp_call *call, const struct mcp_programme *programme) {
  char path[PATH_SIZE];
  snprintf(path, sizeof path, "/api/v1/guide/events/%.0f/record-series",
    mcp_number_of(programme->event, "id"));
  int already = 0;
  if (post_booking(call, path, padding_json(call), &already)) return 1;
  if (!already) usleep(CLASH_CHECK_MS * 1000);
  struct api_answer scheduled = {0, NULL};
  const int refused = read_scheduled(call, &scheduled);
  const cJSON *rows = cJSON_GetObjectItemCaseSensitive(scheduled.json, "series");
  const cJSON *row = refused ? NULL : find_series(rows, mcp_string_of(programme->event, "title"),
    programme->channel_name, 0);
  if (row) {
    cJSON_AddItemToObject(call->output, "booked", series_json(row,
      cJSON_GetObjectItemCaseSensitive(scheduled.json, "priority")));
    cJSON *clash = series_clashes(&scheduled, mcp_string_of(row, "uuid"));
    if (clash) cJSON_AddItemToObject(call->output, "clash", clash);
  }
  if (!refused) mcp_add_true(call->output, "already_booked", already);
  api_answer_free(&scheduled);
  return refused;
}

static int book_when_shown(struct mcp_call *call, const char *title) {
  int already = 0;
  cJSON *body = padding_json(call);
  cJSON_AddStringToObject(body, "title", title);
  if (post_booking(call, "/api/v1/watchlist", body, &already)) return 1;
  struct api_answer scheduled = {0, NULL};
  const int refused = read_scheduled(call, &scheduled);
  const cJSON *rows = cJSON_GetObjectItemCaseSensitive(scheduled.json, "series");
  const cJSON *row = refused ? NULL : find_series(rows, title, NULL, !already);
  if (row) cJSON_AddItemToObject(call->output, "booked", series_json(row, NULL));
  if (!refused) mcp_add_true(call->output, "already_booked", already);
  api_answer_free(&scheduled);
  return refused;
}

static int post_booking(struct mcp_call *call, const char *path, cJSON *body, int *already) {
  if (mcp_key_refused(call) || mcp_over_limit(call, MCP_LIMIT_BOOKINGS)) {
    cJSON_Delete(body);
    return 1;
  }
  struct api_answer answer = {0, NULL};
  int refused = mcp_ask_guide(call, "POST", path, NULL, body, &answer);
  *already = !refused && answer.status == 409;
  if (!refused && answer.status == 404) refused = mcp_refuse(call, "programme_moved");
  if (!refused && answer.status != 200 && !*already) refused = mcp_refuse_answer(call, &answer);
  api_answer_free(&answer);
  return refused;
}

static const cJSON *find_series(const cJSON *rows, const char *title, const char *channel,
  int watch) {
  const cJSON *row;
  cJSON_ArrayForEach(row, rows) {
    const char *name = mcp_string_of(row, "channel");
    if (strcasecmp(mcp_string_of(row, "title"), title)) continue;
    if (channel && strcmp(name, channel) && strcmp(name, "Any channel")) continue;
    if (!watch || mcp_true_of(row, "watch")) return row;
  }
  return NULL;
}

static cJSON *check_clash(const struct mcp_call *call, const cJSON *event) {
  struct span span = {mcp_time_of(event, "start"), mcp_time_of(event, "stop"),
    "", ""};
  snprintf(span.channel, sizeof span.channel, "%s", mcp_string_of(event, "channel"));
  if (!span.start || span.stop <= span.start) return NULL;
  struct api_answer check = {0, NULL};
  mcp_try_box(call, "POST", BY_TIME_PATH "/check", span_json(NULL, &span), MCP_BOX_SECONDS,
    &check);
  const cJSON *skips = cJSON_GetObjectItemCaseSensitive(
    cJSON_GetObjectItemCaseSensitive(check.json, "clash"), "skips");
  cJSON *clash = NULL;
  if (cJSON_GetArraySize(skips)) {
    clash = cJSON_CreateObject();
    mcp_add_time(clash, "start", (double)span.start);
    mcp_add_time(clash, "stop", (double)span.stop);
    cJSON *list = cJSON_AddArrayToObject(clash, "skips");
    const cJSON *skip;
    cJSON_ArrayForEach(skip, skips) {
      cJSON *item = cJSON_CreateObject();
      const char *uuid = mcp_string_of(skip, "uuid");
      if (!strcmp(uuid, NEW_RECORDING_ID)) {
        mcp_add_text(item, "title", mcp_string_of(event, "title"), MCP_TITLE_CHARACTERS);
        mcp_add_true(item, "this_booking", 1);
      }
      else {
        mcp_add_text(item, "title", mcp_string_of(skip, "title"), MCP_TITLE_CHARACTERS);
        add_booking_id(item, "booking_id", ONE_PREFIX, uuid);
      }
      mcp_add_text(item, "network", mcp_string_of(skip, "network"), MCP_TITLE_CHARACTERS);
      cJSON_AddItemToArray(list, item);
    }
  }
  api_answer_free(&check);
  return clash;
}

static cJSON *series_clashes(const struct api_answer *scheduled, const char *uuid) {
  const cJSON *rows = cJSON_GetObjectItemCaseSensitive(scheduled->json, "recordings");
  cJSON *skips = cJSON_CreateArray();
  const cJSON *row;
  cJSON_ArrayForEach(row, rows) {
    if (!mcp_true_of(row, "clash_skipped") || cJSON_GetArraySize(skips) == CHOICE_LIMIT) continue;
    int touches = 0;
    const cJSON *episode;
    cJSON_ArrayForEach(episode, rows) {
      touches |= !strcmp(mcp_string_of(episode, "series"), uuid) && overlaps(row, episode);
    }
    if (touches) cJSON_AddItemToArray(skips, recording_json(row));
  }
  if (!cJSON_GetArraySize(skips)) {
    cJSON_Delete(skips);
    return NULL;
  }
  cJSON *clash = cJSON_CreateObject();
  cJSON_AddItemToObject(clash, "skips", skips);
  return clash;
}

static int overlaps(const cJSON *a, const cJSON *b) {
  return mcp_number_of(a, "start") < mcp_number_of(b, "stop") &&
    mcp_number_of(b, "start") < mcp_number_of(a, "stop");
}

static void note_low_disk(struct mcp_call *call) {
  cJSON *disk = api_disk_json();
  const double free_bytes = mcp_number_of(disk, "free_bytes");
  if (cJSON_IsObject(disk) && free_bytes < LOW_DISK_BYTES) {
    cJSON_AddTrueToObject(call->output, "disk_low");
    cJSON_AddNumberToObject(call->output, "free_gb", mcp_gigabytes(free_bytes));
  }
  cJSON_Delete(disk);
}

static int read_span(struct mcp_call *call, struct span *span) {
  if (mcp_read_moment(call, "start", 1, &span->start)) return 1;
  if (mcp_read_moment(call, "end", 0, &span->stop)) return 1;
  span->start -= span->start % MINUTE;
  span->stop -= span->stop % MINUTE;
  if (span->stop <= span->start) return mcp_refuse_field(call, "end", "must be after start.");
  if (span->stop <= call->now) return mcp_refuse(call, "time_passed");
  if (span->stop - span->start > LONGEST_HOURS * HOUR) return mcp_refuse(call, "too_long");
  return span->start > call->now + DAYS_AHEAD * DAY
    ? mcp_refuse_field(call, "start", "must be in the next 14 days.") : 0;
}

static int read_tv_channel(struct mcp_call *call, struct span *span) {
  cJSON *channels = guide_api_channels();
  const cJSON *channel = NULL;
  int refused = channels ? mcp_take_channel(call, channels, &channel)
    : mcp_refuse(call, "recorder_silent");
  if (!refused && (mcp_true_of(channel, "radio") || mcp_true_of(channel, "hidden"))) {
    refused = mcp_refuse_field(call, "channel", "must be a TV channel that is not hidden.");
  }
  snprintf(span->channel, sizeof span->channel, "%s", mcp_string_of(channel, "uuid"));
  snprintf(span->channel_name, sizeof span->channel_name, "%s", mcp_string_of(channel, "name"));
  cJSON_Delete(channels);
  return refused;
}

static cJSON *span_json(const struct mcp_call *call, const struct span *span) {
  struct tm start;
  struct tm stop;
  char text[16];
  localtime_r(&span->start, &start);
  localtime_r(&span->stop, &stop);
  cJSON *json = cJSON_CreateObject();
  cJSON_AddStringToObject(json, "channel", span->channel);
  strftime(text, sizeof text, "%Y-%m-%d", &start);
  cJSON_AddStringToObject(json, "day", text);
  strftime(text, sizeof text, "%H:%M", &start);
  cJSON_AddStringToObject(json, "start", text);
  strftime(text, sizeof text, "%H:%M", &stop);
  cJSON_AddStringToObject(json, "end", text);
  char name[TITLE_BYTES];
  mcp_text_clean(call ? mcp_text(call, "name") : "", MCP_TITLE_CHARACTERS, MCP_TEXT_ONE_LINE,
    name, sizeof name);
  cJSON_AddStringToObject(json, "name", name);
  const cJSON *skips = call ? cJSON_GetObjectItemCaseSensitive(call->input, "accept_skips") : NULL;
  cJSON_AddItemToObject(json, "skips", skips ? cJSON_Duplicate(skips, 1) : cJSON_CreateArray());
  return json;
}

static int span_refused(struct mcp_call *call, const struct span *span, const cJSON *check) {
  const char *state = mcp_string_of(check, "state");
  if (!strcmp(state, "no_clock")) return mcp_refuse(call, "clock_not_set");
  if (!strcmp(state, "passed")) return mcp_refuse(call, "time_passed");
  if (!strcmp(state, "too_long")) return mcp_refuse(call, "too_long");
  const int start_moved = !strcmp(state, "ready") &&
    mcp_time_of(check, "start") != span->start;
  if (start_moved || mcp_time_of(check, "stop") != span->stop) {
    return mcp_refuse(call, "no_such_time");
  }
  const cJSON *disk = cJSON_GetObjectItemCaseSensitive(check, "disk");
  if (cJSON_IsFalse(cJSON_GetObjectItemCaseSensitive(disk, "fits"))) {
    char message[96];
    snprintf(message, sizeof message, "Not enough space: needs %.0f GB, %.0f GB is free.",
      mcp_number_of(disk, "needed_gb"), mcp_number_of(disk, "free_gb"));
    return mcp_refuse_with(call, "disk_full", message);
  }
  return skips_refused(call, check);
}

static int skips_refused(struct mcp_call *call, const cJSON *check) {
  const cJSON *skips = cJSON_GetObjectItemCaseSensitive(
    cJSON_GetObjectItemCaseSensitive(check, "clash"), "skips");
  const cJSON *accepted = cJSON_GetObjectItemCaseSensitive(call->input, "accept_skips");
  cJSON *choices = cJSON_CreateArray();
  int missing = 0;
  const cJSON *skip;
  cJSON_ArrayForEach(skip, skips) {
    const char *uuid = mcp_string_of(skip, "uuid");
    int agreed = 0;
    const cJSON *item;
    cJSON_ArrayForEach(item, accepted) agreed |= !strcmp(item->valuestring, uuid);
    missing += !agreed;
    cJSON *choice = cJSON_CreateObject();
    cJSON_AddStringToObject(choice, "id", uuid);
    mcp_add_text(choice, "title", mcp_string_of(skip, "title"), MCP_TITLE_CHARACTERS);
    mcp_add_text(choice, "network", mcp_string_of(skip, "network"), MCP_TITLE_CHARACTERS);
    mcp_add_true(choice, "this_booking", !strcmp(uuid, NEW_RECORDING_ID));
    cJSON_AddItemToArray(choices, choice);
  }
  if (missing) return mcp_refuse_choices(call, "clash", choices, 0);
  cJSON_Delete(choices);
  return 0;
}

static int read_booking(struct mcp_call *call, struct booking *out) {
  const char *id = mcp_text(call, "booking_id");
  const size_t one = strlen(ONE_PREFIX);
  const size_t series = strlen(SERIES_PREFIX);
  out->series = !strncmp(id, SERIES_PREFIX, series);
  const char *uuid = out->series ? id + series : !strncmp(id, ONE_PREFIX, one) ? id + one : "";
  if (!mcp_is_uuid(uuid)) {
    return mcp_refuse_field(call, "booking_id", "must be a booking_id from list_bookings.");
  }
  snprintf(out->uuid, sizeof out->uuid, "%s", uuid);
  return 0;
}

static int change_one(struct mcp_call *call, const struct booking *booking, const cJSON *row,
  struct api_answer *changed) {
  const char *change = mcp_text(call, "change");
  if (!strcmp(change, "cancel")) return cancel_one(call, booking->uuid, row, changed);
  if (strcmp(change, "extra_time")) return mcp_refuse(call, "not_for_this");
  if (mcp_string_of(row, "series")[0]) {
    return mcp_refuse_field(call, "booking_id", "is an episode of a series. Change the extra time "
      "of its series_booking_id.");
  }
  char path[PATH_SIZE];
  snprintf(path, sizeof path, "/api/v1/scheduled/%s", booking->uuid);
  return mcp_ask_guide(call, "POST", path, NULL, padding_json(call), changed);
}

static int cancel_one(struct mcp_call *call, const char *uuid, const cJSON *row,
  struct api_answer *changed) {
  if (mcp_true_of(row, "recording")) return stop_one(call, row, changed);
  char path[PATH_SIZE];
  snprintf(path, sizeof path, "/api/v1/scheduled/%s/cancel", uuid);
  if (mcp_ask_guide(call, "POST", path, NULL, NULL, changed)) return 1;
  return changed->status == 409 ? stop_one(call, row, changed) : 0;
}

static int stop_one(struct mcp_call *call, const cJSON *row, struct api_answer *changed) {
  const double event_id = mcp_number_of(row, "event_id");
  if (event_id <= 0) return mcp_refuse(call, "cannot_stop");
  char path[PATH_SIZE];
  snprintf(path, sizeof path, "/api/v1/guide/events/%.0f/cancel", event_id);
  return mcp_ask_guide(call, "POST", path, NULL, NULL, changed);
}

static int change_series(struct mcp_call *call, const char *uuid, struct api_answer *changed) {
  static const struct {
    const char *change;
    const char *method;
    const char *path;
  } routes[] = {
    {"cancel", "DELETE", "/api/v1/series/%s"}, {"pause", "POST", "/api/v1/series/%s/pause"},
    {"resume", "POST", "/api/v1/series/%s/resume"}, {"extra_time", "POST", "/api/v1/series/%s"},
    {"priority_up", "POST", "/api/v1/priority/%s/up"},
    {"priority_down", "POST", "/api/v1/priority/%s/down"},
  };
  const char *change = mcp_text(call, "change");
  for (size_t i = 0; i < sizeof routes / sizeof routes[0]; i++) {
    if (strcmp(routes[i].change, change)) continue;
    char path[PATH_SIZE];
    snprintf(path, sizeof path, routes[i].path, uuid);
    cJSON *body = strcmp(change, "extra_time") ? NULL : padding_json(call);
    return mcp_ask_guide(call, routes[i].method, path, NULL, body, changed);
  }
  return mcp_refuse(call, "no_booking");
}
