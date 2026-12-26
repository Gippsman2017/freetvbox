#include <pthread.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <unistd.h>
#include "../freetvboxd/cjson/cJSON.h"
#include "http.h"
#include "satip_setup.h"

#define RTSP_PORT 9983
#define BOX_NETWORK "Freetvbox"
#define ADMIN_USERNAME "admin"
#define LOOPBACK_PREFIX "127.0.0.0/8"
#define LIVE_CHANNELS_COMMENT "Freetvbox: live channels for players on the home network"
#define SERVER_NAME "Freetvbox Live TV"
#define DEFAULT_SERVER_NAME "Tvheadend"
#define CONFIG_LOAD "/api/config/load"
#define CONFIG_SAVE "/api/config/save"
#define SATIP_CONFIG_LOAD "/api/satips/config/load"
#define SATIP_CONFIG_SAVE "/api/satips/config/save"
#define NETWORK_GRID "/api/mpegts/network/grid?limit=100"
#define ACCESS_GRID "/api/access/entry/grid?limit=500"
#define ACCESS_CREATE "/api/access/entry/create"
#define IDNODE_SAVE "/api/idnode/save"
#define SUBSCRIPTIONS "/api/status/subscriptions"
#define RETRY_SECONDS 10
#define TRIES 360
#define UPDATE_TRIAL "/root/freetvbox/update/trial"
#define SETUP_PENDING "tvheadend-setup.pending"
#define SETUP_DONE "tvheadend-setup.done"
#define MARKER_PATH 512
#define GUIDE_GRAB_TITLE "epggrab"
#define PREFIX_TEXT 512
#define FORM_TEXT 4096

static struct upstream target;
static char restart_command[256];
static char markers[MARKER_PATH];
static int restart_needed;

static void *keep_trying(void *unused);
static int set_up(const struct upstream *tvheadend);
static int home_prefixes(const char *admin_prefixes, char *out, size_t size);
static int ensure_rtsp_port(const struct upstream *tvheadend);
static int ensure_server_name(const struct upstream *tvheadend);
static int restart_when_idle(const struct upstream *tvheadend);
static int install_finished(void);
static int marker_present(const char *name);
static int tvheadend_idle(const struct upstream *tvheadend);
static int ensure_network_source(const struct upstream *tvheadend);
static int ensure_live_access(const struct upstream *tvheadend);
static const cJSON *param_value(const cJSON *config, const char *id);
static int has_live_entry(const cJSON *entries);
static const char *admin_prefixes_of(const cJSON *entries);
static cJSON *live_access_conf(const char *home_prefixes);
static int post_json(const struct upstream *tvheadend, const char *path, const char *field,
  cJSON *value);
static cJSON *get_json(const struct upstream *tvheadend, const char *path);
static const char *text_of(const cJSON *object, const char *name);

void satip_setup_start(const struct upstream *tvheadend, const char *tvheadend_restart,
  const char *setup_markers) {
  target = *tvheadend;
  snprintf(restart_command, sizeof restart_command, "%s", tvheadend_restart);
  snprintf(markers, sizeof markers, "%s", setup_markers);
  pthread_t thread;
  pthread_attr_t attributes;
  pthread_attr_init(&attributes);
  pthread_attr_setdetachstate(&attributes, PTHREAD_CREATE_DETACHED);
  if (pthread_create(&thread, &attributes, keep_trying, NULL)) {
    printf("WEB SATIP_SETUP FAILED to start\n");
  }
  pthread_attr_destroy(&attributes);
}

static void *keep_trying(void *unused) {
  (void)unused;
  for (int try = 0; try < TRIES; try++) {
    if (!set_up(&target)) {
      printf("WEB SATIP_SETUP READY\n");
      return NULL;
    }
    sleep(RETRY_SECONDS);
  }
  printf("WEB SATIP_SETUP GAVE_UP\n");
  return NULL;
}

static int set_up(const struct upstream *tvheadend) {
  const int failed = ensure_server_name(tvheadend) | ensure_rtsp_port(tvheadend) |
    ensure_network_source(tvheadend) | ensure_live_access(tvheadend);
  if (failed) return -1;
  return restart_when_idle(tvheadend);
}

static int home_prefixes(const char *admin_prefixes, char *out, size_t size) {
  char copy[PREFIX_TEXT];
  snprintf(copy, sizeof copy, "%s", admin_prefixes ? admin_prefixes : "");
  size_t used = 0;
  out[0] = 0;
  char *saved = NULL;
  for (char *prefix = strtok_r(copy, ", ", &saved); prefix;
    prefix = strtok_r(NULL, ", ", &saved)) {
    if (!strncmp(prefix, "127.", 4) || !strncmp(prefix, "0.0.0.0", 7)) continue;
    const int written = snprintf(out + used, size - used, "%s%s", used ? "," : "", prefix);
    if (written < 0 || (size_t)written >= size - used) return -1;
    used += (size_t)written;
  }
  return used ? 0 : -1;
}

static int ensure_rtsp_port(const struct upstream *tvheadend) {
  cJSON *config = get_json(tvheadend, SATIP_CONFIG_LOAD);
  if (!config) return -1;
  const cJSON *value = param_value(config, "satip_rtsp");
  const int port = !value ? -1 : cJSON_IsNumber(value) ? value->valueint : 0;
  cJSON_Delete(config);
  if (port > 0) return 0;
  if (port < 0) return -1;
  cJSON *node = cJSON_CreateObject();
  cJSON_AddNumberToObject(node, "satip_rtsp", RTSP_PORT);
  const int failed = post_json(tvheadend, SATIP_CONFIG_SAVE, "node", node);
  printf("WEB SATIP_SETUP RTSP_PORT=%d%s\n", RTSP_PORT, failed ? " FAILED" : "");
  restart_needed = !failed;
  return failed;
}

static int ensure_server_name(const struct upstream *tvheadend) {
  cJSON *config = get_json(tvheadend, CONFIG_LOAD);
  if (!config) return -1;
  const cJSON *value = param_value(config, "server_name");
  const char *name = cJSON_IsString(value) ? value->valuestring : "";
  const int unnamed = !name[0] || !strcmp(name, DEFAULT_SERVER_NAME);
  cJSON_Delete(config);
  if (!unnamed) return 0;
  cJSON *node = cJSON_CreateObject();
  cJSON_AddStringToObject(node, "server_name", SERVER_NAME);
  const int failed = post_json(tvheadend, CONFIG_SAVE, "node", node);
  printf("WEB SATIP_SETUP SERVER_NAME=%s%s\n", SERVER_NAME, failed ? " FAILED" : "");
  return failed;
}

static int restart_when_idle(const struct upstream *tvheadend) {
  if (!restart_needed) return 0;
  if (!access(UPDATE_TRIAL, F_OK) || !install_finished()) return -1;
  if (!tvheadend_idle(tvheadend)) return -1;
  restart_needed = 0;
  const int status = system(restart_command);
  printf("WEB SATIP_SETUP TVHEADEND_RESTART status=%d\n", status);
  return -1;
}

static int install_finished(void) {
  return marker_present(SETUP_DONE) || !marker_present(SETUP_PENDING);
}

static int marker_present(const char *name) {
  char path[MARKER_PATH + 64];
  snprintf(path, sizeof path, "%s/%s", markers, name);
  return !access(path, F_OK);
}

static int ensure_network_source(const struct upstream *tvheadend) {
  cJSON *grid = get_json(tvheadend, NETWORK_GRID);
  if (!grid) return -1;
  int failed = 0;
  int found = 0;
  const cJSON *network;
  cJSON_ArrayForEach(network, cJSON_GetObjectItem(grid, "entries")) {
    if (strcmp(text_of(network, "networkname"), BOX_NETWORK)) continue;
    found = 1;
    const cJSON *source = cJSON_GetObjectItem(network, "satip_source");
    if (cJSON_IsNumber(source) && source->valueint >= 1) continue;
    cJSON *node = cJSON_CreateObject();
    cJSON_AddStringToObject(node, "uuid", text_of(network, "uuid"));
    cJSON_AddNumberToObject(node, "satip_source", 1);
    const int saved = post_json(tvheadend, IDNODE_SAVE, "node", node);
    printf("WEB SATIP_SETUP NETWORK_SOURCE=1%s\n", saved ? " FAILED" : "");
    failed |= saved;
  }
  cJSON_Delete(grid);
  return failed || !found ? -1 : 0;
}

static int ensure_live_access(const struct upstream *tvheadend) {
  cJSON *grid = get_json(tvheadend, ACCESS_GRID);
  if (!grid) return -1;
  const cJSON *entries = cJSON_GetObjectItem(grid, "entries");
  char home[PREFIX_TEXT];
  const int done = has_live_entry(entries);
  const int no_home = !done && home_prefixes(admin_prefixes_of(entries), home, sizeof home);
  cJSON_Delete(grid);
  if (done) return 0;
  if (no_home) return -1;
  const int failed = post_json(tvheadend, ACCESS_CREATE, "conf", live_access_conf(home));
  printf("WEB SATIP_SETUP LIVE_ACCESS=%s%s\n", home, failed ? " FAILED" : "");
  return failed;
}

static int tvheadend_idle(const struct upstream *tvheadend) {
  cJSON *subscriptions = get_json(tvheadend, SUBSCRIPTIONS);
  const cJSON *entries = cJSON_GetObjectItem(subscriptions, "entries");
  int busy = !cJSON_IsArray(entries);
  const cJSON *entry;
  cJSON_ArrayForEach(entry, entries) busy |= !!strcmp(text_of(entry, "title"), GUIDE_GRAB_TITLE);
  cJSON_Delete(subscriptions);
  return !busy;
}

static const cJSON *param_value(const cJSON *config, const char *id) {
  const cJSON *entry = cJSON_GetArrayItem(cJSON_GetObjectItem(config, "entries"), 0);
  const cJSON *param;
  cJSON_ArrayForEach(param, cJSON_GetObjectItem(entry, "params")) {
    if (strcmp(text_of(param, "id"), id)) continue;
    const cJSON *value = cJSON_GetObjectItem(param, "value");
    return value ? value : param;
  }
  return NULL;
}

static int has_live_entry(const cJSON *entries) {
  const cJSON *entry;
  cJSON_ArrayForEach(entry, entries) {
    if (!strcmp(text_of(entry, "comment"), LIVE_CHANNELS_COMMENT)) return 1;
  }
  return 0;
}

static const char *admin_prefixes_of(const cJSON *entries) {
  const cJSON *entry;
  cJSON_ArrayForEach(entry, entries) {
    if (!strcmp(text_of(entry, "username"), ADMIN_USERNAME)) return text_of(entry, "prefix");
  }
  return NULL;
}

static cJSON *live_access_conf(const char *home_prefixes) {
  cJSON *conf = cJSON_CreateObject();
  cJSON_AddBoolToObject(conf, "enabled", 1);
  cJSON_AddStringToObject(conf, "username", "*");
  cJSON_AddStringToObject(conf, "prefix", home_prefixes);
  const char *basic[] = {"basic"};
  cJSON_AddItemToObject(conf, "streaming", cJSON_CreateStringArray(basic, 1));
  cJSON_AddItemToObject(conf, "dvr", cJSON_CreateArray());
  const char *change[] = {"change_rights"};
  cJSON_AddItemToObject(conf, "change", cJSON_CreateStringArray(change, 1));
  cJSON_AddBoolToObject(conf, "webui", 0);
  cJSON_AddBoolToObject(conf, "admin", 0);
  cJSON_AddStringToObject(conf, "comment", LIVE_CHANNELS_COMMENT);
  return conf;
}

static int post_json(const struct upstream *tvheadend, const char *path, const char *field,
  cJSON *value) {
  char *json = cJSON_PrintUnformatted(value);
  cJSON_Delete(value);
  if (!json) return -1;
  char encoded[FORM_TEXT];
  http_percent_encode(json, encoded, sizeof encoded);
  free(json);
  char form[FORM_TEXT + 16];
  snprintf(form, sizeof form, "%s=%s", field, encoded);
  struct upstream_response response;
  if (upstream_post_form(tvheadend, path, form, &response)) return -1;
  const int failed = response.status != 200;
  upstream_response_free(&response);
  return failed ? -1 : 0;
}

static cJSON *get_json(const struct upstream *tvheadend, const char *path) {
  struct upstream_response response;
  if (upstream_get(tvheadend, path, &response)) return NULL;
  cJSON *json = response.status == 200 ? cJSON_Parse(response.body) : NULL;
  upstream_response_free(&response);
  return json;
}

static const char *text_of(const cJSON *object, const char *name) {
  const cJSON *item = cJSON_GetObjectItem(object, name);
  return cJSON_IsString(item) ? item->valuestring : "";
}
