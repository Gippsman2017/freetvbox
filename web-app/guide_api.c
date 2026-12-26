#include <ctype.h>
#include <math.h>
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <strings.h>
#include <time.h>
#include "../freetvboxd/cancel_recording.h"
#include "../freetvboxd/guide_event.h"
#include "../freetvboxd/cjson/cJSON.h"
#include "../freetvboxd/guide_one_off.h"
#include "../freetvboxd/record_by_time.h"
#include "../freetvboxd/recording_rules.h"
#include "../freetvboxd/watch_words.h"
#include "../freetvboxd/watch_words_guide.h"
#include "api_answer.h"
#include "booking_turn.h"
#include "guide_api.h"
#include "upstream.h"

#define EVENTS_PREFIX "/api/v1/guide/events/"
#define SCHEDULED_PREFIX "/api/v1/scheduled/"
#define SERIES_PREFIX "/api/v1/series/"
#define PRIORITY_PREFIX "/api/v1/priority/"
#define WATCHLIST_PATH "/api/v1/watchlist"
#define WATCH_PREVIEW_PATH "/api/v1/watchlist/preview"
#define WATCH_TITLE_LIMIT 60
#define PREVIEW_LIMIT 200
#define SEARCH_PATH "/api/v1/guide/search"
#define SEARCH_LIMIT 60
#define WHOLE_TITLE_LIMIT 500
#define SEARCH_TEXT 64
#define ID_TEXT 64
#define UPCOMING_PATH "/api/dvr/entry/grid_upcoming?limit=1000&sort=start&dir=ASC"
#define SERIES_RULES_PATH "/api/dvr/autorec/grid?limit=1000"
#define CHANNELS_PATH "/api/channel/grid?limit=1000&sort=number"
#define TAGS_PATH "/api/channeltag/grid?limit=200"
#define CONFIGS_PATH "/api/dvr/config/grid?limit=100"
#define TV_TAG_NAME "TV channels"
#define RADIO_TAG_NAME "Radio channels"
#define SD_TAG_NAME "SDTV"
#define CHANNEL_LIMIT 200
#define SERIES_LIMIT 1000
#define EVENT_LIMIT 5000
#define HOUR_SECONDS (60 * 60)
#define WINDOW_LIMIT_SECONDS (26 * HOUR_SECONDS)
#define PAST_LIMIT_SECONDS (24 * HOUR_SECONDS)
#define FUTURE_LIMIT_SECONDS (9 * 24 * HOUR_SECONDS)
#define DEFAULT_WINDOW_SECONDS (24 * HOUR_SECONDS)
#define UUID_TEXT 40
#define UUID_HEX 32
#define LARGEST_NUMBER 1e15
#define TEXT 256
#define FORM_TEXT 512
#define PATH_TEXT 768
#define SEARCH_PATTERN_TEXT (GUIDE_API_TITLE_SIZE * 2 + 8)
#define SEARCH_PATH_TEXT (SEARCH_PATTERN_TEXT * 3 + 512)
#define SAME_SHOW_SUFFIX "( ?[-:(].*)?$"
#define REGEX_SYNTAX ".*+?^${}()|[]\\"

static const char *const hd_tag_names[] = {"HDTV", "FHDTV", "UHDTV"};
#define HD_TAG_COUNT (sizeof hd_tag_names / sizeof hd_tag_names[0])

struct guide_channel {
  int number;
  char uuid[UUID_TEXT];
  char name[TEXT];
  const char *definition;
  int radio;
};

struct programme {
  char title[TEXT];
  char channel[UUID_TEXT];
  long long start;
  long long stop;
};

struct tv_settings {
  const char *channel_filter;
  int favourites_only;
  int favourites_only_radio;
  int clock;
  struct padding {
    int start_early;
    int finish_late;
  } padding;
  int keep;
  int watch_channels;
};

struct upcoming_entry {
  int clash_skipped;
  char uuid[UUID_TEXT];
  char autorec[UUID_TEXT];
  int recording;
};

struct series_rule {
  char uuid[UUID_TEXT];
  char title[TEXT];
  char channel[TEXT];
  char channel_uuid[UUID_TEXT];
  int title_named;
  int channel_named;
  int upcoming;
  double next_start;
  int start_early;
  int finish_late;
  int keep;
  int watch;
  int channels;
  int words;
  int skip_recorded;
  int paused;
};

enum rule_state { RULES_UNREAD, RULE_MISSING, RULE_OFF, RULE_ON };

struct word_search {
  struct guide_channel channels[CHANNEL_LIMIT];
  int channel_count;
  int recording_channels;
  int wanted;
  cJSON *events;
  struct watch_words_matches found;
};

static const struct api_config *settings;

static int route_event(struct api_answer *answer, const struct http_request *request,
  const char *rest);
static int route_scheduled(struct api_answer *answer, const struct http_request *request,
  const char *rest);
static int change_scheduled_padding(struct api_answer *answer, const char *uuid,
  const struct http_request *request);
static int requested_channels(const struct http_request *request, int fallback);
static int reply_guide(struct api_answer *answer, const char *query);
static int reply_search(struct api_answer *answer, const char *query);
static int reply_events(struct api_answer *answer, const char *path, int limit, long long from,
  long long to);
static void search_path(const char *title_text, int whole, long long now, char *out, size_t size);
static void query_text(const char *query, const char *name, char *out, size_t size);
static int hex_value(char digit);
static cJSON *channels_json(const struct guide_channel *channels, int count,
  const cJSON *hidden);
static int reply_event(struct api_answer *answer, uint32_t event_id);
static int reply_scheduled(struct api_answer *answer);
static cJSON *read_clashes(void);
static const cJSON *clash_mark(const cJSON *clashes, const char *uuid);
static int mark_skips(const cJSON *mark);
static int clash_skips(const char *uuid);
static void add_clash_fields(cJSON *root, const cJSON *clashes);
static int move_priority(struct api_answer *answer, const char *rest);
static int record_once(struct api_answer *answer, uint32_t event_id, const struct padding *padding);
static cJSON *create_entry(uint32_t event_id, const char *config_uuid);
static void remove_skipped_entry(uint32_t event_id);
static int record_series(struct api_answer *answer, uint32_t event_id,
  const struct padding *padding);
static enum rule_state read_rule_state(const struct programme *programme, char *uuid,
  size_t size);
static int reply_resumed_rule(struct api_answer *answer, const char *rule_uuid,
  const struct programme *programme, const struct padding *padding);
static int reply_created_rule(struct api_answer *answer, const struct programme *programme);
static int add_watch(struct api_answer *answer, const struct http_request *request);
static int add_watch_words(struct api_answer *answer, const struct http_request *request,
  const cJSON *body);
static int create_words_rule(const struct programme *named, const char *config_uuid,
  const struct padding *padding, const char *comment, const char *words, int descriptions);
static int post_rule(cJSON *conf);
static int reply_watch_preview(struct api_answer *answer, const char *query);
static struct word_search *search_words(struct api_answer *answer, int wanted, int *status);
static int fetch_matches(struct api_answer *answer, struct word_search *search, const char *words,
  const char *path);
static int count_titles(struct word_search *search, const char *words);
static void free_word_search(struct word_search *search);
static int records_from(const void *context, const char *channel_uuid);
static int words_allowed(struct api_answer *answer, const char *words, int descriptions,
  int channels,
  int *status);
static cJSON *preview_json(const char *words, const struct word_search *search);
static const char *channel_name(const struct word_search *search, const char *uuid);
static int change_series_rule(struct api_answer *answer, const char *uuid,
  const struct http_request *request);
static struct padding requested_padding(const struct http_request *request);
static int body_number(const cJSON *body, const char *name, int fallback);
static int create_rule(const struct programme *programme, const char *config_uuid,
  const struct padding *padding, const char *comment);
static int save_padding(const char *uuid, const struct padding *padding);
static int save_json_node(cJSON *node);
static void trim_title(const char *text, char *out, size_t size);
static void one_line(const char *text, char *out, size_t size);
static int cancel_event(struct api_answer *answer, uint32_t event_id);
static int stop_event(struct api_answer *answer, const char *uuid);
static int cancel_event_series(struct api_answer *answer, uint32_t event_id);
static int cancel_scheduled(struct api_answer *answer, const char *uuid);
static int skip_episode(struct api_answer *answer, const char *uuid);
static int cancel_series_rule(struct api_answer *answer, const char *uuid);
static int route_series(struct api_answer *answer, const struct http_request *request,
  const char *rest);
static int pause_series_rule(struct api_answer *answer, const char *uuid, int paused);
static int read_channels(struct guide_channel *channels, int limit);
static const char *definition_of(const cJSON *channel, const cJSON *tags);
static void events_path(long long from, long long to, char *out, size_t size);
static cJSON *guide_event_json(const cJSON *entry, const cJSON *upcoming);
static void add_mark(cJSON *json, const cJSON *upcoming, const cJSON *event);
static int find_same_airing(const cJSON *upcoming, uint32_t event_id, struct upcoming_entry *out);
static int find_upcoming_event(const cJSON *upcoming, uint32_t event_id,
  struct upcoming_entry *out);
static int load_upcoming_event(uint32_t event_id, struct upcoming_entry *out);
static int load_cancellable_event(uint32_t event_id, struct upcoming_entry *out);
static int find_skipped_event(const cJSON *upcoming, uint32_t event_id,
  struct upcoming_entry *out);
static int read_entry(const cJSON *entry, struct upcoming_entry *out);
static const cJSON *find_scheduled(const cJSON *upcoming, const char *uuid);
static const cJSON *find_entry(const cJSON *upcoming, const char *uuid);
static int is_off(const cJSON *entry);
static int scheduled_now(const cJSON *entry, long long now);
static int load_programme(uint32_t event_id, struct programme *out);
static const cJSON *find_series_rule(const cJSON *rules, const struct programme *programme);
static int series_rule_enabled(const cJSON *rule);
static cJSON *series_rule_conf(const struct programme *programme, const char *config_uuid,
  const struct padding *padding, const char *comment);
static void anchored_title(const char *title, char *out, size_t size);
static int find_config(char *out, size_t size);
static int read_series_rules(const cJSON *rules, struct series_rule *out, int limit);
static int add_missing_rules(const cJSON *upcoming, struct series_rule *rules, int count,
  int limit);
static void count_episodes(const cJSON *upcoming, struct series_rule *rules, int count);
static void name_rule_channels(struct series_rule *rules, int count);
static struct series_rule *find_rule(struct series_rule *rules, int count, const char *uuid);
static void literal_title(const char *pattern, char *out, size_t size);
static cJSON *scheduled_json(const cJSON *entry, long long now);
static cJSON *series_json(const struct series_rule *rule);
static struct tv_settings read_tv_settings(void);
static cJSON *read_hidden_channels(void);
static int channel_is_hidden(const cJSON *hidden, const char *uuid);
static int note_stopping(const char *uuid);
static void refresh_tv_schedule(void);
static int save_node(const char *uuid, const char *field, const char *value);
static int post_uuid(const char *path, const char *uuid);
static int post_form(const char *path, const char *form);
static cJSON *post_form_json(const char *path, const char *form);
static cJSON *tvheadend_json(const char *path);
static int reply_result(struct api_answer *answer, const char *result);
static int fail(struct api_answer *answer, int status, const char *message);
static long long query_number(const char *query, const char *name, long long fallback);
static int parse_event_id(const char *text, uint32_t *event_id, const char **rest);
static int valid_uuid(const char *text);
static int has_tag(const cJSON *channel, const char *tag);
static const char *tag_uuid(const cJSON *tags, const char *name);
static int compare_channels(const void *a, const void *b);
static int compare_rules(const void *a, const void *b);
static void form_encode(const char *text, char *out, size_t size);
static const char *string_of(const cJSON *object, const char *name);
static double number_of(const cJSON *object, const char *name);
static int whole_of(const cJSON *object, const char *name);
static uint32_t event_id_of(const cJSON *object, const char *name);
static int starts_with(const char *text, const char *prefix);

static const struct cancel_port tvheadend_cancel = {tvheadend_json, post_form};

void guide_api_configure(const struct api_config *config) {
  settings = config;
}

int guide_api_route(int client, const struct http_request *request) {
  struct api_answer answer = {0, NULL};
  return guide_api_answer(request, &answer) ? api_answer_send(client, &answer) : 0;
}

int guide_api_answer(const struct http_request *request, struct api_answer *answer) {
  const char *path = request->path;
  const char *method = request->method;
  if (!strcmp(method, "GET") && !strcmp(path, "/api/v1/guide")) {
    return reply_guide(answer, request->query);
  }
  if (!strcmp(method, "GET") && !strcmp(path, "/api/v1/scheduled")) return reply_scheduled(answer);
  if (!strcmp(method, "GET") && !strcmp(path, SEARCH_PATH)) {
    return reply_search(answer, request->query);
  }
  if (starts_with(path, EVENTS_PREFIX)) {
    return route_event(answer, request, path + strlen(EVENTS_PREFIX));
  }
  if (!strcmp(method, "GET") && !strcmp(path, WATCH_PREVIEW_PATH)) {
    return reply_watch_preview(answer, request->query);
  }
  if (!strcmp(method, "POST") && !strcmp(path, WATCHLIST_PATH)) return add_watch(answer, request);
  if (!strcmp(method, "POST") && starts_with(path, SERIES_PREFIX)) {
    return route_series(answer, request, path + strlen(SERIES_PREFIX));
  }
  if (!strcmp(method, "POST") && starts_with(path, SCHEDULED_PREFIX)) {
    return route_scheduled(answer, request, path + strlen(SCHEDULED_PREFIX));
  }
  if (!strcmp(method, "POST") && starts_with(path, PRIORITY_PREFIX)) {
    return move_priority(answer, path + strlen(PRIORITY_PREFIX));
  }
  if (!strcmp(method, "DELETE") && starts_with(path, SERIES_PREFIX)) {
    return cancel_series_rule(answer, path + strlen(SERIES_PREFIX));
  }
  return 0;
}

static int route_event(struct api_answer *answer, const struct http_request *request,
  const char *rest) {
  const char *method = request->method;
  uint32_t event_id;
  const char *action;
  if (parse_event_id(rest, &event_id, &action)) {
    return fail(answer, 404, "No programme with that id");
  }
  if (!strcmp(method, "GET") && !action[0]) return reply_event(answer, event_id);
  if (strcmp(method, "POST")) return fail(answer, 404, "Unknown API route");
  const int recording = !strcmp(action, "/record") || !strcmp(action, "/record-series");
  const struct padding padding = recording ? requested_padding(request) : (struct padding){0, 0};
  if (!strcmp(action, "/record")) return record_once(answer, event_id, &padding);
  if (!strcmp(action, "/record-series")) return record_series(answer, event_id, &padding);
  if (!strcmp(action, "/cancel")) return cancel_event(answer, event_id);
  if (!strcmp(action, "/cancel-series")) return cancel_event_series(answer, event_id);
  return fail(answer, 404, "Unknown API route");
}

static int route_scheduled(struct api_answer *answer, const struct http_request *request,
  const char *rest) {
  char uuid[UUID_TEXT] = "";
  const size_t length = strspn(rest, "0123456789abcdef");
  if (length == UUID_HEX) memcpy(uuid, rest, UUID_HEX);
  if (uuid[0] && !rest[UUID_HEX]) return change_scheduled_padding(answer, uuid, request);
  if (!uuid[0] || strcmp(rest + UUID_HEX, "/cancel")) {
    return fail(answer, 404, "That recording is no longer scheduled");
  }
  return cancel_scheduled(answer, uuid);
}

static int change_scheduled_padding(struct api_answer *answer, const char *uuid,
  const struct http_request *request) {
  cJSON *upcoming = tvheadend_json(UPCOMING_PATH);
  if (!upcoming) return fail(answer, 502, "No response from the TV service");
  const cJSON *entry = find_scheduled(upcoming, uuid);
  if (!entry || string_of(entry, "autorec")[0]) {
    cJSON_Delete(upcoming);
    return fail(answer, 404, "That recording is no longer scheduled");
  }
  const long long now = (long long)time(NULL);
  const int started = scheduled_now(entry, now);
  const int current_early = whole_of(entry, "start_extra");
  cJSON *body = cJSON_Parse(request->body);
  const struct padding padding = {
    started ? current_early : body_number(body, "start_early", current_early),
    body_number(body, "finish_late", whole_of(entry, "stop_extra")),
  };
  cJSON_Delete(body);
  cJSON_Delete(upcoming);
  if (save_padding(uuid, &padding)) return fail(answer, 502, "The extra time could not be changed");
  refresh_tv_schedule();
  printf("WEB ENTRY_PADDING UUID=%s BEFORE=%d AFTER=%d\n", uuid, padding.start_early,
    padding.finish_late);
  return reply_result(answer, "Extra time changed");
}

static int reply_guide(struct api_answer *answer, const char *query) {
  const long long now = (long long)time(NULL);
  const long long from = query_number(query, "from", now);
  const long long to = query_number(query, "to", from + DEFAULT_WINDOW_SECONDS);
  if (to <= from || to - from > WINDOW_LIMIT_SECONDS) {
    return fail(answer, 400, "Ask for 26 hours of the guide or less");
  }
  if (from < now - PAST_LIMIT_SECONDS || from > now + FUTURE_LIMIT_SECONDS) {
    return fail(answer, 400, "That time is outside the guide");
  }
  char path[PATH_TEXT];
  events_path(from, to, path, sizeof path);
  return reply_events(answer, path, EVENT_LIMIT, from, to);
}

static int reply_search(struct api_answer *answer, const char *query) {
  char wanted[SEARCH_TEXT];
  query_text(query, "q", wanted, sizeof wanted);
  if (!wanted[0]) return fail(answer, 400, "Type a title to search for");
  return guide_api_search(answer, wanted, 0);
}

int guide_api_search(struct api_answer *answer, const char *title, int whole) {
  const long long now = (long long)time(NULL);
  char path[SEARCH_PATH_TEXT];
  search_path(title, whole, now, path, sizeof path);
  return reply_events(answer, path, whole ? WHOLE_TITLE_LIMIT : SEARCH_LIMIT, now,
    now + FUTURE_LIMIT_SECONDS);
}

static int reply_events(struct api_answer *answer, const char *path, int limit, long long from,
  long long to) {
  const long long now = (long long)time(NULL);
  struct guide_channel *channels = malloc(sizeof *channels * CHANNEL_LIMIT);
  const int channel_count = channels ? read_channels(channels, CHANNEL_LIMIT) : -1;
  cJSON *events = channel_count < 0 ? NULL : tvheadend_json(path);
  cJSON *upcoming = events ? tvheadend_json(UPCOMING_PATH) : NULL;
  if (!upcoming) {
    free(channels);
    cJSON_Delete(events);
    return fail(answer, 502, "No response from the TV service");
  }
  const struct tv_settings tv = read_tv_settings();
  cJSON *hidden = read_hidden_channels();
  cJSON *root = cJSON_CreateObject();
  cJSON_AddNumberToObject(root, "now", (double)now);
  cJSON_AddNumberToObject(root, "from", (double)from);
  cJSON_AddNumberToObject(root, "to", (double)to);
  cJSON_AddStringToObject(root, "channel_filter", tv.channel_filter);
  cJSON_AddBoolToObject(root, "favourites_only", tv.favourites_only);
  cJSON_AddBoolToObject(root, "favourites_only_radio", tv.favourites_only_radio);
  cJSON_AddNumberToObject(root, "clock", tv.clock);
  cJSON *padding = cJSON_AddObjectToObject(root, "padding");
  cJSON_AddNumberToObject(padding, "start_early", tv.padding.start_early);
  cJSON_AddNumberToObject(padding, "finish_late", tv.padding.finish_late);
  cJSON_AddItemToObject(root, "channels", channels_json(channels, channel_count, hidden));
  const cJSON *entries = cJSON_GetObjectItem(events, "entries");
  cJSON_AddBoolToObject(root, "cut_short", cJSON_GetArraySize(entries) >= limit);
  cJSON *event_list = cJSON_AddArrayToObject(root, "events");
  struct guide_airing *airings = NULL;
  const int airing_count = guide_airings_read(entries, &airings);
  int index = -1;
  const cJSON *entry;
  cJSON_ArrayForEach(entry, entries) {
    index++;
    const char *channel_uuid = string_of(entry, "channelUuid");
    int shown = 0;
    for (int i = 0; i < channel_count && !shown; i++) {
      shown = !strcmp(channels[i].uuid, channel_uuid);
    }
    if (!shown) continue;
    cJSON *json = guide_event_json(entry, upcoming);
    if (index < airing_count && guide_is_one_off(airings, airing_count, index)) {
      cJSON_AddBoolToObject(json, "one_off", 1);
    }
    cJSON_AddItemToArray(event_list, json);
  }
  free(airings);
  free(channels);
  cJSON_Delete(hidden);
  cJSON_Delete(events);
  cJSON_Delete(upcoming);
  return api_answer_json(answer, 200, root);
}

static cJSON *channels_json(const struct guide_channel *channels, int count,
  const cJSON *hidden) {
  cJSON *list = cJSON_CreateArray();
  for (int i = 0; i < count; i++) {
    cJSON *channel = cJSON_CreateObject();
    cJSON_AddStringToObject(channel, "uuid", channels[i].uuid);
    cJSON_AddNumberToObject(channel, "number", channels[i].number);
    cJSON_AddStringToObject(channel, "name", channels[i].name);
    cJSON_AddStringToObject(channel, "definition", channels[i].definition);
    cJSON_AddBoolToObject(channel, "hidden", channel_is_hidden(hidden, channels[i].uuid));
    cJSON_AddBoolToObject(channel, "radio", channels[i].radio);
    cJSON_AddItemToArray(list, channel);
  }
  return list;
}

static int reply_event(struct api_answer *answer, uint32_t event_id) {
  cJSON *loaded = guide_event_load(tvheadend_json, event_id);
  const cJSON *event = cJSON_GetArrayItem(cJSON_GetObjectItem(loaded, "entries"), 0);
  if (!string_of(event, "title")[0]) {
    cJSON_Delete(loaded);
    return loaded ? fail(answer, 404, "That programme is no longer in the guide")
      : fail(answer, 502, "No response from the TV service");
  }
  cJSON *upcoming = tvheadend_json(UPCOMING_PATH);
  cJSON *json = guide_event_json(event, upcoming);
  cJSON_AddStringToObject(json, "channel_name", string_of(event, "channelName"));
  cJSON_AddNumberToObject(json, "channel_number", atoi(string_of(event, "channelNumber")));
  cJSON_AddStringToObject(json, "summary", string_of(event, "summary"));
  cJSON_AddStringToObject(json, "description", string_of(event, "description"));
  cJSON_AddStringToObject(json, "episode", string_of(event, "episodeOnscreen"));
  cJSON_Delete(upcoming);
  cJSON_Delete(loaded);
  return api_answer_json(answer, 200, json);
}

static int reply_scheduled(struct api_answer *answer) {
  cJSON *upcoming = tvheadend_json(UPCOMING_PATH);
  cJSON *rules = upcoming ? tvheadend_json(SERIES_RULES_PATH) : NULL;
  struct series_rule *series = rules ? calloc(SERIES_LIMIT, sizeof *series) : NULL;
  if (!series) {
    cJSON_Delete(upcoming);
    cJSON_Delete(rules);
    return fail(answer, 502, "No response from the TV service");
  }
  const long long now = (long long)time(NULL);
  int series_count = read_series_rules(rules, series, SERIES_LIMIT);
  series_count = add_missing_rules(upcoming, series, series_count, SERIES_LIMIT);
  count_episodes(upcoming, series, series_count);
  name_rule_channels(series, series_count);
  qsort(series, (size_t)series_count, sizeof series[0], compare_rules);
  const struct tv_settings tv = read_tv_settings();
  cJSON *clashes = read_clashes();
  cJSON *root = cJSON_CreateObject();
  cJSON_AddNumberToObject(root, "clock", tv.clock);
  cJSON *defaults = cJSON_AddObjectToObject(root, "defaults");
  cJSON_AddNumberToObject(defaults, "start_early", tv.padding.start_early);
  cJSON_AddNumberToObject(defaults, "finish_late", tv.padding.finish_late);
  cJSON_AddNumberToObject(defaults, "keep", tv.keep);
  cJSON_AddStringToObject(defaults, "channels", recording_rules_channels_name(tv.watch_channels));
  cJSON *recordings = cJSON_AddArrayToObject(root, "recordings");
  const cJSON *entry;
  cJSON_ArrayForEach(entry, cJSON_GetObjectItem(upcoming, "entries")) {
    const cJSON *mark = clash_mark(clashes, string_of(entry, "uuid"));
    const int skipped_for_clash = mark_skips(mark);
    if (is_off(entry) && !skipped_for_clash) continue;
    if (number_of(entry, "duplicate") > 0) continue;
    cJSON *json = scheduled_json(entry, now);
    if (mark) cJSON_AddNumberToObject(json, "clash", number_of(mark, "clash"));
    if (mark) cJSON_AddBoolToObject(json, "clash_skipped", skipped_for_clash);
    cJSON_AddItemToArray(recordings, json);
  }
  add_clash_fields(root, clashes);
  cJSON_Delete(clashes);
  cJSON *series_list = cJSON_AddArrayToObject(root, "series");
  for (int i = 0; i < series_count; i++) cJSON_AddItemToArray(series_list, series_json(&series[i]));
  free(series);
  cJSON_Delete(rules);
  cJSON_Delete(upcoming);
  return api_answer_json(answer, 200, root);
}

static cJSON *read_clashes(void) {
  struct upstream_response response;
  if (upstream_get(&settings->freetvboxd, "/schedule/clashes", &response)) return NULL;
  cJSON *clashes = response.status == 200 ? cJSON_Parse(response.body) : NULL;
  upstream_response_free(&response);
  return clashes;
}

static const cJSON *clash_mark(const cJSON *clashes, const char *uuid) {
  const cJSON *mark;
  cJSON_ArrayForEach(mark, cJSON_GetObjectItem(clashes, "entries")) {
    if (!strcmp(string_of(mark, "uuid"), uuid)) return mark;
  }
  return NULL;
}

static int mark_skips(const cJSON *mark) {
  return mark && cJSON_IsTrue(cJSON_GetObjectItem(mark, "skipped"));
}

static int clash_skips(const char *uuid) {
  cJSON *clashes = read_clashes();
  const int skips = mark_skips(clash_mark(clashes, uuid));
  cJSON_Delete(clashes);
  return skips;
}

static void add_clash_fields(cJSON *root, const cJSON *clashes) {
  const cJSON *list = cJSON_GetObjectItem(clashes, "clashes");
  const cJSON *order = cJSON_GetObjectItem(clashes, "order");
  cJSON_AddItemToObject(root, "clashes",
    cJSON_IsArray(list) ? cJSON_Duplicate(list, 1) : cJSON_CreateArray());
  cJSON_AddItemToObject(root, "priority",
    cJSON_IsArray(order) ? cJSON_Duplicate(order, 1) : cJSON_CreateArray());
}

static int move_priority(struct api_answer *answer, const char *rest) {
  char id[ID_TEXT] = "";
  const size_t length = strspn(rest, "0123456789abcdefghijklmnopqrstuvwxyz-");
  if (length && length < sizeof id) memcpy(id, rest, length);
  const char *direction = rest + length;
  const int step = !strcmp(direction, "/up") ? -1 : !strcmp(direction, "/down") ? 1 : 0;
  if (!id[0] || !step) return fail(answer, 404, "Unknown API route");
  char path[PATH_TEXT];
  snprintf(path, sizeof path, "/schedule/priority?id=%s&step=%d", id, step);
  struct upstream_response response;
  if (upstream_get(&settings->freetvboxd, path, &response)) {
    return fail(answer, 502, "No response from the box");
  }
  const int moved = response.status == 200;
  upstream_response_free(&response);
  return moved ? reply_result(answer, "Recording priority changed")
    : fail(answer, 409, "That item is no longer in the list");
}

static int record_once(struct api_answer *answer, uint32_t event_id,
  const struct padding *padding) {
  struct programme programme;
  if (load_programme(event_id, &programme)) {
    return fail(answer, 404, "That programme is no longer in the guide");
  }
  if (programme.stop <= (long long)time(NULL)) {
    return fail(answer, 409, "That programme has already aired");
  }
  char config_uuid[UUID_TEXT];
  if (find_config(config_uuid, sizeof config_uuid) || !booking_turn_take()) {
    return fail(answer, 503, "The recorder is not ready yet");
  }
  struct upcoming_entry entry;
  const int found = load_upcoming_event(event_id, &entry);
  cJSON *created = found ? NULL : create_entry(event_id, config_uuid);
  booking_turn_give();
  if (found < 0) return fail(answer, 502, "No response from the TV service");
  if (found) return fail(answer, 409, "That programme is already scheduled");
  if (!created) return fail(answer, 502, "The recording could not be scheduled");
  const cJSON *uuid = cJSON_GetObjectItem(created, "uuid");
  if (cJSON_IsArray(uuid)) uuid = cJSON_GetArrayItem(uuid, 0);
  if (!cJSON_IsString(uuid)) {
    cJSON_Delete(created);
    return load_upcoming_event(event_id, &entry) > 0
      ? fail(answer, 409, "That programme is already scheduled")
      : fail(answer, 502, "The recording could not be scheduled");
  }
  const struct padding applied = {
    recording_rules_start_early(programme.start, (long long)time(NULL), padding->start_early),
    padding->finish_late,
  };
  const int failed = save_padding(uuid->valuestring, &applied);
  printf("WEB RECORD PADDING BEFORE=%d AFTER=%d RC=%d\n", applied.start_early,
    applied.finish_late, failed);
  cJSON_Delete(created);
  return reply_result(answer, "Recording scheduled");
}

static cJSON *create_entry(uint32_t event_id, const char *config_uuid) {
  remove_skipped_entry(event_id);
  char form[FORM_TEXT];
  snprintf(form, sizeof form, "event_id=%u&config_uuid=%s", event_id, config_uuid);
  return post_form_json("/api/dvr/entry/create_by_event", form);
}

static void remove_skipped_entry(uint32_t event_id) {
  cJSON *upcoming = tvheadend_json(UPCOMING_PATH);
  const cJSON *entry;
  cJSON_ArrayForEach(entry, cJSON_GetObjectItem(upcoming, "entries")) {
    if (!cJSON_IsFalse(cJSON_GetObjectItem(entry, "enabled"))) continue;
    if (event_id_of(entry, "broadcast") != event_id) continue;
    const int failed = post_uuid("/api/idnode/delete", string_of(entry, "uuid"));
    printf("WEB SKIPPED_ENTRY REMOVED UUID=%s RC=%d\n", string_of(entry, "uuid"), failed);
    break;
  }
  cJSON_Delete(upcoming);
}

static int record_series(struct api_answer *answer, uint32_t event_id,
  const struct padding *padding) {
  char config_uuid[UUID_TEXT];
  if (find_config(config_uuid, sizeof config_uuid)) {
    return fail(answer, 503, "The recorder is not ready yet");
  }
  struct programme programme;
  if (load_programme(event_id, &programme)) {
    return fail(answer, 404, "That programme is no longer in the guide");
  }
  char rule_uuid[UUID_TEXT];
  if (!booking_turn_take()) return fail(answer, 503, "The recorder is not ready yet");
  const enum rule_state state = read_rule_state(&programme, rule_uuid, sizeof rule_uuid);
  const int resumed = state == RULE_OFF && !save_node(rule_uuid, "enabled", "true");
  if (state == RULE_MISSING) {
    create_rule(&programme, config_uuid, padding, RECORDING_RULES_SERIES_COMMENT);
  }
  booking_turn_give();
  if (state == RULE_ON) return fail(answer, 409, "This series is already set up");
  if (state == RULE_MISSING) return reply_created_rule(answer, &programme);
  if (resumed) return reply_resumed_rule(answer, rule_uuid, &programme, padding);
  return fail(answer, 502, "The series could not be set up");
}

static enum rule_state read_rule_state(const struct programme *programme, char *uuid,
  size_t size) {
  cJSON *rules = tvheadend_json(SERIES_RULES_PATH);
  const cJSON *rule = find_series_rule(rules, programme);
  const enum rule_state state = !rules ? RULES_UNREAD : !rule ? RULE_MISSING
    : series_rule_enabled(rule) ? RULE_ON : RULE_OFF;
  snprintf(uuid, size, "%s", string_of(rule, "uuid"));
  cJSON_Delete(rules);
  return state;
}

static int reply_resumed_rule(struct api_answer *answer, const char *rule_uuid,
  const struct programme *programme, const struct padding *padding) {
  char uuid[UUID_TEXT];
  const int enabled = !save_padding(rule_uuid, padding) &&
    read_rule_state(programme, uuid, sizeof uuid) == RULE_ON;
  return enabled ? reply_result(answer, "Series recording resumed")
    : fail(answer, 502, "The series could not be set up");
}

static int reply_created_rule(struct api_answer *answer, const struct programme *programme) {
  cJSON *rules = tvheadend_json(SERIES_RULES_PATH);
  const int created = find_series_rule(rules, programme) != NULL;
  cJSON_Delete(rules);
  char shown[TEXT];
  one_line(programme->title, shown, sizeof shown);
  printf("WEB SERIES TITLE=%s CHANNEL=%s FOUND=%d\n", shown, programme->channel, created);
  return created ? reply_result(answer, "Series recording set up")
    : fail(answer, 502, "The series could not be set up");
}

static int create_rule(const struct programme *programme, const char *config_uuid,
  const struct padding *padding, const char *comment) {
  return post_rule(series_rule_conf(programme, config_uuid, padding, comment));
}

static int create_words_rule(const struct programme *named, const char *config_uuid,
  const struct padding *padding, const char *comment, const char *words, int descriptions) {
  char pattern[WATCH_WORDS_PATTERN_SIZE];
  watch_words_pattern(words, pattern, sizeof pattern);
  cJSON *conf = series_rule_conf(named, config_uuid, padding, comment);
  cJSON_ReplaceItemInObject(conf, "title", cJSON_CreateString(pattern));
  cJSON_ReplaceItemInObject(conf, "fulltext", cJSON_CreateBool(descriptions));
  return post_rule(conf);
}

static int post_rule(cJSON *conf) {
  char *json = cJSON_PrintUnformatted(conf);
  cJSON_Delete(conf);
  const size_t form_size = json ? strlen(json) * 3 + 8 : 0;
  char *form = json ? malloc(form_size) : NULL;
  int created = 0;
  if (form) {
    memcpy(form, "conf=", 5);
    form_encode(json, form + 5, form_size - 5);
    cJSON *reply = post_form_json("/api/dvr/autorec/create", form);
    created = reply != NULL;
    cJSON_Delete(reply);
  }
  free(form);
  free(json);
  return created;
}

static int add_watch(struct api_answer *answer, const struct http_request *request) {
  cJSON *body = cJSON_Parse(request->body);
  if (cJSON_IsString(cJSON_GetObjectItem(body, "words"))) {
    const int handled = add_watch_words(answer, request, body);
    cJSON_Delete(body);
    return handled;
  }
  struct programme programme = {0};
  trim_title(string_of(body, "title"), programme.title, sizeof programme.title);
  cJSON_Delete(body);
  if (strlen(programme.title) < 2 || strlen(programme.title) > WATCH_TITLE_LIMIT) {
    return fail(answer, 400, "Type a show name of 2 to 60 letters");
  }
  char config_uuid[UUID_TEXT];
  if (find_config(config_uuid, sizeof config_uuid)) {
    return fail(answer, 503, "The recorder is not ready yet");
  }
  const struct padding padding = requested_padding(request);
  const int channels = requested_channels(request, read_tv_settings().watch_channels);
  char comment[TEXT];
  recording_rules_comment_with_channels(RECORDING_RULES_WATCH_COMMENT, channels, comment,
    sizeof comment);
  if (!booking_turn_take()) return fail(answer, 503, "The recorder is not ready yet");
  char existing[UUID_TEXT];
  const enum rule_state state = read_rule_state(&programme, existing, sizeof existing);
  int added = state == RULE_OFF && !save_node(existing, "enabled", "true");
  if (state == RULE_MISSING) added = create_rule(&programme, config_uuid, &padding, comment);
  booking_turn_give();
  if (state == RULE_OFF) added = added && !save_padding(existing, &padding);
  if (state == RULES_UNREAD) return fail(answer, 502, "No response from the TV service");
  if (state == RULE_ON) return fail(answer, 409, "That show is already set to record");
  if (!added) return fail(answer, 502, "The show could not be added");
  printf("WEB WATCH TITLE=%s CHANNELS=%s\n", programme.title,
    recording_rules_channels_name(channels));
  return reply_result(answer, "Added to the Watchlist");
}

static int add_watch_words(struct api_answer *answer, const struct http_request *request,
  const cJSON *body) {
  char words[WATCH_WORDS_LIMIT + 1];
  char typed[TEXT];
  one_line(string_of(body, "words"), typed, sizeof typed);
  watch_words_tidy(typed, words, sizeof words);
  if (strlen(words) < 2 || strlen(string_of(body, "words")) > WATCH_WORDS_LIMIT) {
    return fail(answer, 400, "Type a word or a name of 2 to 60 letters");
  }
  const int descriptions = cJSON_IsTrue(cJSON_GetObjectItem(body, "descriptions"));
  char config_uuid[UUID_TEXT];
  if (find_config(config_uuid, sizeof config_uuid)) {
    return fail(answer, 503, "The recorder is not ready yet");
  }
  struct programme named = {0};
  watch_words_rule_name(words, descriptions, named.title, sizeof named.title);
  char existing[UUID_TEXT];
  enum rule_state state = read_rule_state(&named, existing, sizeof existing);
  if (state == RULES_UNREAD) return fail(answer, 502, "No response from the TV service");
  if (state == RULE_ON) return fail(answer, 409, "Already on the Watchlist");
  const struct padding padding = requested_padding(request);
  const int channels = requested_channels(request, read_tv_settings().watch_channels);
  int status = 0;
  if (!words_allowed(answer, words, descriptions, channels, &status)) return status;
  char comment[TEXT];
  recording_rules_comment_with_channels(RECORDING_RULES_WATCH_WORDS_COMMENT, channels, comment,
    sizeof comment);
  if (!booking_turn_take()) return fail(answer, 503, "The recorder is not ready yet");
  state = read_rule_state(&named, existing, sizeof existing);
  int added = state == RULE_OFF && !save_node(existing, "enabled", "true");
  if (state == RULE_MISSING) {
    added = create_words_rule(&named, config_uuid, &padding, comment, words, descriptions);
  }
  booking_turn_give();
  if (state == RULE_ON) return fail(answer, 409, "Already on the Watchlist");
  if (state == RULE_OFF) added = added && !save_padding(existing, &padding);
  if (!added) return fail(answer, 502, "The words could not be added");
  printf("WEB WATCH_WORDS WORDS=%s DESCRIPTIONS=%d CHANNELS=%s\n", words, descriptions,
    recording_rules_channels_name(channels));
  return reply_result(answer, "Added to the Watchlist");
}

static int reply_watch_preview(struct api_answer *answer, const char *query) {
  char typed[SEARCH_TEXT];
  char words[WATCH_WORDS_LIMIT + 1];
  query_text(query, "words", typed, sizeof typed);
  watch_words_tidy(typed, words, sizeof words);
  if (strlen(words) < 2) return fail(answer, 400, "Type a word or a name of 2 to 60 letters");
  int status = 0;
  struct word_search *search = search_words(answer, read_tv_settings().watch_channels, &status);
  if (!search) return status;
  char path[WATCH_WORDS_PATH_SIZE];
  watch_words_preview_path(words, (int64_t)time(NULL), path, sizeof path);
  status = fetch_matches(answer, search, words, path);
  if (!status && search->found.cut_short && count_titles(search, words)) {
    status = fail(answer, 502, "No response from the TV service");
  }
  cJSON *preview = status ? NULL : preview_json(words, search);
  free_word_search(search);
  return status ? status : api_answer_json(answer, 200, preview);
}

static int words_allowed(struct api_answer *answer, const char *words, int descriptions,
  int channels,
  int *status) {
  struct word_search *search = search_words(answer, channels, status);
  if (!search) return 0;
  char path[WATCH_WORDS_PATH_SIZE];
  watch_words_scope_path(words, descriptions, (int64_t)time(NULL), path, sizeof path);
  *status = fetch_matches(answer, search, words, path);
  if (!*status && watch_words_judge(&search->found, descriptions) != WATCH_WORDS_ALLOWED) {
    *status = fail(answer, 422, WATCH_WORDS_OVER_LIMIT_TEXT);
  }
  free_word_search(search);
  return !*status;
}

static struct word_search *search_words(struct api_answer *answer, int wanted, int *status) {
  struct word_search *search = calloc(1, sizeof *search);
  const int count = search ? read_channels(search->channels, CHANNEL_LIMIT) : -1;
  char path[WATCH_WORDS_PATH_SIZE];
  watch_words_guide_path((int64_t)time(NULL), path, sizeof path);
  cJSON *guide = count < 0 ? NULL : tvheadend_json(path);
  if (!guide) {
    free(search);
    *status = fail(answer, 502, "No response from the TV service");
    return NULL;
  }
  search->channel_count = count;
  search->wanted = wanted;
  for (int i = 0; i < count; i++) {
    search->recording_channels += records_from(search, search->channels[i].uuid);
  }
  const struct watch_words_channels from = {search, records_from, search->recording_channels};
  const int known = watch_words_guide_known(guide, &from);
  cJSON_Delete(guide);
  if (known) return search;
  free(search);
  *status = fail(answer, 503, WATCH_WORDS_UNKNOWN_TEXT);
  return NULL;
}

static int fetch_matches(struct api_answer *answer, struct word_search *search, const char *words,
  const char *path) {
  const struct watch_words_channels from = {search, records_from, search->recording_channels};
  search->events = tvheadend_json(path);
  if (!watch_words_find(words, search->events, &from, &search->found)) return 0;
  return fail(answer, 502, "No response from the TV service");
}

static int count_titles(struct word_search *search, const char *words) {
  const struct watch_words_channels from = {search, records_from, search->recording_channels};
  char path[WATCH_WORDS_PATH_SIZE];
  watch_words_scope_path(words, 0, (int64_t)time(NULL), path, sizeof path);
  cJSON *events = tvheadend_json(path);
  struct watch_words_matches titled;
  const int failed = watch_words_find(words, events, &from, &titled);
  search->found.titles = titled.titles;
  watch_words_matches_free(&titled);
  cJSON_Delete(events);
  return failed;
}

static void free_word_search(struct word_search *search) {
  watch_words_matches_free(&search->found);
  cJSON_Delete(search->events);
  free(search);
}

static int records_from(const void *context, const char *channel_uuid) {
  const struct word_search *search = context;
  for (int i = 0; i < search->channel_count; i++) {
    const struct guide_channel *channel = &search->channels[i];
    if (strcmp(channel->uuid, channel_uuid)) continue;
    return !channel->radio && recording_rules_channels_allow(search->wanted,
      !strcmp(channel->definition, "hd"), !strcmp(channel->definition, "sd"));
  }
  return 0;
}

static cJSON *preview_json(const char *words, const struct word_search *search) {
  const struct watch_words_matches *found = &search->found;
  cJSON *root = cJSON_CreateObject();
  cJSON_AddStringToObject(root, "words", words);
  cJSON_AddNumberToObject(root, "titles", found->titles);
  cJSON_AddNumberToObject(root, "descriptions", found->descriptions);
  cJSON_AddNumberToObject(root, "limit", WATCH_WORDS_MATCH_LIMIT);
  cJSON *programmes = cJSON_AddArrayToObject(root, "programmes");
  for (int i = 0; i < found->descriptions && i < PREVIEW_LIMIT; i++) {
    const cJSON *event = found->events[i];
    cJSON *programme = cJSON_CreateObject();
    cJSON_AddNumberToObject(programme, "id", number_of(event, "eventId"));
    cJSON_AddStringToObject(programme, "title", string_of(event, "title"));
    cJSON_AddStringToObject(programme, "channel",
      channel_name(search, string_of(event, "channelUuid")));
    cJSON_AddNumberToObject(programme, "start", number_of(event, "start"));
    cJSON_AddNumberToObject(programme, "stop", number_of(event, "stop"));
    cJSON_AddBoolToObject(programme, "in_title",
      watch_words_match(words, string_of(event, "title")));
    cJSON_AddItemToArray(programmes, programme);
  }
  return root;
}

static const char *channel_name(const struct word_search *search, const char *uuid) {
  for (int i = 0; i < search->channel_count; i++) {
    if (!strcmp(search->channels[i].uuid, uuid)) return search->channels[i].name;
  }
  return "";
}

static int change_series_rule(struct api_answer *answer, const char *uuid,
  const struct http_request *request) {
  if (!valid_uuid(uuid)) return fail(answer, 404, "That series is no longer scheduled");
  cJSON *rules = tvheadend_json(SERIES_RULES_PATH);
  if (!rules) return fail(answer, 502, "No response from the TV service");
  const cJSON *rule = NULL;
  const cJSON *entry;
  cJSON_ArrayForEach(entry, cJSON_GetObjectItem(rules, "entries")) {
    if (!strcmp(string_of(entry, "uuid"), uuid)) rule = entry;
  }
  if (!rule) {
    cJSON_Delete(rules);
    return fail(answer, 404, "That series is no longer scheduled");
  }
  cJSON *body = cJSON_Parse(request->body);
  const int start_early = body_number(body, "start_early", whole_of(rule, "start_extra"));
  const int finish_late = body_number(body, "finish_late", whole_of(rule, "stop_extra"));
  const cJSON *keep_item = cJSON_GetObjectItem(body, "keep");
  const int keep = cJSON_IsNumber(keep_item)
    ? recording_rules_keep(keep_item->valueint, RECORDING_RULES_KEEP_DEFAULT)
    : recording_rules_keep_of(string_of(rule, "comment"));
  const cJSON *skip_item = cJSON_GetObjectItem(body, "skip_recorded");
  const int skip_recorded = cJSON_IsBool(skip_item)
    ? cJSON_IsTrue(skip_item) : recording_rules_skips_recorded(string_of(rule, "comment"));
  char kept[TEXT * 2];
  char comment[TEXT * 2];
  recording_rules_comment_with_keep(string_of(rule, "comment"), keep, kept, sizeof kept);
  recording_rules_comment_with_skip(kept, skip_recorded, comment, sizeof comment);
  if (recording_rules_is_watch(comment)) {
    char with_channels[TEXT * 2];
    const int channels = requested_channels(request, recording_rules_channels_of(comment));
    recording_rules_comment_with_channels(comment, channels, with_channels, sizeof with_channels);
    snprintf(comment, sizeof comment, "%s", with_channels);
  }
  cJSON_Delete(body);
  cJSON_Delete(rules);
  cJSON *node = cJSON_CreateObject();
  cJSON_AddStringToObject(node, "uuid", uuid);
  cJSON_AddNumberToObject(node, "start_extra", recording_rules_padding(start_early, 0));
  cJSON_AddNumberToObject(node, "stop_extra", recording_rules_padding(finish_late, 0));
  cJSON_AddStringToObject(node, "comment", comment);
  return save_json_node(node) ? fail(answer, 502, "The series could not be changed")
    : reply_result(answer, "Series recording changed");
}

static struct padding requested_padding(const struct http_request *request) {
  const struct tv_settings tv = read_tv_settings();
  cJSON *body = cJSON_Parse(request->body);
  const struct padding padding = {
    body_number(body, "start_early", tv.padding.start_early),
    body_number(body, "finish_late", tv.padding.finish_late),
  };
  cJSON_Delete(body);
  return padding;
}

static int requested_channels(const struct http_request *request, int fallback) {
  cJSON *body = cJSON_Parse(request->body);
  const int channels = recording_rules_channels_named(string_of(body, "channels"), fallback);
  cJSON_Delete(body);
  return channels;
}

static int body_number(const cJSON *body, const char *name, int fallback) {
  const cJSON *item = cJSON_GetObjectItem(body, name);
  return cJSON_IsNumber(item) ? recording_rules_padding(item->valueint, fallback) : fallback;
}

static int save_padding(const char *uuid, const struct padding *padding) {
  if (!valid_uuid(uuid)) return 1;
  cJSON *node = cJSON_CreateObject();
  cJSON_AddStringToObject(node, "uuid", uuid);
  cJSON_AddNumberToObject(node, "start_extra", recording_rules_padding(padding->start_early, 0));
  cJSON_AddNumberToObject(node, "stop_extra", recording_rules_padding(padding->finish_late, 0));
  return save_json_node(node);
}

static int save_json_node(cJSON *node) {
  char *json = cJSON_PrintUnformatted(node);
  cJSON_Delete(node);
  const size_t form_size = json ? strlen(json) * 3 + 8 : 0;
  char *form = json ? malloc(form_size) : NULL;
  int failed = 1;
  if (form) {
    memcpy(form, "node=", 5);
    form_encode(json, form + 5, form_size - 5);
    failed = post_form("/api/idnode/save", form);
  }
  free(form);
  free(json);
  return failed;
}

static void trim_title(const char *text, char *out, size_t size) {
  while (*text && isspace((unsigned char)*text)) text++;
  one_line(text, out, size);
  size_t length = strlen(out);
  while (length && isspace((unsigned char)out[length - 1])) out[--length] = 0;
}

static void one_line(const char *text, char *out, size_t size) {
  snprintf(out, size, "%s", text);
  for (char *at = out; *at; at++) if (iscntrl((unsigned char)*at)) *at = ' ';
}

static int cancel_event(struct api_answer *answer, uint32_t event_id) {
  struct upcoming_entry entry;
  const int found = load_cancellable_event(event_id, &entry);
  if (found < 0) return fail(answer, 502, "No response from the TV service");
  if (!found) return fail(answer, 404, "That recording is no longer scheduled");
  if (note_stopping(entry.uuid) && entry.clash_skipped) {
    return fail(answer, 502, "The recording could not be cancelled");
  }
  if (entry.recording) return stop_event(answer, entry.uuid);
  if (!entry.autorec[0]) {
    const enum cancel_result result = cancel_recording(&tvheadend_cancel, entry.uuid);
    if (result == CANCEL_ALREADY_RECORDING) return stop_event(answer, entry.uuid);
    return result == CANCEL_FAILED
      ? fail(answer, 502, "The recording could not be changed")
      : reply_result(answer, "Recording cancelled");
  }
  return save_node(entry.uuid, "enabled", "false")
    ? fail(answer, 502, "The recording could not be cancelled")
    : reply_result(answer, "Recording cancelled");
}

static int stop_event(struct api_answer *answer, const char *uuid) {
  return post_uuid("/api/dvr/entry/stop", uuid)
    ? fail(answer, 502, "The recording could not be changed")
    : reply_result(answer, "Recording stopped");
}

static int cancel_event_series(struct api_answer *answer, uint32_t event_id) {
  struct upcoming_entry entry;
  const int found = load_cancellable_event(event_id, &entry);
  if (found < 0) return fail(answer, 502, "No response from the TV service");
  if (!found || !entry.autorec[0]) return fail(answer, 404, "That series is no longer scheduled");
  return post_uuid("/api/idnode/delete", entry.autorec)
    ? fail(answer, 502, "The recording could not be changed")
    : reply_result(answer, "Series recording cancelled");
}

static int cancel_scheduled(struct api_answer *answer, const char *uuid) {
  cJSON *upcoming = tvheadend_json(UPCOMING_PATH);
  if (!upcoming) return fail(answer, 502, "No response from the TV service");
  const cJSON *entry = find_entry(upcoming, uuid);
  const int off = is_off(entry);
  const int recording = entry && !off && scheduled_now(entry, (long long)time(NULL));
  const int series = entry && string_of(entry, "autorec")[0];
  cJSON_Delete(upcoming);
  if (!entry || (off && !clash_skips(uuid))) {
    return fail(answer, 404, "That recording is no longer scheduled");
  }
  if (recording) return fail(answer, 409, "That recording has already started");
  if (note_stopping(uuid) && off) {
    return fail(answer, 502, "The recording could not be cancelled");
  }
  if (series) return skip_episode(answer, uuid);
  const enum cancel_result result = cancel_recording(&tvheadend_cancel, uuid);
  if (result == CANCEL_ALREADY_RECORDING) {
    return fail(answer, 409, "That recording has already started");
  }
  return result == CANCEL_FAILED ? fail(answer, 502, "The recording could not be cancelled")
    : reply_result(answer, "Recording cancelled");
}

static int skip_episode(struct api_answer *answer, const char *uuid) {
  return save_node(uuid, "enabled", "false")
    ? fail(answer, 502, "The episode could not be skipped")
    : reply_result(answer, "Episode skipped");
}

static int route_series(struct api_answer *answer, const struct http_request *request,
  const char *rest) {
  const size_t length = strspn(rest, "0123456789abcdef");
  const char *action = rest + length;
  if (!strcmp(action, "/pause") || !strcmp(action, "/resume")) {
    char uuid[UUID_TEXT] = "";
    if (length < sizeof uuid) memcpy(uuid, rest, length);
    return pause_series_rule(answer, uuid, !strcmp(action, "/pause"));
  }
  return change_series_rule(answer, rest, request);
}

static int pause_series_rule(struct api_answer *answer, const char *uuid, int paused) {
  if (!valid_uuid(uuid)) return fail(answer, 404, "That series is no longer scheduled");
  cJSON *rules = tvheadend_json(SERIES_RULES_PATH);
  if (!rules) return fail(answer, 502, "No response from the TV service");
  int known = 0;
  const cJSON *rule;
  cJSON_ArrayForEach(rule, cJSON_GetObjectItem(rules, "entries")) {
    known |= !strcmp(string_of(rule, "uuid"), uuid);
  }
  cJSON_Delete(rules);
  if (!known) return fail(answer, 404, "That series is no longer scheduled");
  if (save_node(uuid, "enabled", paused ? "false" : "true")) {
    return fail(answer, 502, paused ? "The series recording could not be paused"
      : "The series recording could not be resumed");
  }
  refresh_tv_schedule();
  return reply_result(answer, paused ? "Series recording paused" : "Series recording resumed");
}

static int cancel_series_rule(struct api_answer *answer, const char *uuid) {
  if (!valid_uuid(uuid)) return fail(answer, 404, "That series is no longer scheduled");
  cJSON *rules = tvheadend_json(SERIES_RULES_PATH);
  if (!rules) return fail(answer, 502, "No response from the TV service");
  int known = 0;
  const cJSON *rule;
  cJSON_ArrayForEach(rule, cJSON_GetObjectItem(rules, "entries")) {
    known |= !strcmp(string_of(rule, "uuid"), uuid);
  }
  cJSON_Delete(rules);
  if (!known) return fail(answer, 404, "That series is no longer scheduled");
  return post_uuid("/api/idnode/delete", uuid)
    ? fail(answer, 502, "The series recording could not be cancelled")
    : reply_result(answer, "Series recording cancelled");
}

int guide_api_tv_channels(struct tv_channel *channels, int limit) {
  struct guide_channel *read = malloc(sizeof *read * CHANNEL_LIMIT);
  if (!read) return -1;
  const int count = read_channels(read, limit < CHANNEL_LIMIT ? limit : CHANNEL_LIMIT);
  for (int i = 0; i < count; i++) {
    channels[i].number = read[i].number;
    snprintf(channels[i].uuid, sizeof channels[i].uuid, "%s", read[i].uuid);
    snprintf(channels[i].name, sizeof channels[i].name, "%s", read[i].name);
    channels[i].radio = read[i].radio;
    channels[i].hd = !strcmp(read[i].definition, "hd");
  }
  free(read);
  return count;
}

cJSON *guide_api_channels(void) {
  struct guide_channel *channels = malloc(sizeof *channels * CHANNEL_LIMIT);
  const int count = channels ? read_channels(channels, CHANNEL_LIMIT) : -1;
  cJSON *hidden = count < 0 ? NULL : read_hidden_channels();
  cJSON *list = count < 0 ? NULL : channels_json(channels, count, hidden);
  cJSON_Delete(hidden);
  free(channels);
  return list;
}

static int read_channels(struct guide_channel *channels, int limit) {
  cJSON *grid = tvheadend_json(CHANNELS_PATH);
  if (!grid) return -1;
  cJSON *tags = tvheadend_json(TAGS_PATH);
  const char *tv_tag = tag_uuid(tags, TV_TAG_NAME);
  const char *radio_tag = tag_uuid(tags, RADIO_TAG_NAME);
  int count = 0;
  const cJSON *channel;
  cJSON_ArrayForEach(channel, cJSON_GetObjectItem(grid, "entries")) {
    if (count == limit) break;
    if (!cJSON_IsTrue(cJSON_GetObjectItem(channel, "enabled"))) continue;
    const int tv = !tv_tag || has_tag(channel, tv_tag);
    const int radio = !tv && radio_tag && has_tag(channel, radio_tag);
    if (!tv && !radio) continue;
    struct guide_channel *out = &channels[count++];
    out->radio = radio;
    out->number = whole_of(channel, "number");
    snprintf(out->uuid, sizeof out->uuid, "%s", string_of(channel, "uuid"));
    snprintf(out->name, sizeof out->name, "%s", string_of(channel, "name"));
    out->definition = definition_of(channel, tags);
  }
  qsort(channels, (size_t)count, sizeof channels[0], compare_channels);
  cJSON_Delete(tags);
  cJSON_Delete(grid);
  return count;
}

static const char *definition_of(const cJSON *channel, const cJSON *tags) {
  for (size_t i = 0; i < HD_TAG_COUNT; i++) {
    const char *tag = tag_uuid(tags, hd_tag_names[i]);
    if (tag && has_tag(channel, tag)) return "hd";
  }
  const char *sd = tag_uuid(tags, SD_TAG_NAME);
  return sd && has_tag(channel, sd) ? "sd" : "unknown";
}

static void events_path(long long from, long long to, char *out, size_t size) {
  char filter[256];
  snprintf(filter, sizeof filter,
    "[{\"field\":\"stop\",\"type\":\"numeric\",\"value\":%lld,\"comparison\":\"gt\"},"
    "{\"field\":\"start\",\"type\":\"numeric\",\"value\":%lld,\"comparison\":\"lt\"}]", from, to);
  char encoded[sizeof filter * 3];
  form_encode(filter, encoded, sizeof encoded);
  snprintf(out, size, "/api/epg/events/grid?limit=%d&sort=start&dir=ASC&filter=%s", EVENT_LIMIT,
    encoded);
}

static void search_path(const char *title_text, int whole, long long now, char *out, size_t size) {
  char pattern[SEARCH_PATTERN_TEXT];
  size_t used = (size_t)snprintf(pattern, sizeof pattern, "%s", whole ? "^ *" : "");
  for (const char *at = title_text; *at && used + 6 < sizeof pattern; at++) {
    if (strchr(REGEX_SYNTAX, *at)) pattern[used++] = '\\';
    pattern[used++] = *at;
  }
  snprintf(pattern + used, sizeof pattern - used, "%s", whole ? " *$" : "");
  char title[sizeof pattern * 3];
  form_encode(pattern, title, sizeof title);
  char filter[128];
  snprintf(filter, sizeof filter,
    "[{\"field\":\"stop\",\"type\":\"numeric\",\"value\":%lld,\"comparison\":\"gt\"}]", now);
  char encoded[sizeof filter * 3];
  form_encode(filter, encoded, sizeof encoded);
  snprintf(out, size, "/api/epg/events/grid?limit=%d&sort=start&dir=ASC&title=%s&filter=%s",
    whole ? WHOLE_TITLE_LIMIT : SEARCH_LIMIT, title, encoded);
}

static void query_text(const char *query, const char *name, char *out, size_t size) {
  const size_t length = strlen(name);
  out[0] = 0;
  for (const char *at = query; at && *at; at = strchr(at, '&') ? strchr(at, '&') + 1 : NULL) {
    if (strncmp(at, name, length) || at[length] != '=') continue;
    size_t used = 0;
    for (const char *in = at + length + 1; *in && *in != '&' && used + 1 < size; in++) {
      const int escaped = *in == '%' && hex_value(in[1]) >= 0 && hex_value(in[2]) >= 0;
      const char decoded = escaped ? (char)(hex_value(in[1]) * 16 + hex_value(in[2])) : *in;
      if (escaped) in += 2;
      const char shown = decoded == '+' && !escaped ? ' ' : decoded;
      if ((unsigned char)shown >= 0x20 && shown != 0x7f) out[used++] = shown;
    }
    while (used && out[used - 1] == ' ') used--;
    out[used] = 0;
    return;
  }
}

static int hex_value(char digit) {
  if (digit >= '0' && digit <= '9') return digit - '0';
  if (digit >= 'a' && digit <= 'f') return digit - 'a' + 10;
  return digit >= 'A' && digit <= 'F' ? digit - 'A' + 10 : -1;
}

static cJSON *guide_event_json(const cJSON *entry, const cJSON *upcoming) {
  const uint32_t event_id = event_id_of(entry, "eventId");
  cJSON *json = cJSON_CreateObject();
  cJSON_AddNumberToObject(json, "id", event_id);
  cJSON_AddStringToObject(json, "channel", string_of(entry, "channelUuid"));
  cJSON_AddNumberToObject(json, "start", number_of(entry, "start"));
  cJSON_AddNumberToObject(json, "stop", number_of(entry, "stop"));
  cJSON_AddStringToObject(json, "title", string_of(entry, "title"));
  cJSON_AddStringToObject(json, "subtitle", string_of(entry, "subtitle"));
  add_mark(json, upcoming, entry);
  return json;
}

static void add_mark(cJSON *json, const cJSON *upcoming, const cJSON *event) {
  struct upcoming_entry entry;
  const cJSON *recording = guide_event_recording(upcoming, event);
  if (!recording || !read_entry(recording, &entry)) return;
  cJSON_AddStringToObject(json, "mark", entry.recording ? "recording" : "scheduled");
  cJSON_AddBoolToObject(json, "series", entry.autorec[0] != 0);
  cJSON_AddStringToObject(json, "recording_uuid", entry.uuid);
}

static int find_upcoming_event(const cJSON *upcoming, uint32_t event_id,
  struct upcoming_entry *out) {
  const cJSON *entry;
  cJSON_ArrayForEach(entry, cJSON_GetObjectItem(upcoming, "entries")) {
    if (is_off(entry)) continue;
    if (!event_id || event_id_of(entry, "broadcast") != event_id) continue;
    return read_entry(entry, out);
  }
  return 0;
}

static int find_skipped_event(const cJSON *upcoming, uint32_t event_id,
  struct upcoming_entry *out) {
  const cJSON *entry;
  cJSON_ArrayForEach(entry, cJSON_GetObjectItem(upcoming, "entries")) {
    if (!event_id || event_id_of(entry, "broadcast") != event_id) continue;
    if (!is_off(entry) || !clash_skips(string_of(entry, "uuid"))) continue;
    const int found = read_entry(entry, out);
    out->clash_skipped = 1;
    out->recording = 0;
    return found;
  }
  return 0;
}

static int read_entry(const cJSON *entry, struct upcoming_entry *out) {
  const long long now = (long long)time(NULL);
  memset(out, 0, sizeof *out);
  snprintf(out->uuid, sizeof out->uuid, "%s", string_of(entry, "uuid"));
  snprintf(out->autorec, sizeof out->autorec, "%s", string_of(entry, "autorec"));
  const char *status = string_of(entry, "sched_status");
  const int airing = number_of(entry, "start") <= now && now < number_of(entry, "stop");
  out->recording = status[0] ? !strcmp(status, "recording") : airing;
  return valid_uuid(out->uuid);
}

static int load_upcoming_event(uint32_t event_id, struct upcoming_entry *out) {
  cJSON *upcoming = tvheadend_json(UPCOMING_PATH);
  if (!upcoming) return -1;
  const int found = find_upcoming_event(upcoming, event_id, out) ||
    find_same_airing(upcoming, event_id, out);
  cJSON_Delete(upcoming);
  return found;
}

static int find_same_airing(const cJSON *upcoming, uint32_t event_id,
  struct upcoming_entry *out) {
  cJSON *loaded = guide_event_load(tvheadend_json, event_id);
  const cJSON *event = cJSON_GetArrayItem(cJSON_GetObjectItem(loaded, "entries"), 0);
  const cJSON *recording = event ? guide_event_recording(upcoming, event) : NULL;
  const int found = recording && read_entry(recording, out);
  cJSON_Delete(loaded);
  return found;
}

static int load_cancellable_event(uint32_t event_id, struct upcoming_entry *out) {
  cJSON *upcoming = tvheadend_json(UPCOMING_PATH);
  if (!upcoming) return -1;
  const int found = find_upcoming_event(upcoming, event_id, out) ||
    find_skipped_event(upcoming, event_id, out) || find_same_airing(upcoming, event_id, out);
  cJSON_Delete(upcoming);
  return found;
}

static const cJSON *find_scheduled(const cJSON *upcoming, const char *uuid) {
  const cJSON *entry = find_entry(upcoming, uuid);
  return is_off(entry) ? NULL : entry;
}

static int is_off(const cJSON *entry) {
  return cJSON_IsFalse(cJSON_GetObjectItem(entry, "enabled"));
}

static const cJSON *find_entry(const cJSON *upcoming, const char *uuid) {
  const cJSON *entry;
  cJSON_ArrayForEach(entry, cJSON_GetObjectItem(upcoming, "entries")) {
    if (number_of(entry, "duplicate") > 0) continue;
    if (!strcmp(string_of(entry, "uuid"), uuid)) return entry;
  }
  return NULL;
}

static int scheduled_now(const cJSON *entry, long long now) {
  const char *status = string_of(entry, "sched_status");
  const int airing = number_of(entry, "start") <= now && now < number_of(entry, "stop");
  return status[0] ? !strncmp(status, "recording", 9) : airing;
}

static int load_programme(uint32_t event_id, struct programme *out) {
  cJSON *loaded = guide_event_load(tvheadend_json, event_id);
  const cJSON *event = cJSON_GetArrayItem(cJSON_GetObjectItem(loaded, "entries"), 0);
  snprintf(out->title, sizeof out->title, "%s", string_of(event, "title"));
  snprintf(out->channel, sizeof out->channel, "%s", string_of(event, "channelUuid"));
  out->start = (long long)number_of(event, "start");
  out->stop = (long long)number_of(event, "stop");
  cJSON_Delete(loaded);
  return !out->title[0] || !valid_uuid(out->channel);
}

static const cJSON *find_series_rule(const cJSON *rules, const struct programme *programme) {
  const cJSON *found = NULL;
  const cJSON *rule;
  cJSON_ArrayForEach(rule, cJSON_GetObjectItem(rules, "entries")) {
    const char *channel = string_of(rule, "channel");
    const int same_channel = !channel[0] || !strcmp(channel, programme->channel);
    const int same_title = !strcasecmp(string_of(rule, "name"), programme->title);
    if (same_channel && same_title && (!found || series_rule_enabled(rule))) found = rule;
  }
  return found;
}

static int series_rule_enabled(const cJSON *rule) {
  return !cJSON_IsFalse(cJSON_GetObjectItem(rule, "enabled"));
}

static cJSON *series_rule_conf(const struct programme *programme, const char *config_uuid,
  const struct padding *padding, const char *comment) {
  static const int every_day[] = {1, 2, 3, 4, 5, 6, 7};
  char title[TEXT * 2 + sizeof SAME_SHOW_SUFFIX];
  anchored_title(programme->title, title, sizeof title);
  cJSON *conf = cJSON_CreateObject();
  cJSON_AddBoolToObject(conf, "enabled", 1);
  cJSON_AddStringToObject(conf, "name", programme->title);
  cJSON_AddStringToObject(conf, "title", title);
  cJSON_AddBoolToObject(conf, "fulltext", 0);
  cJSON_AddStringToObject(conf, "channel", programme->channel);
  cJSON_AddStringToObject(conf, "start", "Any");
  cJSON_AddStringToObject(conf, "start_window", "Any");
  cJSON_AddItemToObject(conf, "weekdays", cJSON_CreateIntArray(every_day, 7));
  cJSON_AddNumberToObject(conf, "pri", 2);
  cJSON_AddNumberToObject(conf, "record", RECORDING_RULES_RECORD_ALL);
  cJSON_AddNumberToObject(conf, "start_extra", recording_rules_padding(padding->start_early, 0));
  cJSON_AddNumberToObject(conf, "stop_extra", recording_rules_padding(padding->finish_late, 0));
  cJSON_AddNumberToObject(conf, "maxcount", 0);
  cJSON_AddStringToObject(conf, "config_name", config_uuid);
  cJSON_AddStringToObject(conf, "comment", comment);
  return conf;
}

static void anchored_title(const char *title, char *out, size_t size) {
  size_t used = 0;
  out[used++] = '^';
  for (const char *at = title; *at && used + 2 < size - sizeof SAME_SHOW_SUFFIX; at++) {
    if (strchr(REGEX_SYNTAX, *at)) out[used++] = '\\';
    out[used++] = *at;
  }
  snprintf(out + used, size - used, "%s", SAME_SHOW_SUFFIX);
}

static int find_config(char *out, size_t size) {
  out[0] = 0;
  cJSON *grid = tvheadend_json(CONFIGS_PATH);
  if (!grid) return 1;
  const cJSON *entry;
  cJSON_ArrayForEach(entry, cJSON_GetObjectItem(grid, "entries")) {
    const int is_default = !string_of(entry, "name")[0];
    if (!out[0] || is_default) snprintf(out, size, "%s", string_of(entry, "uuid"));
    if (is_default) break;
  }
  cJSON_Delete(grid);
  return !valid_uuid(out);
}

static int read_series_rules(const cJSON *rules, struct series_rule *out, int limit) {
  int count = 0;
  const cJSON *entry;
  cJSON_ArrayForEach(entry, cJSON_GetObjectItem(rules, "entries")) {
    if (count == limit) break;
    struct series_rule *rule = &out[count++];
    memset(rule, 0, sizeof *rule);
    rule->paused = cJSON_IsFalse(cJSON_GetObjectItem(entry, "enabled"));
    snprintf(rule->uuid, sizeof rule->uuid, "%s", string_of(entry, "uuid"));
    snprintf(rule->channel_uuid, sizeof rule->channel_uuid, "%s", string_of(entry, "channel"));
    rule->start_early = whole_of(entry, "start_extra");
    rule->finish_late = whole_of(entry, "stop_extra");
    rule->keep = recording_rules_keep_of(string_of(entry, "comment"));
    rule->watch = recording_rules_is_watch(string_of(entry, "comment"));
    rule->channels = recording_rules_channels_of(string_of(entry, "comment"));
    rule->skip_recorded = recording_rules_skips_recorded(string_of(entry, "comment"));
    rule->words = recording_rules_is_words(string_of(entry, "comment"));
    rule->title_named = rule->words;
    const char *name = string_of(entry, "name");
    if (name[0]) snprintf(rule->title, sizeof rule->title, "%s", name);
    else literal_title(string_of(entry, "title"), rule->title, sizeof rule->title);
  }
  return count;
}

static int add_missing_rules(const cJSON *upcoming, struct series_rule *rules, int count,
  int limit) {
  const cJSON *entry;
  cJSON_ArrayForEach(entry, cJSON_GetObjectItem(upcoming, "entries")) {
    if (count == limit) break;
    if (cJSON_IsFalse(cJSON_GetObjectItem(entry, "enabled"))) continue;
    if (number_of(entry, "duplicate") > 0) continue;
    const char *autorec = string_of(entry, "autorec");
    if (!autorec[0] || find_rule(rules, count, autorec)) continue;
    struct series_rule *rule = &rules[count++];
    memset(rule, 0, sizeof *rule);
    snprintf(rule->uuid, sizeof rule->uuid, "%s", autorec);
    snprintf(rule->channel, sizeof rule->channel, "%s", string_of(entry, "channelname"));
    rule->keep = RECORDING_RULES_KEEP_ALL;
    rule->channel_named = 1;
  }
  return count;
}

static void count_episodes(const cJSON *upcoming, struct series_rule *rules, int count) {
  const long long now = (long long)time(NULL);
  const cJSON *entry;
  cJSON_ArrayForEach(entry, cJSON_GetObjectItem(upcoming, "entries")) {
    if (cJSON_IsFalse(cJSON_GetObjectItem(entry, "enabled"))) continue;
    if (number_of(entry, "duplicate") > 0) continue;
    const char *autorec = string_of(entry, "autorec");
    struct series_rule *rule = autorec[0] ? find_rule(rules, count, autorec) : NULL;
    if (!rule) continue;
    if (!scheduled_now(entry, now) && !rule->upcoming++) {
      rule->next_start = number_of(entry, "start");
    }
    const char *title = string_of(entry, "disp_title");
    if (!rule->title_named && title[0]) {
      snprintf(rule->title, sizeof rule->title, "%s", title);
      rule->title_named = 1;
    }
    const char *channel = string_of(entry, "channelname");
    if (!rule->channel_named && rule->channel_uuid[0] && channel[0]) {
      snprintf(rule->channel, sizeof rule->channel, "%s", channel);
      rule->channel_named = 1;
    }
  }
}

static void name_rule_channels(struct series_rule *rules, int count) {
  struct guide_channel *channels = NULL;
  int channel_count = -1;
  for (int i = 0; i < count; i++) {
    struct series_rule *rule = &rules[i];
    if (rule->channel_named) continue;
    if (!rule->channel_uuid[0]) {
      snprintf(rule->channel, sizeof rule->channel, "Any channel");
      continue;
    }
    if (channel_count < 0) {
      channels = malloc(sizeof *channels * CHANNEL_LIMIT);
      channel_count = channels ? read_channels(channels, CHANNEL_LIMIT) : 0;
      if (channel_count < 0) channel_count = 0;
    }
    for (int at = 0; at < channel_count; at++) {
      if (strcmp(channels[at].uuid, rule->channel_uuid)) continue;
      snprintf(rule->channel, sizeof rule->channel, "%s", channels[at].name);
    }
  }
  free(channels);
}

static struct series_rule *find_rule(struct series_rule *rules, int count, const char *uuid) {
  for (int i = 0; i < count; i++) if (!strcmp(rules[i].uuid, uuid)) return &rules[i];
  return NULL;
}

static void literal_title(const char *pattern, char *out, size_t size) {
  size_t used = 0;
  const char *at = pattern[0] == '^' ? pattern + 1 : pattern;
  for (; *at && used + 1 < size; at++) {
    if (*at == '\\' && at[1]) {
      out[used++] = *++at;
      continue;
    }
    if (strchr("$()|[]*+?{}.", *at)) break;
    out[used++] = *at;
  }
  out[used] = 0;
}

static cJSON *scheduled_json(const cJSON *entry, long long now) {
  cJSON *json = cJSON_CreateObject();
  cJSON_AddStringToObject(json, "uuid", string_of(entry, "uuid"));
  cJSON_AddNumberToObject(json, "event_id", number_of(entry, "broadcast"));
  cJSON_AddStringToObject(json, "title", string_of(entry, "disp_title"));
  cJSON_AddStringToObject(json, "subtitle", string_of(entry, "disp_subtitle"));
  cJSON_AddStringToObject(json, "channel", string_of(entry, "channelname"));
  cJSON_AddNumberToObject(json, "start", number_of(entry, "start"));
  cJSON_AddNumberToObject(json, "stop", number_of(entry, "stop"));
  cJSON_AddStringToObject(json, "series", string_of(entry, "autorec"));
  cJSON_AddBoolToObject(json, "recording", scheduled_now(entry, now));
  cJSON_AddNumberToObject(json, "start_early", number_of(entry, "start_extra"));
  cJSON_AddNumberToObject(json, "finish_late", number_of(entry, "stop_extra"));
  cJSON_AddBoolToObject(json, "by_time", !strcmp(string_of(entry, "comment"),
    RECORD_BY_TIME_COMMENT));
  return json;
}

static cJSON *series_json(const struct series_rule *rule) {
  cJSON *json = cJSON_CreateObject();
  cJSON_AddStringToObject(json, "uuid", rule->uuid);
  cJSON_AddStringToObject(json, "title", rule->title);
  cJSON_AddStringToObject(json, "channel", rule->channel[0] ? rule->channel : "Any channel");
  cJSON_AddNumberToObject(json, "upcoming", rule->upcoming);
  cJSON_AddBoolToObject(json, "paused", rule->paused);
  cJSON_AddNumberToObject(json, "next_start", rule->next_start);
  cJSON_AddNumberToObject(json, "start_early", rule->start_early);
  cJSON_AddNumberToObject(json, "finish_late", rule->finish_late);
  cJSON_AddNumberToObject(json, "keep", rule->keep);
  cJSON_AddBoolToObject(json, "skip_recorded", rule->skip_recorded);
  cJSON_AddBoolToObject(json, "watch", rule->watch);
  cJSON_AddBoolToObject(json, "words", rule->words);
  if (rule->watch) {
    cJSON_AddStringToObject(json, "channels", recording_rules_channels_name(rule->channels));
  }
  return json;
}

static struct tv_settings read_tv_settings(void) {
  static const char *const filters[] = {"all", "hd", "sd"};
  struct tv_settings tv = {
    filters[0], 0, 0, 12, {RECORDING_RULES_START_EARLY, RECORDING_RULES_FINISH_LATE},
    RECORDING_RULES_KEEP_ALL, RECORDING_CHANNELS_BOTH,
  };
  struct upstream_response response;
  if (upstream_get(&settings->freetvboxd, "/status", &response)) return tv;
  cJSON *status = response.status == 200 ? cJSON_Parse(response.body) : NULL;
  upstream_response_free(&response);
  const cJSON *tv_settings = cJSON_GetObjectItem(status, "settings");
  const char *filter = string_of(tv_settings, "channel_filter");
  for (size_t i = 0; i < sizeof filters / sizeof filters[0]; i++) {
    if (!strcmp(filter, filters[i])) tv.channel_filter = filters[i];
  }
  if (!strcmp(string_of(tv_settings, "clock"), "24")) tv.clock = 24;
  tv.favourites_only = cJSON_IsTrue(cJSON_GetObjectItem(tv_settings, "favourites_only"));
  tv.favourites_only_radio = cJSON_IsTrue(cJSON_GetObjectItem(tv_settings,
    "favourites_only_radio"));
  tv.padding.start_early = body_number(tv_settings, "start_early", tv.padding.start_early);
  tv.padding.finish_late = body_number(tv_settings, "finish_late", tv.padding.finish_late);
  const cJSON *keep = cJSON_GetObjectItem(tv_settings, "keep_episodes");
  if (cJSON_IsNumber(keep)) tv.keep = recording_rules_keep(keep->valueint, tv.keep);
  tv.watch_channels = recording_rules_channels_named(string_of(tv_settings, "watch_channels"),
    tv.watch_channels);
  cJSON_Delete(status);
  return tv;
}

static cJSON *read_hidden_channels(void) {
  struct upstream_response response;
  if (upstream_get(&settings->freetvboxd, "/channels/hidden", &response)) return NULL;
  cJSON *hidden = response.status == 200 ? cJSON_Parse(response.body) : NULL;
  upstream_response_free(&response);
  return hidden;
}

static int channel_is_hidden(const cJSON *hidden, const char *uuid) {
  const cJSON *item;
  cJSON_ArrayForEach(item, cJSON_GetObjectItem(hidden, "channels")) {
    if (cJSON_IsString(item) && !strcmp(item->valuestring, uuid)) return 1;
  }
  return 0;
}

static int note_stopping(const char *uuid) {
  char path[PATH_TEXT];
  snprintf(path, sizeof path, "/schedule/stopping?uuid=%s", uuid);
  struct upstream_response response;
  if (upstream_get(&settings->freetvboxd, path, &response)) return -1;
  const int failed = response.status != 200;
  upstream_response_free(&response);
  return failed;
}

static void refresh_tv_schedule(void) {
  struct upstream_response response;
  if (upstream_get(&settings->freetvboxd, "/refresh/schedule", &response)) return;
  upstream_response_free(&response);
}

static int save_node(const char *uuid, const char *field, const char *value) {
  if (!valid_uuid(uuid)) return 1;
  char node[FORM_TEXT / 2];
  snprintf(node, sizeof node, "{\"uuid\":\"%s\",\"%s\":%s}", uuid, field, value);
  char form[FORM_TEXT];
  memcpy(form, "node=", 5);
  form_encode(node, form + 5, sizeof form - 5);
  return post_form("/api/idnode/save", form);
}

static int post_uuid(const char *path, const char *uuid) {
  if (!valid_uuid(uuid)) return 1;
  char form[64];
  snprintf(form, sizeof form, "uuid=%s", uuid);
  return post_form(path, form);
}

static int post_form(const char *path, const char *form) {
  struct upstream_response response;
  if (upstream_post_form(&settings->tvheadend, path, form, &response)) return 1;
  const int status = response.status;
  upstream_response_free(&response);
  printf("WEB TVHEADEND POST %s %d\n", path, status);
  return status != 200;
}

static cJSON *post_form_json(const char *path, const char *form) {
  struct upstream_response response;
  if (upstream_post_form(&settings->tvheadend, path, form, &response)) return NULL;
  cJSON *json = response.status == 200 ? cJSON_Parse(response.body) : NULL;
  printf("WEB TVHEADEND POST %s %d\n", path, response.status);
  upstream_response_free(&response);
  return json;
}

static cJSON *tvheadend_json(const char *path) {
  struct upstream_response response;
  if (upstream_get(&settings->tvheadend, path, &response)) return NULL;
  cJSON *json = response.status == 200 ? cJSON_Parse(response.body) : NULL;
  upstream_response_free(&response);
  return json;
}

static int reply_result(struct api_answer *answer, const char *result) {
  refresh_tv_schedule();
  cJSON *json = cJSON_CreateObject();
  cJSON_AddStringToObject(json, "result", result);
  return api_answer_json(answer, 200, json);
}

static int fail(struct api_answer *answer, int status, const char *message) {
  return api_answer_fail(answer, status, message);
}

static long long query_number(const char *query, const char *name, long long fallback) {
  const size_t length = strlen(name);
  for (const char *at = query; at && *at; at = strchr(at, '&') ? strchr(at, '&') + 1 : NULL) {
    if (strncmp(at, name, length) || at[length] != '=') continue;
    const char *digits = at + length + 1;
    const size_t count = strspn(digits, "0123456789");
    return count && count < 12 ? atoll(digits) : fallback;
  }
  return fallback;
}

static int parse_event_id(const char *text, uint32_t *event_id, const char **rest) {
  const size_t digits = strspn(text, "0123456789");
  if (!digits || digits > 10) return 1;
  const unsigned long long value = strtoull(text, NULL, 10);
  if (!value || value > UINT32_MAX) return 1;
  *event_id = (uint32_t)value;
  *rest = text + digits;
  return 0;
}

static int valid_uuid(const char *text) {
  return strlen(text) == UUID_HEX && strspn(text, "0123456789abcdef") == UUID_HEX;
}

static int has_tag(const cJSON *channel, const char *tag) {
  const cJSON *item;
  cJSON_ArrayForEach(item, cJSON_GetObjectItem(channel, "tags")) {
    if (cJSON_IsString(item) && !strcmp(item->valuestring, tag)) return 1;
  }
  return 0;
}

static const char *tag_uuid(const cJSON *tags, const char *name) {
  const cJSON *tag;
  cJSON_ArrayForEach(tag, cJSON_GetObjectItem(tags, "entries")) {
    if (!strcmp(string_of(tag, "name"), name)) return string_of(tag, "uuid");
  }
  return NULL;
}

static int compare_channels(const void *a, const void *b) {
  const int left = ((const struct guide_channel *)a)->number;
  const int right = ((const struct guide_channel *)b)->number;
  return (left > right) - (left < right);
}

static int compare_rules(const void *a, const void *b) {
  const struct series_rule *left = a;
  const struct series_rule *right = b;
  if (left->paused != right->paused) return left->paused ? 1 : -1;
  if (!left->upcoming != !right->upcoming) return left->upcoming ? -1 : 1;
  if (left->next_start != right->next_start) return left->next_start < right->next_start ? -1 : 1;
  return strcasecmp(left->title, right->title);
}

static void form_encode(const char *text, char *out, size_t size) {
  static const char hex[] = "0123456789ABCDEF";
  size_t used = 0;
  for (const unsigned char *at = (const unsigned char *)text; *at && used + 4 < size; at++) {
    const int plain = isalnum(*at) || *at == '-' || *at == '_' || *at == '.' || *at == '~';
    if (plain) {
      out[used++] = (char)*at;
      continue;
    }
    out[used++] = '%';
    out[used++] = hex[*at >> 4];
    out[used++] = hex[*at & 15];
  }
  out[used] = 0;
}

static const char *string_of(const cJSON *object, const char *name) {
  const cJSON *item = cJSON_GetObjectItem(object, name);
  return cJSON_IsString(item) ? item->valuestring : "";
}

static double number_of(const cJSON *object, const char *name) {
  const cJSON *item = cJSON_GetObjectItem(object, name);
  return cJSON_IsNumber(item) && fabs(item->valuedouble) <= LARGEST_NUMBER ? item->valuedouble : 0;
}

static int whole_of(const cJSON *object, const char *name) {
  const cJSON *item = cJSON_GetObjectItem(object, name);
  return cJSON_IsNumber(item) ? item->valueint : 0;
}

static uint32_t event_id_of(const cJSON *object, const char *name) {
  const double value = number_of(object, name);
  return value >= 0 && value <= UINT32_MAX ? (uint32_t)value : 0;
}

static int starts_with(const char *text, const char *prefix) {
  return !strncmp(text, prefix, strlen(prefix));
}
