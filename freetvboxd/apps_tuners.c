#define _GNU_SOURCE
#include <pthread.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <strings.h>
#include "apps_tuners.h"
#include "tvheadend_logins_rules.h"

#define PRODUCT "freetvboxd"
#define API_VERSION 1
#define DEFAULT_NETWORK "Freetvbox"
#define BOX_MUX_URL "http://127.0.0.1:9990/mux/"
#define OFF_ERROR "Other apps are turned off on the box"
#define CHANGING_ERROR "The login for other apps is changing. Try again in a minute"
#define NO_ANSWER_ERROR "The TV service did not answer. Try again in a minute"
#define SECRET_LIMIT 128
#define CREDENTIALS_LIMIT (2 * SECRET_LIMIT + 2)
#define HD_MIN_HEIGHT 720
#define SERVICE_LIMIT 400
#define STREAM_LIMIT 24
#define HOLDER_LIMIT 16
#define BODY_LIMIT (1024 * 1024)
#define NAME_LIMIT 128
#define UUID_LIMIT 40
#define RECORDING_PREFIX "DVR:"
#define GUIDE_GRAB_TITLE "epggrab"
#define CONFIG_PATH "/api/config/load"
#define MUX_GRID_PATH "/api/mpegts/mux/grid?limit=1000"
#define SERVICE_GRID_PATH "/api/mpegts/service/grid?limit=1000"
#define CHANNEL_GRID_PATH "/api/channel/grid?limit=1000"
#define STREAMS_PATH "/api/service/streams?uuid="
#define SUBSCRIPTIONS_PATH "/api/status/subscriptions"
#define INPUTS_PATH "/api/status/inputs"

enum sign_in {
  SIGN_IN_OK,
  SIGN_IN_OFF,
  SIGN_IN_WRONG,
  SIGN_IN_CHANGING,
};

struct answer {
  int status;
  char *body;
};

struct catalogue {
  char network[NAME_LIMIT];
  cJSON *languages;
  cJSON *muxes;
  cJSON *services;
  cJSON *names;
  int64_t built_ms;
  int incomplete;
};

struct service_path {
  char network[NAME_LIMIT];
  char mux[NAME_LIMIT];
  char name[NAME_LIMIT];
};

static const int hd_types[] = {0x11, 0x19, 0x1f};
static const int radio_types[] = {0x02, 0x07, 0x0a};
static const char *const video_types[] = {
  "MPEG2VIDEO", "H264", "HEVC", "MPEG4VIDEO", "VP8", "VP9", "AV1", "THEORA",
};
static const char *const state_names[] = {"idle", "tv", "tvheadend"};

static struct apps_tuners_hooks hooks;
static pthread_mutex_t cache_lock = PTHREAD_MUTEX_INITIALIZER;
static pthread_mutex_t build_lock = PTHREAD_MUTEX_INITIALIZER;
static struct answer cached;
static int64_t cached_ms;
static struct catalogue current;

static enum sign_in check_sign_in(const char *request_text);
static int basic_credentials(const char *request_text, char *out, size_t size);
static int same_secret(const char *given, const char *wanted);
static struct answer shared_answer(void);
static int copy_cached(int fresh_only, struct answer *out);
static void keep(struct answer answer);
static struct answer build_answer(void);
static int complete_reply(const cJSON *root);
static struct answer failure(const char *message);
static cJSON *fetch(const char *path, int64_t deadline);
static void refresh_catalogue(int64_t deadline);
static int read_catalogue(struct catalogue *fresh, int64_t deadline);
static void free_catalogue(struct catalogue *catalogue);
static void read_network(const cJSON *muxes, char *out, size_t size);
static cJSON *languages_of(const cJSON *config);
static cJSON *mux_list_of(const cJSON *muxes);
static uint32_t box_frequency_of(const cJSON *mux);
static void describe_services(const cJSON *grid, const cJSON *channels, struct catalogue *fresh,
  int64_t deadline);
static cJSON *describe_service(const cJSON *entry, const char *channel, const cJSON *muxes);
static void add_picture_kind(cJSON *service, const char *uuid, const cJSON *type);
static int add_streams(cJSON *service, const char *uuid, int reuse_previous, int64_t deadline);
static cJSON *streams_of(const cJSON *list);
static cJSON *previous_streams(const char *uuid);
static int streams_were_read(const char *uuid);
static void channel_of(const cJSON *service, const cJSON *channels, char *out, size_t size);
static void add_name(cJSON *names, const cJSON *entry, const char *channel,
  const char *network, int read);
static cJSON *describe(const cJSON *subscriptions, const cJSON *inputs,
  const struct apps_tuner *tuners, int count);
static int read_tuner_states(struct apps_tuner *tuners);
static cJSON *describe_tuner(const struct apps_tuner *tuner, int repeated,
  const cJSON *subscriptions, const cJSON *inputs);
static cJSON *holders_on(const char *mux, const cJSON *subscriptions, const cJSON *inputs);
static cJSON *holder_of(const cJSON *subscription, const struct service_path *path,
  const cJSON *inputs);
static const char *kind_of(const char *title);
static const char *channel_uuid_of(const char *mux, const char *name);
static double input_weight(const char *mux, const cJSON *inputs);
static void split_service_path(const char *text, struct service_path *out);
static void copy_part(char *out, size_t size, const char *start, const char *end);
static void mux_name_of(uint32_t frequency_hz, char *out, size_t size);
static int repeats_earlier(const struct apps_tuner *tuners, int index);
static const cJSON *mux_by_uuid(const cJSON *muxes, const char *uuid);
static const cJSON *entries_of(const cJSON *grid);
static const char *text_of(const cJSON *object, const char *name);
static cJSON *number_or_null(const cJSON *item);
static cJSON *text_or_null(const char *text);
static int listed(const int *values, size_t count, int value);
static int is_video_type(const char *type);
static int plain_uuid(const char *uuid);
static char *error_json(const char *message);
static char *with_newline(char *text);
static char *response_of(int status, char *body, size_t *size);
static const char *reason_of(int status);
static int decode_base64(const char *text, size_t length, char *out, size_t size);
static int base64_value(char c);

void apps_tuners_configure(const struct apps_tuners_hooks *configured) {
  pthread_mutex_lock(&build_lock);
  pthread_mutex_lock(&cache_lock);
  hooks = *configured;
  free(cached.body);
  cached.body = NULL;
  cached.status = 0;
  cached_ms = 0;
  pthread_mutex_unlock(&cache_lock);
  free_catalogue(&current);
  pthread_mutex_unlock(&build_lock);
}

char *apps_tuners_answer(const char *method, const char *request_text, unsigned peer,
  int from_this_box, size_t *size) {
  if (!hooks.allowed_peer || !hooks.allowed_peer(peer, from_this_box)) {
    return response_of(403, error_json("Ask from the home network"), size);
  }
  if (strcmp(method, "GET")) return response_of(405, error_json("Use GET " APPS_TUNERS_PATH), size);
  const enum sign_in sign_in = check_sign_in(request_text);
  if (sign_in == SIGN_IN_OFF) return response_of(403, error_json(OFF_ERROR), size);
  if (sign_in == SIGN_IN_CHANGING) return response_of(503, error_json(CHANGING_ERROR), size);
  if (sign_in == SIGN_IN_WRONG) {
    return response_of(401, error_json("Sign in with the login for other apps"), size);
  }
  const struct answer answer = shared_answer();
  return response_of(answer.status, answer.body, size);
}

void apps_tuners_wipe(void *data, size_t size) {
  volatile unsigned char *byte = data;
  while (size--) *byte++ = 0;
}

static enum sign_in check_sign_in(const char *request_text) {
  char wanted[SECRET_LIMIT] = "";
  const enum apps_login_state state = hooks.app_password
    ? hooks.app_password(wanted, sizeof wanted)
    : APPS_LOGIN_OFF;
  if (state == APPS_LOGIN_CHANGING) {
    apps_tuners_wipe(wanted, sizeof wanted);
    return SIGN_IN_CHANGING;
  }
  if (state != APPS_LOGIN_ON || !wanted[0]) return SIGN_IN_OFF;
  char credentials[CREDENTIALS_LIMIT] = "";
  const int given = basic_credentials(request_text, credentials, sizeof credentials);
  char *colon = given ? strchr(credentials, ':') : NULL;
  if (colon) *colon = 0;
  const int user_ok = same_secret(colon ? credentials : "", LOGINS_APP_USERNAME);
  const int password_ok = same_secret(colon ? colon + 1 : "", wanted);
  apps_tuners_wipe(credentials, sizeof credentials);
  apps_tuners_wipe(wanted, sizeof wanted);
  return colon && (user_ok & password_ok) ? SIGN_IN_OK : SIGN_IN_WRONG;
}

static int basic_credentials(const char *request_text, char *out, size_t size) {
  const char *header_end = strstr(request_text, "\r\n\r\n");
  const char *header = strcasestr(request_text, "\r\nAuthorization:");
  if (!header || !header_end || header > header_end) return 0;
  const char *value = header + strlen("\r\nAuthorization:");
  value += strspn(value, " \t");
  if (strncasecmp(value, "Basic ", 6)) return 0;
  value += 6;
  value += strspn(value, " \t");
  return !decode_base64(value, strcspn(value, " \t\r\n"), out, size);
}

static int same_secret(const char *given, const char *wanted) {
  const size_t given_length = strlen(given);
  const size_t wanted_length = strlen(wanted);
  unsigned difference = given_length != wanted_length;
  for (size_t i = 0; i < SECRET_LIMIT; i++) {
    const unsigned char a = i < given_length ? (unsigned char)given[i] : 0;
    const unsigned char b = i < wanted_length ? (unsigned char)wanted[i] : 0;
    difference |= (unsigned)(a ^ b);
  }
  return difference == 0;
}

static struct answer shared_answer(void) {
  struct answer answer;
  if (copy_cached(1, &answer)) return answer;
  pthread_mutex_lock(&build_lock);
  if (!copy_cached(1, &answer)) {
    keep(build_answer());
    copy_cached(0, &answer);
  }
  pthread_mutex_unlock(&build_lock);
  return answer;
}

static int copy_cached(int fresh_only, struct answer *out) {
  pthread_mutex_lock(&cache_lock);
  const int fresh = hooks.clock_ms() - cached_ms < APPS_TUNERS_FRESH_MS;
  const int usable = cached.body && (!fresh_only || fresh);
  out->status = usable ? cached.status : 503;
  out->body = usable ? strdup(cached.body) : NULL;
  pthread_mutex_unlock(&cache_lock);
  return out->body != NULL;
}

static void keep(struct answer answer) {
  pthread_mutex_lock(&cache_lock);
  free(cached.body);
  cached = answer;
  cached_ms = hooks.clock_ms();
  pthread_mutex_unlock(&cache_lock);
}

static struct answer build_answer(void) {
  const int64_t deadline = hooks.clock_ms() + APPS_TUNERS_BUILD_MS;
  cJSON *subscriptions = fetch(SUBSCRIPTIONS_PATH, deadline);
  struct apps_tuner tuners[APPS_TUNERS_LIMIT];
  const int count = read_tuner_states(tuners);
  cJSON *inputs = entries_of(subscriptions) ? fetch(INPUTS_PATH, deadline) : NULL;
  if (entries_of(subscriptions)) refresh_catalogue(deadline);
  cJSON *root = entries_of(subscriptions) && current.services
    ? describe(subscriptions, inputs, tuners, count)
    : NULL;
  cJSON_Delete(subscriptions);
  cJSON_Delete(inputs);
  if (!complete_reply(root)) {
    const int answered = root != NULL;
    cJSON_Delete(root);
    return failure(answered ? "Out of memory" : NO_ANSWER_ERROR);
  }
  char *text = cJSON_PrintUnformatted(root);
  cJSON_Delete(root);
  if (text && strlen(text) > BODY_LIMIT) {
    free(text);
    return failure("Too many channels to list");
  }
  const struct answer answer = {200, with_newline(text)};
  return answer.body ? answer : failure("Out of memory");
}

static int read_tuner_states(struct apps_tuner *tuners) {
  const int read = hooks.read_tuners ? hooks.read_tuners(tuners, APPS_TUNERS_LIMIT) : 0;
  return read < 0 ? 0 : read > APPS_TUNERS_LIMIT ? APPS_TUNERS_LIMIT : read;
}

static int complete_reply(const cJSON *root) {
  const cJSON *tuners = cJSON_GetObjectItem(root, "tuners");
  const cJSON *count = cJSON_GetObjectItem(root, "tunerCount");
  return cJSON_IsArray(cJSON_GetObjectItem(root, "languages")) &&
    cJSON_IsArray(cJSON_GetObjectItem(root, "services")) && cJSON_IsArray(tuners) &&
    cJSON_IsNumber(count) && cJSON_GetArraySize(tuners) == count->valueint;
}

static struct answer failure(const char *message) {
  const struct answer answer = {503, error_json(message)};
  return answer;
}

static cJSON *fetch(const char *path, int64_t deadline) {
  const int64_t left = deadline - hooks.clock_ms();
  if (left <= 0) return NULL;
  return hooks.tvheadend_get(path, left < APPS_TUNERS_FETCH_MS ? (int)left : APPS_TUNERS_FETCH_MS);
}

static void refresh_catalogue(int64_t deadline) {
  const int64_t age = hooks.clock_ms() - current.built_ms;
  const int64_t keep_for = current.incomplete ? APPS_TUNERS_RETRY_MS : APPS_TUNERS_CATALOGUE_MS;
  if (current.services && age < keep_for) return;
  struct catalogue fresh;
  memset(&fresh, 0, sizeof fresh);
  if (read_catalogue(&fresh, deadline)) {
    free_catalogue(&fresh);
    return;
  }
  free_catalogue(&current);
  current = fresh;
}

static int read_catalogue(struct catalogue *fresh, int64_t deadline) {
  cJSON *muxes = fetch(MUX_GRID_PATH, deadline);
  cJSON *services = entries_of(muxes) ? fetch(SERVICE_GRID_PATH, deadline) : NULL;
  if (!entries_of(muxes) || !entries_of(services)) {
    cJSON_Delete(muxes);
    cJSON_Delete(services);
    return -1;
  }
  cJSON *channels = fetch(CHANNEL_GRID_PATH, deadline);
  cJSON *config = fetch(CONFIG_PATH, deadline);
  const int config_read = cJSON_IsArray(cJSON_GetObjectItem(config, "entries"));
  fresh->incomplete = !entries_of(channels) || !config_read;
  read_network(muxes, fresh->network, sizeof fresh->network);
  fresh->languages = config_read || !current.languages
    ? languages_of(config)
    : cJSON_Duplicate(current.languages, 1);
  fresh->muxes = mux_list_of(muxes);
  fresh->names = cJSON_CreateArray();
  fresh->services = cJSON_CreateArray();
  if (fresh->muxes && fresh->names && fresh->services) {
    describe_services(services, channels, fresh, deadline);
  }
  fresh->built_ms = hooks.clock_ms();
  cJSON_Delete(muxes);
  cJSON_Delete(services);
  cJSON_Delete(channels);
  cJSON_Delete(config);
  return fresh->languages && fresh->muxes && fresh->names && fresh->services ? 0 : -1;
}

static void free_catalogue(struct catalogue *catalogue) {
  cJSON_Delete(catalogue->languages);
  cJSON_Delete(catalogue->muxes);
  cJSON_Delete(catalogue->services);
  cJSON_Delete(catalogue->names);
  memset(catalogue, 0, sizeof *catalogue);
}

static void read_network(const cJSON *muxes, char *out, size_t size) {
  snprintf(out, size, "%s", DEFAULT_NETWORK);
  const cJSON *mux;
  cJSON_ArrayForEach(mux, entries_of(muxes)) {
    if (!box_frequency_of(mux) || !text_of(mux, "network")[0]) continue;
    snprintf(out, size, "%s", text_of(mux, "network"));
    return;
  }
}

static cJSON *languages_of(const cJSON *config) {
  cJSON *languages = cJSON_CreateArray();
  const cJSON *entry = cJSON_GetArrayItem(cJSON_GetObjectItem(config, "entries"), 0);
  const cJSON *param;
  cJSON_ArrayForEach(param, cJSON_GetObjectItem(entry, "params")) {
    if (strcmp(text_of(param, "id"), "language")) continue;
    const cJSON *language;
    cJSON_ArrayForEach(language, cJSON_GetObjectItem(param, "value")) {
      if (cJSON_IsString(language) && languages) {
        cJSON_AddItemToArray(languages, cJSON_CreateString(language->valuestring));
      }
    }
  }
  return languages;
}

static cJSON *mux_list_of(const cJSON *muxes) {
  cJSON *list = cJSON_CreateArray();
  const cJSON *mux;
  cJSON_ArrayForEach(mux, entries_of(muxes)) {
    cJSON *item = cJSON_CreateObject();
    if (!list || !item) {
      cJSON_Delete(item);
      break;
    }
    cJSON_AddStringToObject(item, "uuid", text_of(mux, "uuid"));
    cJSON_AddStringToObject(item, "name", text_of(mux, "name"));
    cJSON_AddStringToObject(item, "network", text_of(mux, "network"));
    cJSON_AddNumberToObject(item, "frequency", box_frequency_of(mux));
    cJSON_AddItemToObject(item, "onid", number_or_null(cJSON_GetObjectItem(mux, "onid")));
    cJSON_AddItemToObject(item, "tsid", number_or_null(cJSON_GetObjectItem(mux, "tsid")));
    cJSON_AddItemToArray(list, item);
  }
  return list;
}

static uint32_t box_frequency_of(const cJSON *mux) {
  const char *url = text_of(mux, "iptv_url");
  if (strncmp(url, BOX_MUX_URL, strlen(BOX_MUX_URL))) return 0;
  return (uint32_t)strtoul(url + strlen(BOX_MUX_URL), NULL, 10);
}

static void describe_services(const cJSON *grid, const cJSON *channels, struct catalogue *fresh,
  int64_t deadline) {
  const int reuse_previous = current.incomplete;
  const cJSON *entry;
  cJSON_ArrayForEach(entry, entries_of(grid)) {
    if (cJSON_GetArraySize(fresh->services) >= SERVICE_LIMIT) break;
    if (!cJSON_IsObject(entry) || cJSON_IsFalse(cJSON_GetObjectItem(entry, "enabled"))) continue;
    if (!plain_uuid(text_of(entry, "uuid"))) continue;
    char channel[UUID_LIMIT];
    channel_of(entry, channels, channel, sizeof channel);
    cJSON *service = describe_service(entry, channel, fresh->muxes);
    if (!service) break;
    const int read = add_streams(service, text_of(entry, "uuid"), reuse_previous, deadline);
    if (!read) fresh->incomplete = 1;
    cJSON_AddItemToArray(fresh->services, service);
    add_name(fresh->names, entry, channel, text_of(service, "network"), read);
  }
}

static cJSON *describe_service(const cJSON *entry, const char *channel, const cJSON *muxes) {
  cJSON *service = cJSON_CreateObject();
  if (!service) return NULL;
  const char *uuid = text_of(entry, "uuid");
  const cJSON *type = cJSON_GetObjectItem(entry, "dvb_servicetype");
  const cJSON *mux = mux_by_uuid(muxes, text_of(entry, "multiplex_uuid"));
  cJSON_AddStringToObject(service, "uuid", uuid);
  cJSON_AddItemToObject(service, "channelUuid", text_or_null(channel));
  cJSON_AddStringToObject(service, "mux", text_of(entry, "multiplex"));
  cJSON_AddItemToObject(service, "network", text_or_null(text_of(entry, "network")[0]
    ? text_of(entry, "network")
    : text_of(mux, "network")));
  cJSON_AddBoolToObject(service, "enabled", 1);
  cJSON_AddItemToObject(service, "serviceType", number_or_null(type));
  add_picture_kind(service, uuid, type);
  cJSON_AddItemToObject(service, "onid", number_or_null(cJSON_GetObjectItem(mux, "onid")));
  cJSON_AddItemToObject(service, "tsid", number_or_null(cJSON_GetObjectItem(mux, "tsid")));
  cJSON_AddItemToObject(service, "sid", number_or_null(cJSON_GetObjectItem(entry, "sid")));
  return service;
}

static void add_picture_kind(cJSON *service, const char *uuid, const cJSON *type) {
  const unsigned height = hooks.measured_height ? hooks.measured_height(uuid) : 0;
  const int dvb_type = cJSON_IsNumber(type) ? type->valueint : -1;
  const int hd = height ? height >= HD_MIN_HEIGHT : listed(hd_types, 3, dvb_type);
  cJSON_AddBoolToObject(service, "hd", hd);
  cJSON_AddBoolToObject(service, "radio", !height && listed(radio_types, 3, dvb_type));
}

static int add_streams(cJSON *service, const char *uuid, int reuse_previous, int64_t deadline) {
  cJSON *previous = previous_streams(uuid);
  const int has_previous = cJSON_GetArraySize(previous) > 0;
  if (reuse_previous && has_previous && streams_were_read(uuid)) {
    cJSON_AddItemToObject(service, "streams", previous);
    return 1;
  }
  char path[sizeof STREAMS_PATH + UUID_LIMIT];
  snprintf(path, sizeof path, "%s%s", STREAMS_PATH, uuid);
  cJSON *fetched = fetch(path, deadline);
  const cJSON *list = cJSON_GetObjectItem(fetched, "streams");
  const int read = cJSON_IsArray(list);
  cJSON *streams = read ? streams_of(list) : previous;
  if (read) cJSON_Delete(previous);
  cJSON_Delete(fetched);
  cJSON_AddItemToObject(service, "streams", streams ? streams : cJSON_CreateArray());
  return read;
}

static int streams_were_read(const char *uuid) {
  const cJSON *name;
  cJSON_ArrayForEach(name, current.names) {
    if (strcmp(text_of(name, "uuid"), uuid)) continue;
    return cJSON_IsTrue(cJSON_GetObjectItem(name, "read"));
  }
  return 0;
}

static cJSON *streams_of(const cJSON *list) {
  cJSON *streams = cJSON_CreateArray();
  const cJSON *stream;
  cJSON_ArrayForEach(stream, list) {
    if (!streams || cJSON_GetArraySize(streams) >= STREAM_LIMIT) break;
    if (!cJSON_IsNumber(cJSON_GetObjectItem(stream, "index"))) continue;
    cJSON *item = cJSON_CreateObject();
    if (!item) break;
    const char *type = text_of(stream, "type");
    cJSON_AddItemToObject(item, "pid", number_or_null(cJSON_GetObjectItem(stream, "pid")));
    cJSON_AddStringToObject(item, "type", type);
    cJSON_AddStringToObject(item, "language", text_of(stream, "language"));
    cJSON_AddItemToObject(item, "audioType",
      number_or_null(cJSON_GetObjectItem(stream, "audio_type")));
    const cJSON *height = cJSON_GetObjectItem(stream, "height");
    if (is_video_type(type)) {
      cJSON_AddItemToObject(item, "height", cJSON_IsNumber(height) && height->valuedouble > 0
        ? cJSON_CreateNumber(height->valuedouble)
        : cJSON_CreateNull());
    }
    cJSON_AddItemToArray(streams, item);
  }
  return streams;
}

static cJSON *previous_streams(const char *uuid) {
  const cJSON *service;
  cJSON_ArrayForEach(service, current.services) {
    if (strcmp(text_of(service, "uuid"), uuid)) continue;
    return cJSON_Duplicate(cJSON_GetObjectItem(service, "streams"), 1);
  }
  return NULL;
}

static void channel_of(const cJSON *service, const cJSON *channels, char *out, size_t size) {
  const char *uuid = text_of(service, "uuid");
  const cJSON *channel;
  cJSON_ArrayForEach(channel, entries_of(channels)) {
    const cJSON *linked;
    cJSON_ArrayForEach(linked, cJSON_GetObjectItem(channel, "services")) {
      if (!cJSON_IsString(linked) || strcmp(linked->valuestring, uuid)) continue;
      snprintf(out, size, "%s", text_of(channel, "uuid"));
      return;
    }
  }
  const cJSON *first = cJSON_GetArrayItem(cJSON_GetObjectItem(service, "channel"), 0);
  snprintf(out, size, "%s", cJSON_IsString(first) ? first->valuestring : "");
}

static void add_name(cJSON *names, const cJSON *entry, const char *channel,
  const char *network, int read) {
  cJSON *name = cJSON_CreateObject();
  if (!name) return;
  cJSON_AddStringToObject(name, "uuid", text_of(entry, "uuid"));
  cJSON_AddBoolToObject(name, "read", read);
  cJSON_AddStringToObject(name, "mux", text_of(entry, "multiplex"));
  cJSON_AddStringToObject(name, "name", text_of(entry, "svcname"));
  cJSON_AddStringToObject(name, "network", network);
  cJSON_AddStringToObject(name, "channelUuid", channel);
  cJSON_AddItemToArray(names, name);
}

static cJSON *describe(const cJSON *subscriptions, const cJSON *inputs,
  const struct apps_tuner *tuners, int count) {
  cJSON *root = cJSON_CreateObject();
  if (!root) return NULL;
  cJSON_AddStringToObject(root, "product", PRODUCT);
  cJSON_AddNumberToObject(root, "api", API_VERSION);
  cJSON_AddStringToObject(root, "version", hooks.version ? hooks.version : "");
  cJSON_AddStringToObject(root, "network", current.network);
  cJSON_AddNumberToObject(root, "tunerCount", count);
  cJSON_AddItemToObject(root, "languages", cJSON_Duplicate(current.languages, 1));
  cJSON *list = cJSON_AddArrayToObject(root, "tuners");
  for (int i = 0; i < count && list; i++) {
    cJSON_AddItemToArray(list, describe_tuner(&tuners[i], repeats_earlier(tuners, i),
      subscriptions, inputs));
  }
  cJSON_AddItemToObject(root, "services", cJSON_Duplicate(current.services, 1));
  return root;
}

static cJSON *describe_tuner(const struct apps_tuner *tuner, int repeated,
  const cJSON *subscriptions, const cJSON *inputs) {
  cJSON *item = cJSON_CreateObject();
  if (!item) return NULL;
  const enum apps_tuner_holder holder = tuner->holder <= APPS_TUNER_TVHEADEND
    ? tuner->holder
    : APPS_TUNER_FREE;
  cJSON_AddNumberToObject(item, "tuner", tuner->tuner);
  cJSON_AddStringToObject(item, "state", state_names[holder]);
  if (holder == APPS_TUNER_FREE) {
    cJSON_AddNullToObject(item, "mux");
    cJSON_AddNullToObject(item, "frequency");
    cJSON_AddArrayToObject(item, "holders");
    return item;
  }
  char mux[NAME_LIMIT];
  mux_name_of(tuner->frequency_hz, mux, sizeof mux);
  cJSON_AddStringToObject(item, "mux", mux);
  cJSON_AddNumberToObject(item, "frequency", tuner->frequency_hz);
  if (holder == APPS_TUNER_TV) {
    cJSON *holders = cJSON_AddArrayToObject(item, "holders");
    cJSON *tv = cJSON_CreateObject();
    cJSON_AddStringToObject(tv, "kind", "tv");
    cJSON_AddItemToArray(holders, tv);
    return item;
  }
  cJSON_AddItemToObject(item, "holders", repeated
    ? cJSON_CreateArray()
    : holders_on(mux, subscriptions, inputs));
  return item;
}

static cJSON *holders_on(const char *mux, const cJSON *subscriptions, const cJSON *inputs) {
  cJSON *holders = cJSON_CreateArray();
  const cJSON *subscription;
  cJSON_ArrayForEach(subscription, entries_of(subscriptions)) {
    if (!holders || cJSON_GetArraySize(holders) >= HOLDER_LIMIT) break;
    struct service_path path;
    split_service_path(text_of(subscription, "service"), &path);
    if (strcmp(path.mux, mux) || strcmp(path.network, current.network)) continue;
    cJSON_AddItemToArray(holders, holder_of(subscription, &path, inputs));
  }
  return holders;
}

static cJSON *holder_of(const cJSON *subscription, const struct service_path *path,
  const cJSON *inputs) {
  cJSON *holder = cJSON_CreateObject();
  if (!holder) return NULL;
  const char *title = text_of(subscription, "title");
  const cJSON *weight = cJSON_GetObjectItem(subscription, "weight");
  const double mux_weight = input_weight(path->mux, inputs);
  cJSON_AddStringToObject(holder, "kind", kind_of(title));
  cJSON_AddStringToObject(holder, "title", title);
  cJSON_AddItemToObject(holder, "channel", text_or_null(text_of(subscription, "channel")));
  cJSON_AddItemToObject(holder, "channelUuid",
    text_or_null(channel_uuid_of(path->mux, path->name)));
  cJSON_AddItemToObject(holder, "weight", cJSON_IsNumber(weight)
    ? cJSON_CreateNumber(weight->valuedouble)
    : mux_weight >= 0 ? cJSON_CreateNumber(mux_weight) : cJSON_CreateNull());
  return holder;
}

static const char *kind_of(const char *title) {
  if (!strncmp(title, RECORDING_PREFIX, strlen(RECORDING_PREFIX))) return "recording";
  if (!strcmp(title, GUIDE_GRAB_TITLE)) return "guide";
  if (!strncasecmp(title, "http", 4) || !strncasecmp(title, "streaming", 9)) return "live";
  return "other";
}

static const char *channel_uuid_of(const char *mux, const char *name) {
  if (!name[0]) return "";
  const cJSON *entry;
  cJSON_ArrayForEach(entry, current.names) {
    const char *network = text_of(entry, "network");
    if (network[0] && strcmp(network, current.network)) continue;
    if (!strcmp(text_of(entry, "mux"), mux) && !strcmp(text_of(entry, "name"), name)) {
      return text_of(entry, "channelUuid");
    }
  }
  return "";
}

static double input_weight(const char *mux, const cJSON *inputs) {
  char stream[2 * NAME_LIMIT + 8];
  snprintf(stream, sizeof stream, "%s in %s", mux, current.network);
  double weight = -1;
  const cJSON *input;
  cJSON_ArrayForEach(input, entries_of(inputs)) {
    const cJSON *value = cJSON_GetObjectItem(input, "weight");
    if (strcmp(text_of(input, "stream"), stream) || !cJSON_IsNumber(value)) continue;
    if (value->valuedouble > weight) weight = value->valuedouble;
  }
  return weight;
}

static void split_service_path(const char *text, struct service_path *out) {
  memset(out, 0, sizeof *out);
  const char *network = strchr(text, '/');
  const char *mux = network ? strchr(network + 1, '/') : NULL;
  if (!mux) return;
  copy_part(out->network, sizeof out->network, network + 1, mux);
  const char *name = strchr(mux + 1, '/');
  copy_part(out->mux, sizeof out->mux, mux + 1, name ? name : mux + 1 + strlen(mux + 1));
  if (name) snprintf(out->name, sizeof out->name, "%s", name + 1);
}

static void copy_part(char *out, size_t size, const char *start, const char *end) {
  snprintf(out, size, "%.*s", (int)(end - start), start);
}

static void mux_name_of(uint32_t frequency_hz, char *out, size_t size) {
  const cJSON *mux;
  cJSON_ArrayForEach(mux, current.muxes) {
    const cJSON *frequency = cJSON_GetObjectItem(mux, "frequency");
    if (!cJSON_IsNumber(frequency) || (uint32_t)frequency->valuedouble != frequency_hz) continue;
    if (!text_of(mux, "name")[0]) continue;
    snprintf(out, size, "%s", text_of(mux, "name"));
    return;
  }
  snprintf(out, size, "%u.%03u MHz", frequency_hz / 1000000, frequency_hz / 1000 % 1000);
}

static int repeats_earlier(const struct apps_tuner *tuners, int index) {
  for (int i = 0; i < index; i++) {
    if (tuners[i].holder == APPS_TUNER_TVHEADEND &&
      tuners[i].frequency_hz == tuners[index].frequency_hz) return 1;
  }
  return 0;
}

static const cJSON *mux_by_uuid(const cJSON *muxes, const char *uuid) {
  const cJSON *mux;
  cJSON_ArrayForEach(mux, muxes) {
    if (uuid[0] && !strcmp(text_of(mux, "uuid"), uuid)) return mux;
  }
  return NULL;
}

static const cJSON *entries_of(const cJSON *grid) {
  const cJSON *entries = cJSON_GetObjectItem(grid, "entries");
  return cJSON_IsArray(entries) ? entries : NULL;
}

static const char *text_of(const cJSON *object, const char *name) {
  const cJSON *item = cJSON_IsObject(object) ? cJSON_GetObjectItem(object, name) : NULL;
  return cJSON_IsString(item) ? item->valuestring : "";
}

static cJSON *number_or_null(const cJSON *item) {
  return cJSON_IsNumber(item) ? cJSON_CreateNumber(item->valuedouble) : cJSON_CreateNull();
}

static cJSON *text_or_null(const char *text) {
  return text[0] ? cJSON_CreateString(text) : cJSON_CreateNull();
}

static int listed(const int *values, size_t count, int value) {
  for (size_t i = 0; i < count; i++) if (values[i] == value) return 1;
  return 0;
}

static int is_video_type(const char *type) {
  for (size_t i = 0; i < sizeof video_types / sizeof video_types[0]; i++) {
    if (!strcmp(type, video_types[i])) return 1;
  }
  return 0;
}

static int plain_uuid(const char *uuid) {
  const size_t length = strlen(uuid);
  return length && length < UUID_LIMIT && strspn(uuid, "0123456789abcdefABCDEF") == length;
}

static char *error_json(const char *message) {
  const size_t size = strlen(message) + 16;
  char *json = malloc(size);
  if (json) snprintf(json, size, "{\"error\":\"%s\"}\n", message);
  return json;
}

static char *with_newline(char *text) {
  if (!text) return NULL;
  const size_t length = strlen(text);
  char *grown = realloc(text, length + 2);
  if (!grown) {
    free(text);
    return NULL;
  }
  grown[length] = '\n';
  grown[length + 1] = 0;
  return grown;
}

static char *response_of(int status, char *body, size_t *size) {
  const char *text = body ? body : "{\"error\":\"Out of memory\"}\n";
  const int shown = body ? status : 503;
  const char *challenge = shown == 401 ? "WWW-Authenticate: Basic realm=\"Freetvbox\"\r\n" : "";
  const char *allow = shown == 405 ? "Allow: GET\r\n" : "";
  const size_t length = strlen(text);
  char header[384];
  const int header_length = snprintf(header, sizeof header,
    "HTTP/1.1 %d %s\r\nContent-Type: application/json\r\nContent-Length: %zu\r\n"
    "Cache-Control: no-store\r\nConnection: close\r\n%s%s\r\n", shown, reason_of(shown), length,
    challenge, allow);
  char *response = malloc((size_t)header_length + length + 1);
  if (response) {
    memcpy(response, header, (size_t)header_length);
    memcpy(response + header_length, text, length + 1);
    *size = (size_t)header_length + length;
  }
  free(body);
  return response;
}

static const char *reason_of(int status) {
  if (status == 200) return "OK";
  if (status == 401) return "Unauthorized";
  if (status == 403) return "Forbidden";
  if (status == 405) return "Method Not Allowed";
  return "Service Unavailable";
}

static int decode_base64(const char *text, size_t length, char *out, size_t size) {
  size_t used = 0;
  unsigned bits = 0;
  int count = 0;
  for (size_t i = 0; i < length && text[i] != '='; i++) {
    const int value = base64_value(text[i]);
    if (value < 0) return -1;
    bits = (bits << 6) | (unsigned)value;
    count += 6;
    if (count < 8) continue;
    count -= 8;
    if (used + 1 >= size) return -1;
    out[used++] = (char)((bits >> count) & 255);
  }
  out[used] = 0;
  return used ? 0 : -1;
}

static int base64_value(char c) {
  if (c >= 'A' && c <= 'Z') return c - 'A';
  if (c >= 'a' && c <= 'z') return c - 'a' + 26;
  if (c >= '0' && c <= '9') return c - '0' + 52;
  if (c == '+') return 62;
  return c == '/' ? 63 : -1;
}
