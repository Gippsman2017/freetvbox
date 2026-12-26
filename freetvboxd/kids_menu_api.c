#include <stdio.h>
#include <string.h>
#include "cjson/cJSON.h"
#include "kids_menu_api.h"

#define FIELD_COUNT (int)(sizeof fields / sizeof fields[0])
#define NAME_LIMIT 6

typedef int (*read_field_fn)(const cJSON *item, struct kids_patch *patch, char *problem,
  size_t size);

struct field {
  const char *name;
  read_field_fn read;
};

static const char *const opens_names[UI_KIDS_OPENS_COUNT] = {"off", "from_menu", "power_on"};
static const char *const stop_names[UI_KIDS_STOP_COUNT] = {"stop", "finish"};
static const char *const leave_names[UI_KIDS_LEAVE_COUNT] = {"always", "set_hours"};
static const char *const limit_from_names[UI_KIDS_LIMIT_FROM_COUNT] = {"own", "shared"};
static const char *const phone_names[UI_KIDS_PHONE_COUNT] = {"limits", "chosen"};
static const char *const sharing_names[UI_KIDS_SHARING_COUNT] = {"paused", "left"};
static const char *const limit_names[UI_LIMIT_COUNT] = {"none", "g", "pg", "m", "ma15"};
static const char *const button_names[UI_KIDS_SEQUENCE_COUNT] = {
  "menu_3", "menu_text", "menu_text_info", "arrows",
};
static const char *const phase_names[] = {"full_menu", "open", "bedtime", "no_clock"};
static const char *const warning_names[] = {"none", "first", "last"};

static int read_opens(const cJSON *item, struct kids_patch *patch, char *problem, size_t size);
static int read_locked(const cJSON *item, struct kids_patch *patch, char *problem, size_t size);
static int read_buttons(const cJSON *item, struct kids_patch *patch, char *problem, size_t size);
static int read_stop(const cJSON *item, struct kids_patch *patch, char *problem, size_t size);
static int read_leave(const cJSON *item, struct kids_patch *patch, char *problem, size_t size);
static int read_limit_from(const cJSON *item, struct kids_patch *patch, char *problem,
  size_t size);
static int read_phone(const cJSON *item, struct kids_patch *patch, char *problem, size_t size);
static int read_sharing(const cJSON *item, struct kids_patch *patch, char *problem, size_t size);
static int read_limit(const cJSON *item, struct kids_patch *patch, char *problem, size_t size);
static int read_bedtime_on(const cJSON *item, struct kids_patch *patch, char *problem,
  size_t size);
static int read_weekdays(const cJSON *item, struct kids_patch *patch, char *problem, size_t size);
static int read_weekends(const cJSON *item, struct kids_patch *patch, char *problem, size_t size);
static int read_morning(const cJSON *item, struct kids_patch *patch, char *problem, size_t size);
static int read_channel(const cJSON *item, struct kids_patch *patch, char *problem, size_t size);
static int read_series(const cJSON *item, struct kids_patch *patch, char *problem, size_t size);
static int read_game(const cJSON *item, struct kids_patch *patch, char *problem, size_t size);
static int read_change(const cJSON *json, struct kids_patch *patch, char *problem, size_t size);
static int read_named(const cJSON *item, const char *const *names, int count, char *problem,
  size_t size);
static int read_time(const cJSON *item, int earliest, int latest, char *problem, size_t size);
static int read_choice(const cJSON *item, const char *name, size_t limit,
  struct kids_patch *patch, char *problem, size_t size);
static int read_pin(const cJSON *json, struct kids_request *request, char *problem, size_t size);
static int read_minutes(const cJSON *json, struct kids_request *request, char *problem,
  size_t size);
static enum kids_answer lock_answer(const struct kids_patch *patch, int pin_set,
  const struct ui_kids_rules *rules);
static void add_own_lists(cJSON *json, const struct ui_kids_rules *rules);
static void add_time(cJSON *json, const char *name, int minute);
static void add_list(cJSON *json, const char *name, const char *texts, size_t width, int count);
static int refuse(char *problem, size_t size, const char *message);

static const struct field fields[] = {
  {"opens", read_opens}, {"locked", read_locked},
  {"exit_buttons", read_buttons}, {"at_bedtime", read_stop}, {"leave_pin", read_leave},
  {"limit_from", read_limit_from}, {"phone", read_phone}, {"sharing", read_sharing},
  {"rating_limit", read_limit}, {"bedtime", read_bedtime_on},
  {"bedtime_weekdays", read_weekdays}, {"bedtime_weekends", read_weekends},
  {"morning", read_morning}, {"channel", read_channel}, {"series", read_series},
  {"game", read_game},
};

int kids_request_read(const char *body, enum kids_action action, struct kids_request *request,
  char *problem, size_t size) {
  memset(request, 0, sizeof *request);
  request->action = action;
  if (action == KIDS_READ) return 0;
  cJSON *json = body && *body ? cJSON_Parse(body) : cJSON_CreateObject();
  int failed = !cJSON_IsObject(json);
  if (failed) refuse(problem, size, "Send a JSON object");
  if (!failed) failed = read_pin(json, request, problem, size);
  if (!failed && action == KIDS_ADD_TIME) failed = read_minutes(json, request, problem, size);
  if (!failed && action == KIDS_CHANGE) {
    failed = read_change(json, &request->patch, problem, size);
  }
  const cJSON *pin = cJSON_GetObjectItem(json, "pin");
  if (cJSON_IsString(pin)) memset(pin->valuestring, 0, strlen(pin->valuestring));
  cJSON_Delete(json);
  if (failed) kids_request_wipe(request);
  return failed;
}

void kids_request_wipe(struct kids_request *request) {
  memset(request->pin, 0, sizeof request->pin);
  request->has_pin = 0;
}

enum kids_answer kids_patch_apply(const struct kids_patch *patch, int channel_blocked, int pin_set,
  struct ui_kids_rules *rules) {
  const struct ui_kids_rules *values = &patch->values;
  if (patch->has_opens) rules->opens = values->opens;
  if (patch->has_locked) rules->locked = values->locked;
  if (patch->has_buttons) rules->buttons = values->buttons;
  if (patch->has_stop) rules->stop = values->stop;
  if (patch->has_leave) rules->leave = values->leave;
  if (patch->has_limit_from) rules->limit_from = values->limit_from;
  if (patch->has_phone) rules->phone = values->phone;
  if (patch->has_sharing) rules->sharing = values->sharing;
  if (patch->has_limit) rules->limit = values->limit;
  if (patch->has_bedtime_on) rules->bedtime.on = values->bedtime.on;
  if (patch->has_weekdays) rules->bedtime.weekdays = values->bedtime.weekdays;
  if (patch->has_weekends) rules->bedtime.weekends = values->bedtime.weekends;
  if (patch->has_morning) rules->bedtime.morning = values->bedtime.morning;
  const enum kids_answer lock = lock_answer(patch, pin_set, rules);
  if (lock != KIDS_DONE) return lock;
  if (patch->has_channel && patch->chosen && channel_blocked) return KIDS_CHANNEL_BLOCKED;
  const int full =
    (patch->has_channel && ui_kids_choose_channel(rules, patch->target, patch->chosen)) ||
    (patch->has_series && ui_kids_choose_series(rules, patch->target, patch->chosen)) ||
    (patch->has_game && ui_kids_choose_game(rules, patch->target, patch->chosen));
  return full ? KIDS_LIST_FULL : KIDS_DONE;
}

char *kids_menu_json(const struct kids_request *request, int lock_on, int wait_seconds) {
  const struct ui_kids_rules *rules = &request->rules;
  const struct ui_kids_state *state = &request->state;
  cJSON *json = cJSON_CreateObject();
  cJSON_AddBoolToObject(json, "available", request->available != 0);
  cJSON_AddBoolToObject(json, "lock_on", lock_on != 0);
  cJSON_AddNumberToObject(json, "wait_seconds", wait_seconds);
  cJSON_AddStringToObject(json, "opens", opens_names[rules->opens]);
  cJSON_AddBoolToObject(json, "locked", rules->locked != 0);
  cJSON_AddBoolToObject(json, "locked_now", request->locked_now != 0);
  cJSON_AddStringToObject(json, "exit_buttons", button_names[rules->buttons]);
  add_own_lists(json, rules);
  cJSON_AddStringToObject(json, "rating_limit", limit_names[rules->limit]);
  cJSON_AddStringToObject(json, "limit_from", limit_from_names[rules->limit_from]);
  cJSON_AddBoolToObject(json, "bedtime", rules->bedtime.on != 0);
  add_time(json, "bedtime_weekdays", rules->bedtime.weekdays);
  add_time(json, "bedtime_weekends", rules->bedtime.weekends);
  add_time(json, "morning", rules->bedtime.morning);
  cJSON_AddStringToObject(json, "at_bedtime", stop_names[rules->stop]);
  cJSON_AddStringToObject(json, "leave_pin", leave_names[rules->leave]);
  cJSON_AddStringToObject(json, "phone", phone_names[rules->phone]);
  cJSON_AddStringToObject(json, "sharing", sharing_names[rules->sharing]);
  add_list(json, "channels", rules->channels[0], sizeof rules->channels[0], rules->channel_count);
  add_list(json, "series", rules->series[0], sizeof rules->series[0], rules->series_count);
  add_list(json, "games", rules->games[0], sizeof rules->games[0], rules->game_count);
  cJSON *now = cJSON_AddObjectToObject(json, "now");
  cJSON_AddStringToObject(now, "phase", phase_names[state->phase]);
  cJSON_AddStringToObject(now, "warning", warning_names[state->warning]);
  cJSON_AddBoolToObject(now, "finishing", state->finishing != 0);
  cJSON_AddBoolToObject(now, "pin_needed", request->pin_needed != 0);
  if (state->seconds_left >= 0) {
    cJSON_AddNumberToObject(now, "seconds_left", state->seconds_left);
  }
  if (state->stops_at) cJSON_AddNumberToObject(now, "stops_at", (double)state->stops_at);
  if (state->opens_at) cJSON_AddNumberToObject(now, "opens_at", (double)state->opens_at);
  char *text = cJSON_PrintUnformatted(json);
  cJSON_Delete(json);
  return text;
}

const char *kids_answer_text(enum kids_answer answer) {
  if (answer == KIDS_NOT_READY) return "The kids menu is not in this version yet";
  if (answer == KIDS_LIST_FULL) return "The list is full. Remove one first";
  if (answer == KIDS_CHANNEL_BLOCKED) return "This channel is blocked. Unblock it first";
  if (answer == KIDS_NOT_NOW) return "The kids menu is not open, or bedtime is off";
  if (answer == KIDS_NO_PIN) return "Set a Settings PIN first";
  if (answer == KIDS_LOCK_FIRST) return "Turn on the lock first";
  if (answer == KIDS_LISTS_LOADING) {
    return "The channels are still loading. Try again in 1 minute";
  }
  if (answer == KIDS_CHECKING_UPDATE) {
    return "A new version is being checked. Try again in 5 minutes";
  }
  return "Could not save the kids menu";
}

static int read_change(const cJSON *json, struct kids_patch *patch, char *problem, size_t size) {
  int changes = 0;
  for (const cJSON *item = json->child; item; item = item->next) {
    if (!strcmp(item->string, "pin")) continue;
    int at = 0;
    while (at < FIELD_COUNT && strcmp(fields[at].name, item->string)) at++;
    if (at == FIELD_COUNT) {
      snprintf(problem, size, "Unknown field %s", item->string);
      return 1;
    }
    if (fields[at].read(item, patch, problem, size)) return 1;
    changes++;
  }
  if (patch->has_channel + patch->has_series + patch->has_game > 1) {
    return refuse(problem, size, "Send one channel, series or game at a time");
  }
  return changes ? 0 : refuse(problem, size, "Send at least one setting to change");
}

static int read_opens(const cJSON *item, struct kids_patch *patch, char *problem, size_t size) {
  const int at = read_named(item, opens_names, UI_KIDS_OPENS_COUNT, problem, size);
  patch->values.opens = (enum ui_kids_opens)(at < 0 ? 0 : at);
  patch->has_opens = at >= 0;
  return at < 0;
}

static int read_locked(const cJSON *item, struct kids_patch *patch, char *problem, size_t size) {
  if (!cJSON_IsBool(item)) return refuse(problem, size, "Send locked as true or false");
  patch->values.locked = cJSON_IsTrue(item);
  patch->has_locked = 1;
  return 0;
}

static int read_buttons(const cJSON *item, struct kids_patch *patch, char *problem, size_t size) {
  const int at = read_named(item, button_names, UI_KIDS_SEQUENCE_COUNT, problem, size);
  patch->values.buttons = (enum ui_kids_sequence)(at < 0 ? 0 : at);
  patch->has_buttons = at >= 0;
  return at < 0;
}

static int read_stop(const cJSON *item, struct kids_patch *patch, char *problem, size_t size) {
  const int at = read_named(item, stop_names, UI_KIDS_STOP_COUNT, problem, size);
  patch->values.stop = (enum ui_kids_stop)(at < 0 ? 0 : at);
  patch->has_stop = at >= 0;
  return at < 0;
}

static int read_leave(const cJSON *item, struct kids_patch *patch, char *problem, size_t size) {
  const int at = read_named(item, leave_names, UI_KIDS_LEAVE_COUNT, problem, size);
  patch->values.leave = (enum ui_kids_leave)(at < 0 ? 0 : at);
  patch->has_leave = at >= 0;
  return at < 0;
}

static int read_limit_from(const cJSON *item, struct kids_patch *patch, char *problem,
  size_t size) {
  const int at = read_named(item, limit_from_names, UI_KIDS_LIMIT_FROM_COUNT, problem, size);
  patch->values.limit_from = (enum ui_kids_limit_from)(at < 0 ? 0 : at);
  patch->has_limit_from = at >= 0;
  return at < 0;
}

static int read_phone(const cJSON *item, struct kids_patch *patch, char *problem, size_t size) {
  const int at = read_named(item, phone_names, UI_KIDS_PHONE_COUNT, problem, size);
  patch->values.phone = (enum ui_kids_phone)(at < 0 ? 0 : at);
  patch->has_phone = at >= 0;
  return at < 0;
}

static int read_sharing(const cJSON *item, struct kids_patch *patch, char *problem, size_t size) {
  const int at = read_named(item, sharing_names, UI_KIDS_SHARING_COUNT, problem, size);
  patch->values.sharing = (enum ui_kids_sharing)(at < 0 ? 0 : at);
  patch->has_sharing = at >= 0;
  return at < 0;
}

static int read_limit(const cJSON *item, struct kids_patch *patch, char *problem, size_t size) {
  const int at = read_named(item, limit_names, UI_LIMIT_COUNT, problem, size);
  patch->values.limit = (enum ui_rating_limit)(at < 0 ? 0 : at);
  patch->has_limit = at >= 0;
  return at < 0;
}

static int read_bedtime_on(const cJSON *item, struct kids_patch *patch, char *problem,
  size_t size) {
  if (!cJSON_IsBool(item)) return refuse(problem, size, "Send bedtime as true or false");
  patch->values.bedtime.on = cJSON_IsTrue(item);
  patch->has_bedtime_on = 1;
  return 0;
}

static int read_weekdays(const cJSON *item, struct kids_patch *patch, char *problem,
  size_t size) {
  const int minute = read_time(item, UI_KIDS_BEDTIME_EARLIEST, UI_KIDS_BEDTIME_LATEST, problem,
    size);
  patch->values.bedtime.weekdays = minute;
  patch->has_weekdays = minute >= 0;
  return minute < 0;
}

static int read_weekends(const cJSON *item, struct kids_patch *patch, char *problem,
  size_t size) {
  const int minute = read_time(item, UI_KIDS_BEDTIME_EARLIEST, UI_KIDS_BEDTIME_LATEST, problem,
    size);
  patch->values.bedtime.weekends = minute;
  patch->has_weekends = minute >= 0;
  return minute < 0;
}

static int read_morning(const cJSON *item, struct kids_patch *patch, char *problem, size_t size) {
  const int minute = read_time(item, UI_KIDS_MORNING_EARLIEST, UI_KIDS_MORNING_LATEST, problem,
    size);
  patch->values.bedtime.morning = minute;
  patch->has_morning = minute >= 0;
  return minute < 0;
}

static int read_channel(const cJSON *item, struct kids_patch *patch, char *problem, size_t size) {
  if (read_choice(item, "uuid", UI_CHANNEL_UUID_SIZE, patch, problem, size)) return 1;
  if (strspn(patch->target, "0123456789abcdef") != strlen(patch->target)) {
    return refuse(problem, size, "Send channel as {\"uuid\": ..., \"chosen\": true}");
  }
  patch->has_channel = 1;
  return 0;
}

static int read_series(const cJSON *item, struct kids_patch *patch, char *problem, size_t size) {
  patch->has_series = !read_choice(item, "title", UI_LONG_TEXT, patch, problem, size);
  return !patch->has_series;
}

static int read_game(const cJSON *item, struct kids_patch *patch, char *problem, size_t size) {
  patch->has_game = !read_choice(item, "id", UI_GAME_PATH_TEXT, patch, problem, size);
  return !patch->has_game;
}

static int read_named(const cJSON *item, const char *const *names, int count, char *problem,
  size_t size) {
  for (int i = 0; cJSON_IsString(item) && i < count; i++) {
    if (!strcmp(item->valuestring, names[i])) return i;
  }
  int used = snprintf(problem, size, "Send %s as", item->string);
  for (int i = 0; i < count && i < NAME_LIMIT && used >= 0 && (size_t)used < size; i++) {
    used += snprintf(problem + used, size - (size_t)used, "%s %s",
      !i ? "" : i == count - 1 ? " or" : ",", names[i]);
  }
  return -1;
}

static int read_time(const cJSON *item, int earliest, int latest, char *problem, size_t size) {
  int hour = -1;
  int minute = -1;
  const char *text = cJSON_IsString(item) ? item->valuestring : "";
  const int shaped = strlen(text) == 5 && strspn(text, "0123456789") == 2 && text[2] == ':' &&
    strspn(text + 3, "0123456789") == 2 && sscanf(text, "%2d:%2d", &hour, &minute) == 2;
  const int at = hour * 60 + minute;
  if (shaped && minute < 60 && at >= earliest && at <= latest && at % UI_KIDS_TIME_STEP == 0) {
    return at;
  }
  snprintf(problem, size, "Send %s as a time from %02d:%02d to %02d:%02d in %d-minute steps",
    item->string, earliest / 60, earliest % 60, latest / 60, latest % 60, UI_KIDS_TIME_STEP);
  return -1;
}

static int read_choice(const cJSON *item, const char *name, size_t limit,
  struct kids_patch *patch, char *problem, size_t size) {
  const cJSON *target = cJSON_GetObjectItem(item, name);
  const cJSON *chosen = cJSON_GetObjectItem(item, "chosen");
  const char *text = cJSON_IsString(target) ? target->valuestring : "";
  const int valid = cJSON_IsObject(item) && text[0] && strlen(text) < limit &&
    !strpbrk(text, "\r\n") && cJSON_IsBool(chosen);
  if (!valid) {
    snprintf(problem, size, "Send %s as {\"%s\": ..., \"chosen\": true}", item->string, name);
    return 1;
  }
  snprintf(patch->target, sizeof patch->target, "%s", text);
  patch->chosen = cJSON_IsTrue(chosen);
  return 0;
}

static int read_pin(const cJSON *json, struct kids_request *request, char *problem, size_t size) {
  const cJSON *pin = cJSON_GetObjectItem(json, "pin");
  if (!pin) return 0;
  if (!cJSON_IsString(pin) || !settings_lock_valid_pin(pin->valuestring)) {
    return refuse(problem, size, "Send a pin of 4 digits");
  }
  snprintf(request->pin, sizeof request->pin, "%s", pin->valuestring);
  request->has_pin = 1;
  return 0;
}

static int read_minutes(const cJSON *json, struct kids_request *request, char *problem,
  size_t size) {
  const cJSON *minutes = cJSON_GetObjectItem(json, "minutes");
  const int value = cJSON_IsNumber(minutes) ? minutes->valueint : 0;
  if ((value != 15 && value != 30 && value != 60) || minutes->valuedouble != (double)value) {
    return refuse(problem, size, "Send minutes of 15, 30 or 60");
  }
  request->minutes = value;
  return 0;
}

static enum kids_answer lock_answer(const struct kids_patch *patch, int pin_set,
  const struct ui_kids_rules *rules) {
  const int locks = patch->has_locked && rules->locked;
  const int needs_lock = (patch->has_opens && rules->opens == UI_KIDS_AT_POWER_ON) ||
    (patch->has_bedtime_on && rules->bedtime.on);
  if (needs_lock && !rules->locked) return KIDS_LOCK_FIRST;
  return (locks || needs_lock) && !pin_set ? KIDS_NO_PIN : KIDS_DONE;
}

static void add_own_lists(cJSON *json, const struct ui_kids_rules *rules) {
  cJSON *own = cJSON_AddObjectToObject(json, "own_lists");
  cJSON_AddBoolToObject(own, "channels", rules->own_channels != 0);
  cJSON_AddBoolToObject(own, "series", rules->own_series != 0);
  cJSON_AddBoolToObject(own, "games", rules->own_games != 0);
}

static void add_time(cJSON *json, const char *name, int minute) {
  char text[16];
  snprintf(text, sizeof text, "%02d:%02d", minute / 60 % 24, minute % 60);
  cJSON_AddStringToObject(json, name, text);
}

static void add_list(cJSON *json, const char *name, const char *texts, size_t width, int count) {
  cJSON *list = cJSON_AddArrayToObject(json, name);
  for (int i = 0; i < count; i++) {
    cJSON_AddItemToArray(list, cJSON_CreateString(texts + (size_t)i * width));
  }
}

static int refuse(char *problem, size_t size, const char *message) {
  snprintf(problem, size, "%s", message);
  return 1;
}
