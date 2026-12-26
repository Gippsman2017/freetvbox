#include <stdio.h>
#include <string.h>
#include <strings.h>
#include "cancel_recording.h"
#include "recording_rules.h"
#include "watch_words.h"

#define UPCOMING_PATH "/api/dvr/entry/grid_upcoming?limit=1000"
#define RULES_PATH "/api/dvr/autorec/grid?limit=1000"
#define SAVE_PATH "/api/idnode/save"
#define DELETE_PATH "/api/idnode/delete"
#define OPEN_QUOTE "\xe2\x80\x9c"
#define CLOSE_QUOTE "\xe2\x80\x9d"
#define SAME_SHOW_SUFFIX "( ?[-:(].*)?$"
#define FORM_TEXT 160

static enum cancel_result turn_off_and_remove(const struct cancel_port *port, const cJSON *entry);
static int turn_off(const struct cancel_port *port, const char *uuid);
static int remove_entry(const struct cancel_port *port, const char *uuid);
static int series_can_book_again(const struct cancel_port *port, const cJSON *entry);
static int rule_can_want(const cJSON *rule, const cJSON *entry);
static int pattern_is_name(const char *pattern, const char *name);
static int name_fits(const char *name, const char *title);
static int words_fit(const cJSON *rule, const cJSON *entry);
static const cJSON *entry_with_uuid(const cJSON *grid, const char *uuid);
static int is_recording(const cJSON *entry);
static int is_off(const cJSON *entry);
static const char *text_of(const cJSON *object, const char *name);

enum cancel_result cancel_recording(const struct cancel_port *port, const char *uuid) {
  cJSON *upcoming = port->get(UPCOMING_PATH);
  if (!upcoming) return CANCEL_FAILED;
  const cJSON *entry = entry_with_uuid(upcoming, uuid);
  const enum cancel_result result = !entry ? CANCEL_GONE
    : is_recording(entry) ? CANCEL_ALREADY_RECORDING : turn_off_and_remove(port, entry);
  cJSON_Delete(upcoming);
  printf("CANCEL_RECORDING UUID=%s RESULT=%d\n", uuid, (int)result);
  return result;
}

static enum cancel_result turn_off_and_remove(const struct cancel_port *port, const cJSON *entry) {
  const char *uuid = text_of(entry, "uuid");
  const int refused = turn_off(port, uuid);
  cJSON *upcoming = port->get(UPCOMING_PATH);
  const cJSON *left = entry_with_uuid(upcoming, uuid);
  enum cancel_result result = refused ? CANCEL_FAILED : CANCEL_DONE;
  if (upcoming && !left) result = refused ? CANCEL_GONE : CANCEL_DONE;
  if (left && !is_off(left)) result = is_recording(left) ? CANCEL_ALREADY_RECORDING : CANCEL_FAILED;
  if (is_off(left)) {
    result = CANCEL_DONE;
    if (!is_recording(left) && !series_can_book_again(port, left)) remove_entry(port, uuid);
  }
  cJSON_Delete(upcoming);
  return result;
}

static int turn_off(const struct cancel_port *port, const char *uuid) {
  char form[FORM_TEXT];
  snprintf(form, sizeof form,
    "node=%%7B%%22uuid%%22%%3A%%22%s%%22%%2C%%22enabled%%22%%3Afalse%%7D", uuid);
  return port->post(SAVE_PATH, form);
}

static int remove_entry(const struct cancel_port *port, const char *uuid) {
  char form[FORM_TEXT];
  snprintf(form, sizeof form, "uuid=%s", uuid);
  const int failed = port->post(DELETE_PATH, form);
  if (failed) printf("CANCEL_RECORDING LEFT_OFF UUID=%s\n", uuid);
  return failed;
}

static int series_can_book_again(const struct cancel_port *port, const cJSON *entry) {
  if (text_of(entry, "autorec")[0]) return 1;
  const cJSON *broadcast = cJSON_GetObjectItem(entry, "broadcast");
  if (!cJSON_IsNumber(broadcast) || broadcast->valuedouble <= 0) return 0;
  cJSON *rules = port->get(RULES_PATH);
  int wanted = !rules;
  const cJSON *rule;
  cJSON_ArrayForEach(rule, cJSON_GetObjectItem(rules, "entries")) {
    wanted |= rule_can_want(rule, entry);
  }
  cJSON_Delete(rules);
  return wanted;
}

static int rule_can_want(const cJSON *rule, const cJSON *entry) {
  if (is_off(rule)) return 0;
  const char *channel = text_of(rule, "channel");
  if (channel[0] && strcmp(channel, text_of(entry, "channel"))) return 0;
  if (recording_rules_is_words(text_of(rule, "comment"))) return words_fit(rule, entry);
  const char *name = text_of(rule, "name");
  return !pattern_is_name(text_of(rule, "title"), name) ||
    name_fits(name, text_of(entry, "disp_title"));
}

static int pattern_is_name(const char *pattern, const char *name) {
  if (!name[0] || *pattern++ != '^') return 0;
  for (const char *at = name; *at; at++, pattern++) {
    if (*pattern == '\\') pattern++;
    if (*pattern != *at) return 0;
  }
  return !strcmp(pattern, SAME_SHOW_SUFFIX);
}

static int name_fits(const char *name, const char *title) {
  const size_t length = strlen(name);
  if (strncasecmp(name, title, length)) return 0;
  const char *rest = title + length;
  if (!rest[0]) return 1;
  if (rest[0] == ' ') rest++;
  return rest[0] && strchr("-:(", rest[0]) != NULL;
}

static int words_fit(const cJSON *rule, const cJSON *entry) {
  static const char *const fields[] = {"disp_title", "disp_subtitle", "disp_summary",
    "disp_description", "disp_extratext"};
  const char *open = strstr(text_of(rule, "name"), OPEN_QUOTE);
  const char *close = open ? strstr(open, CLOSE_QUOTE) : NULL;
  if (!close) return 1;
  char words[WATCH_WORDS_NAME_SIZE];
  const char *start = open + strlen(OPEN_QUOTE);
  snprintf(words, sizeof words, "%.*s", (int)(close - start), start);
  char pattern[WATCH_WORDS_PATTERN_SIZE];
  watch_words_pattern(words, pattern, sizeof pattern);
  if (strcmp(pattern, text_of(rule, "title"))) return 1;
  for (size_t i = 0; i < sizeof fields / sizeof fields[0]; i++) {
    if (watch_words_match(words, text_of(entry, fields[i]))) return 1;
  }
  return 0;
}

static const cJSON *entry_with_uuid(const cJSON *grid, const char *uuid) {
  const cJSON *entry;
  cJSON_ArrayForEach(entry, cJSON_GetObjectItem(grid, "entries")) {
    if (!strcmp(text_of(entry, "uuid"), uuid)) return entry;
  }
  return NULL;
}

static int is_recording(const cJSON *entry) {
  return !strncmp(text_of(entry, "sched_status"), "recording", 9);
}

static int is_off(const cJSON *entry) {
  return cJSON_IsFalse(cJSON_GetObjectItem(entry, "enabled"));
}

static const char *text_of(const cJSON *object, const char *name) {
  const cJSON *item = cJSON_GetObjectItem(object, name);
  return cJSON_IsString(item) ? item->valuestring : "";
}
