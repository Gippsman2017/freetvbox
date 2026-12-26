#include <ctype.h>
#include <stdio.h>
#include <string.h>
#include "cjson/cJSON.h"
#include "tailnet.h"

static void read_program_status(const char *status_json, struct tailnet_view *view);
static int dns_label(const char *text);
static void copy_field(const cJSON *root, const char *name, char *out, size_t size);
static void add_text(cJSON *root, const char *name, const char *text);

void tailnet_view_from(const struct tailnet_facts *facts, struct tailnet_view *view) {
  memset(view, 0, sizeof *view);
  if (!facts->enabled) return;
  if (facts->kit != KIT_READY && facts->running) {
    view->state = TAILNET_STARTING;
    if (facts->status_json) read_program_status(facts->status_json, view);
    return;
  }
  if (facts->kit == KIT_FAILED) {
    view->state = TAILNET_SETUP_FAILED;
    return;
  }
  if (facts->kit != KIT_READY) {
    view->state = TAILNET_SETTING_UP;
    view->percent = facts->kit == KIT_DOWNLOADING ? facts->percent : 0;
    return;
  }
  view->state = TAILNET_STARTING;
  if (facts->running && facts->status_json) read_program_status(facts->status_json, view);
}

void tailnet_view_json(const struct tailnet_view *view, char *out, size_t size) {
  cJSON *root = cJSON_CreateObject();
  cJSON_AddStringToObject(root, "state", tailnet_state_name(view->state));
  if (view->state == TAILNET_SETTING_UP) cJSON_AddNumberToObject(root, "percent", view->percent);
  add_text(root, "account", view->account);
  add_text(root, "name", view->name);
  add_text(root, "address", view->address);
  char *text = cJSON_PrintUnformatted(root);
  snprintf(out, size, "%s", text ? text : "null");
  cJSON_free(text);
  cJSON_Delete(root);
}

void tailnet_device_name(const char *hostname, char *out, size_t size) {
  snprintf(out, size, "%s", hostname && dns_label(hostname) ? hostname : "freetvbox");
}

const char *tailnet_state_name(enum tailnet_state state) {
  static const char *const names[] = {"off", "setting-up", "setup-failed", "starting", "sign-in",
    "on"};
  return names[state];
}

static void read_program_status(const char *status_json, struct tailnet_view *view) {
  cJSON *root = cJSON_Parse(status_json);
  const cJSON *state = cJSON_GetObjectItemCaseSensitive(root, "state");
  const char *name = cJSON_IsString(state) ? state->valuestring : "";
  if (!strcmp(name, "needs-login")) {
    copy_field(root, "login_url", view->sign_in_link, sizeof view->sign_in_link);
    if (!strncmp(view->sign_in_link, "https://", 8)) view->state = TAILNET_SIGN_IN;
    else view->sign_in_link[0] = 0;
  } else if (!strcmp(name, "running")) {
    view->state = TAILNET_ON;
    copy_field(root, "account", view->account, sizeof view->account);
    copy_field(root, "name", view->name, sizeof view->name);
    copy_field(root, "address", view->address, sizeof view->address);
    copy_field(root, "home_address", view->home_address, sizeof view->home_address);
  }
  cJSON_Delete(root);
}

static int dns_label(const char *text) {
  const size_t length = strlen(text);
  if (!length || length > 63 || !islower((unsigned char)text[0]) || text[length - 1] == '-') {
    return 0;
  }
  for (size_t i = 0; i < length; i++) {
    const unsigned char letter = (unsigned char)text[i];
    if (!islower(letter) && !isdigit(letter) && letter != '-') return 0;
  }
  return 1;
}

static void copy_field(const cJSON *root, const char *name, char *out, size_t size) {
  const cJSON *item = cJSON_GetObjectItemCaseSensitive(root, name);
  if (cJSON_IsString(item) && strlen(item->valuestring) < size) {
    snprintf(out, size, "%s", item->valuestring);
  }
}

static void add_text(cJSON *root, const char *name, const char *text) {
  if (text[0]) cJSON_AddStringToObject(root, name, text);
}
