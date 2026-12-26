#define _GNU_SOURCE
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include "agent_api.h"
#include "cjson/cJSON.h"
#include "media_api.h"
#include "media_progress.h"
#include "ui_title_text.h"

#define SKIP_LIMIT_SECONDS 7200
#define MESSAGE_SHORTEST_SECONDS 5
#define MESSAGE_LONGEST_SECONDS 20
#define MESSAGE_USUAL_SECONDS 8
#define NOT_PRESSED -1

struct refusal {
  int status;
  const char *code;
  const char *words;
};

static const struct refusal refusals[UI_AGENT_ANSWER_COUNT] = {
  [UI_AGENT_KIDS_MENU] = {403, "kids_menu_open", "The kids menu is open on the TV"},
  [UI_AGENT_KIDS_OPEN] = {403, "kids_menu_showing",
    "The kids menu is open on the TV. Back on the remote leaves it"},
  [UI_AGENT_BLOCKED] = {403, "blocked", "Parental controls block this"},
  [UI_AGENT_PRIVATE_SCREEN] = {409, "private_screen", "Somebody uses a private page on the TV"},
  [UI_AGENT_KEY_REFUSED] = {409, "key_refused", "This key is refused on this screen"},
  [UI_AGENT_IN_STANDBY] = {409, "box_in_standby", "The box is in standby"},
  [UI_AGENT_IS_UPDATING] = {409, "updating", "An installation is running"},
  [UI_AGENT_GAME_OPEN] = {409, "game_open", "A game is open on the TV"},
  [UI_AGENT_NOTHING_PLAYS] = {409, "nothing_plays", "Nothing plays on the TV"},
  [UI_AGENT_CANNOT_PAUSE] = {409, "cannot_pause",
    "Radio and internet streams can't be paused, and live TV not yet"},
  [UI_AGENT_CANNOT_SKIP] = {409, "cannot_skip", "Live TV can go back only as far as it is stored"},
  [UI_AGENT_CANNOT_PLAY] = {409, "cannot_play", "The box can't play this"},
  [UI_AGENT_NO_CHANNEL] = {404, "no_channel", "No channel with that id"},
  [UI_AGENT_NO_RECORDING] = {404, "no_recording", "No recording with that id"},
  [UI_AGENT_PLACE_GONE] = {404, "place_gone", "That USB stick, server or file is not there"},
  [UI_AGENT_BUSY] = {503, "box_busy", "The TV screen did not answer in time"},
  [UI_AGENT_OFF] = {409, "agents_off", "Turn it on on the TV first"},
  [UI_AGENT_KEY_GONE] = {401, "wrong_key", "This key was removed. Make a new one in the web app"},
};

static int read_state(const struct agent_api_hooks *hooks, char **json);
static int play(const cJSON *body, const struct agent_api_hooks *hooks, char **json);
static int read_play(const cJSON *body, struct agent_request *request,
  struct media_target *target);
static int read_file(const struct agent_api_hooks *hooks, const struct media_target *target,
  struct agent_request *request, struct media_facts *facts, char **json);
static void name_file(const struct media_facts *facts, char *out, size_t size);
static int control(const cJSON *body, const struct agent_api_hooks *hooks, char **json);
static int stand_by(const cJSON *body, const struct agent_api_hooks *hooks, char **json);
static int press_key(const cJSON *body, const struct agent_api_hooks *hooks, char **json);
static int show_message(const cJSON *body, const struct agent_api_hooks *hooks, char **json);
static enum ui_agent_answer run(const struct agent_api_hooks *hooks,
  struct agent_request *request);
static int list_agents(char **json);
static int add_agent(const cJSON *body, const struct agent_api_hooks *hooks, char **json);
static int check_agent(const cJSON *body, const struct agent_api_hooks *hooks, char **json);
static int remove_agent(const char *id_text, char **json);
static int access_refusal(enum agent_access_answer answer, char **json);
static cJSON *playing_json(const struct ui_now_playing *playing);
static void add_text(cJSON *object, const char *name, const char *text);
static int bad_input(const char *words, char **json);
static int refuse(int status, const char *code, const char *words, char **json);
static int finish(cJSON *object, char **json);
static const char *text_of(const cJSON *object, const char *name);
static int whole_number(const cJSON *item, int *out);
static int path_is(const char *path, const char *name);

int agent_api_answer(const struct agent_api_call *call, const struct agent_api_hooks *hooks,
  char **json) {
  *json = NULL;
  const enum ui_agent_answer admission = agent_api_admission(hooks->caller);
  if (admission != UI_AGENT_OK) return agent_api_refusal(admission, json);
  const char *path = call->path + strlen(AGENT_API_PREFIX);
  const int reads = !strcmp(call->method, "GET");
  if (reads && path_is(path, "state")) return read_state(hooks, json);
  if (reads && path_is(path, "recording-states")) {
    *json = hooks->recording_states();
    return *json ? 200 : agent_api_refusal(UI_AGENT_BUSY, json);
  }
  static const struct {
    const char *name;
    int (*answer)(const cJSON *body, const struct agent_api_hooks *hooks, char **json);
  } routes[] = {
    {"play", play}, {"playback", control}, {"standby", stand_by}, {"key", press_key},
    {"message", show_message},
  };
  for (size_t i = 0; i < sizeof routes / sizeof routes[0]; i++) {
    if (strcmp(call->method, "POST") || !path_is(path, routes[i].name)) continue;
    cJSON *body = call->body ? cJSON_Parse(call->body) : NULL;
    const int status = cJSON_IsObject(body) ? routes[i].answer(body, hooks, json)
      : bad_input("Send a JSON object", json);
    cJSON_Delete(body);
    return status;
  }
  return refuse(404, "bad_input", "No such route", json);
}

int agents_api_answer(const struct agent_api_call *call, const struct agent_api_hooks *hooks,
  char **json) {
  *json = NULL;
  const char *path = call->path + strlen(AGENTS_API_PATH);
  const int posts = !strcmp(call->method, "POST");
  if (!strcmp(call->method, "GET") && path_is(path, "")) return list_agents(json);
  if (!strcmp(call->method, "DELETE") && path[0] == '/') return remove_agent(path + 1, json);
  if (!posts || (!path_is(path, "") && !path_is(path, "/check"))) {
    return refuse(404, "bad_input", "No such route", json);
  }
  cJSON *body = call->body ? cJSON_Parse(call->body) : NULL;
  const int status = path_is(path, "") ? add_agent(body, hooks, json)
    : check_agent(body, hooks, json);
  cJSON_Delete(body);
  return status;
}

void agent_api_caller(const char *request_text, char out[AGENT_CALLER_SIZE]) {
  const char *end = strstr(request_text, "\r\n\r\n");
  const char *line = strcasestr(request_text, "\r\n" AGENT_CALLER_HEADER);
  out[0] = 0;
  if (!line || (end && line >= end)) return;
  const char *id = line + 2 + strlen(AGENT_CALLER_HEADER);
  id += strspn(id, " \t");
  const size_t length = strcspn(id, " \t\r\n");
  const int shaped = length == AGENT_ID_DIGITS && strspn(id, "0123456789abcdef") == length;
  snprintf(out, AGENT_CALLER_SIZE, "%.*s", shaped ? (int)length : 1, shaped ? id : "?");
}

enum ui_agent_answer agent_api_admission(const char *caller) {
  const enum agent_access_answer answer = agent_access_admits(caller ? caller : "");
  if (answer == AGENT_ACCESS_OK) return UI_AGENT_OK;
  return answer == AGENT_ACCESS_OFF ? UI_AGENT_OFF : UI_AGENT_KEY_GONE;
}

int agent_api_refusal(enum ui_agent_answer answer, char **json) {
  const struct refusal *refusal = &refusals[answer];
  return refuse(refusal->status, refusal->code, refusal->words, json);
}

static int read_state(const struct agent_api_hooks *hooks, char **json) {
  struct agent_request request = {.action = AGENT_READ_STATE};
  const enum ui_agent_answer answer = run(hooks, &request);
  if (answer != UI_AGENT_OK) return agent_api_refusal(answer, json);
  const struct agent_state *state = &request.state;
  cJSON *object = cJSON_CreateObject();
  cJSON_AddStringToObject(object, "power", state->standing_by ? "standby" : "on");
  cJSON_AddStringToObject(object, "screen", state->screen);
  cJSON_AddBoolToObject(object, "kids_menu", state->kids_menu != 0);
  cJSON_AddBoolToObject(object, "kids_menu_locked", state->kids_menu && !state->kids_unlocked);
  cJSON_AddBoolToObject(object, "game_open", state->game_open != 0);
  cJSON_AddNumberToObject(object, "sleep_timer_minutes_left", state->sleep_minutes_left);
  if (state->pressed_seconds_ago != NOT_PRESSED) {
    cJSON_AddNumberToObject(object, "pressed_seconds_ago", state->pressed_seconds_ago);
  }
  cJSON_AddItemToObject(object, "playing", playing_json(&state->playing));
  return finish(object, json);
}

static int play(const cJSON *body, const struct agent_api_hooks *hooks, char **json) {
  struct agent_request request = {.action = AGENT_PLAY};
  struct media_target *target = calloc(1, sizeof *target);
  struct media_facts *facts = calloc(1, sizeof *facts);
  int status = 0;
  if (!target || !facts) status = agent_api_refusal(UI_AGENT_BUSY, json);
  else if (read_play(body, &request, target)) {
    status = bad_input("Send one of channel, recording, media or game", json);
  }
  char title[UI_LONG_TEXT * 2];
  if (!status && request.play.kind == UI_AGENT_PLAY_FILE) {
    status = read_file(hooks, target, &request, facts, json);
    name_file(facts, title, sizeof title);
    request.play.file.title = title;
  }
  if (!status) {
    const enum ui_agent_answer answer = run(hooks, &request);
    if (answer != UI_AGENT_OK) status = agent_api_refusal(answer, json);
  }
  free(target);
  free(facts);
  if (status) return status;
  cJSON *object = cJSON_CreateObject();
  cJSON_AddBoolToObject(object, "woke", request.woke != 0);
  cJSON_AddStringToObject(object, "replaced", request.replaced);
  cJSON_AddItemToObject(object, "playing", playing_json(&request.state.playing));
  return finish(object, json);
}

static int read_play(const cJSON *body, struct agent_request *request,
  struct media_target *target) {
  struct agent_play_order *order = &request->play;
  const char *channel = text_of(body, "channel");
  const char *recording = text_of(body, "recording");
  const char *game = text_of(body, "game");
  const cJSON *media = cJSON_GetObjectItemCaseSensitive(body, "media");
  const cJSON *from_start = cJSON_GetObjectItemCaseSensitive(body, "from_start");
  const cJSON *tv = cJSON_GetObjectItemCaseSensitive(body, "tv");
  if ((channel != NULL) + (recording != NULL) + (game != NULL) + (media != NULL) != 1) return -1;
  if ((from_start && !cJSON_IsBool(from_start)) || (tv && !cJSON_IsBool(tv))) return -1;
  order->from_start = cJSON_IsTrue(from_start);
  order->tv_wanted = !cJSON_IsFalse(tv);
  snprintf(request->by, sizeof request->by, "%s", text_of(body, "by") ? text_of(body, "by") : "");
  if (media) {
    order->kind = UI_AGENT_PLAY_FILE;
    return !cJSON_IsObject(media) || media_target_read(media, target) || !target->path[0];
  }
  if (game) {
    order->kind = UI_AGENT_PLAY_GAME;
    order->game = ui_agent_game_named(game);
    return order->game < 0;
  }
  const char *uuid = channel ? channel : recording;
  order->kind = channel ? UI_AGENT_PLAY_CHANNEL : UI_AGENT_PLAY_RECORDING;
  if (!uuid[0] || strlen(uuid) >= sizeof order->uuid) return -1;
  snprintf(order->uuid, sizeof order->uuid, "%s", uuid);
  return 0;
}

static int read_file(const struct agent_api_hooks *hooks, const struct media_target *target,
  struct agent_request *request, struct media_facts *facts, char **json) {
  struct agent_request look = {.action = AGENT_READ_STATE};
  const enum ui_agent_answer seen = run(hooks, &look);
  if (seen != UI_AGENT_OK) return agent_api_refusal(seen, json);
  if (look.state.kids_menu && !look.state.kids_unlocked) {
    return agent_api_refusal(UI_AGENT_KIDS_MENU, json);
  }
  int64_t bytes = 0;
  const enum media_answer found = hooks->read_file(target->place, target->path, facts, &bytes);
  if (found == MEDIA_NO_MEMORY) return agent_api_refusal(UI_AGENT_BUSY, json);
  if (found == MEDIA_NOT_FOUND || found == MEDIA_GONE) {
    return agent_api_refusal(UI_AGENT_PLACE_GONE, json);
  }
  const int film_or_music = facts->kind == MEDIA_VIDEO || facts->kind == MEDIA_MUSIC;
  if (found != MEDIA_OK || !facts->plays || !film_or_music) {
    cJSON *object = cJSON_CreateObject();
    cJSON_AddStringToObject(object, "error", refusals[UI_AGENT_CANNOT_PLAY].words);
    cJSON_AddStringToObject(object, "code", refusals[UI_AGENT_CANNOT_PLAY].code);
    cJSON_AddStringToObject(object, "refusal", found == MEDIA_OK && facts->refusal[0]
      ? facts->refusal : "unreadable");
    finish(object, json);
    return refusals[UI_AGENT_CANNOT_PLAY].status;
  }
  struct media_progress progress;
  const int resumes = !request->play.from_start &&
    media_progress_find(bytes, facts->name, &progress) && !progress.finished;
  request->play.file = (struct ui_media_file){
    .place = target->place, .path = target->path, .kind = (enum ui_media_kind)facts->kind,
    .bytes = bytes, .from_seconds = resumes ? progress.position_seconds : 0,
  };
  return 0;
}

static void name_file(const struct media_facts *facts, char *out, size_t size) {
  char shown[MEDIA_SHOWN_NAME_LIMIT];
  if (facts->kind == MEDIA_MUSIC && facts->title[0]) {
    snprintf(out, size, "%s", facts->title);
    return;
  }
  const char *slash = strrchr(facts->name, '/');
  media_shown_name(slash ? slash + 1 : facts->name, shown, sizeof shown);
  char *dot = strrchr(shown, '.');
  if (dot && dot != shown && media_kind_of(shown) != MEDIA_OTHER) *dot = 0;
  snprintf(out, size, "%s", shown);
}

static int control(const cJSON *body, const struct agent_api_hooks *hooks, char **json) {
  static const char *const names[] = {
    [UI_AGENT_PAUSE] = "pause", [UI_AGENT_RESUME] = "play", [UI_AGENT_STOP] = "stop",
    [UI_AGENT_SKIP] = "skip",
  };
  const char *wanted = text_of(body, "do");
  int what = 0;
  while (what < 4 && (!wanted || strcmp(names[what], wanted))) what++;
  if (what == 4) return bad_input("do is pause, play, stop or skip", json);
  struct agent_request request = {.action = AGENT_PLAYBACK,
    .playback.what = (enum ui_agent_playback)what};
  const cJSON *seconds = cJSON_GetObjectItemCaseSensitive(body, "seconds");
  int amount = 0;
  const int skippable = whole_number(seconds, &amount) && amount && amount >= -SKIP_LIMIT_SECONDS &&
    amount <= SKIP_LIMIT_SECONDS;
  if (what == UI_AGENT_SKIP && !skippable) {
    return bad_input("seconds is -7200 to 7200, and not 0", json);
  }
  request.playback.seconds = amount;
  const enum ui_agent_answer answer = run(hooks, &request);
  if (answer != UI_AGENT_OK) return agent_api_refusal(answer, json);
  cJSON *object = cJSON_CreateObject();
  cJSON_AddItemToObject(object, "playing", playing_json(&request.state.playing));
  return finish(object, json);
}

static int stand_by(const cJSON *body, const struct agent_api_hooks *hooks, char **json) {
  const cJSON *tv = cJSON_GetObjectItemCaseSensitive(body, "tv");
  if (tv && !cJSON_IsBool(tv)) return bad_input("tv is true or false", json);
  struct agent_request request = {.action = AGENT_STANDBY, .play.tv_wanted = !cJSON_IsFalse(tv)};
  const enum ui_agent_answer answer = run(hooks, &request);
  if (answer != UI_AGENT_OK) return agent_api_refusal(answer, json);
  cJSON *object = cJSON_CreateObject();
  cJSON_AddNumberToObject(object, "in_seconds", request.standby_seconds);
  return finish(object, json);
}

static int press_key(const cJSON *body, const struct agent_api_hooks *hooks, char **json) {
  const char *name = text_of(body, "key");
  struct agent_request request = {.action = AGENT_PRESS_KEY,
    .key = name ? ui_agent_key_named(name) : UI_KEY_NONE};
  if (request.key == UI_KEY_NONE) {
    return bad_input("key is up, down, left, right, ok, back, exit, guide, info, channel_up or "
      "channel_down", json);
  }
  const enum ui_agent_answer answer = run(hooks, &request);
  if (answer != UI_AGENT_OK) return agent_api_refusal(answer, json);
  cJSON *object = cJSON_CreateObject();
  cJSON_AddStringToObject(object, "pressed", name);
  return finish(object, json);
}

static int show_message(const cJSON *body, const struct agent_api_hooks *hooks, char **json) {
  const char *text = text_of(body, "text");
  const char *by = text_of(body, "by");
  const cJSON *seconds = cJSON_GetObjectItemCaseSensitive(body, "seconds");
  struct agent_request request = {.action = AGENT_SHOW_MESSAGE,
    .seconds = MESSAGE_USUAL_SECONDS};
  const int timed = !seconds || (whole_number(seconds, &request.seconds) &&
    request.seconds >= MESSAGE_SHORTEST_SECONDS && request.seconds <= MESSAGE_LONGEST_SECONDS);
  if (!timed) return bad_input("seconds is 5 to 20", json);
  const int fits = text && ui_utf8_characters(text) <= UI_AGENT_MESSAGE_CHARACTERS &&
    ui_agent_text_clean(text, request.text, sizeof request.text) > 0;
  if (!fits) return bad_input("text is 1 to 100 characters", json);
  snprintf(request.by, sizeof request.by, "%s", by ? by : "");
  const enum ui_agent_answer answer = run(hooks, &request);
  if (answer != UI_AGENT_OK) return agent_api_refusal(answer, json);
  cJSON *object = cJSON_CreateObject();
  cJSON_AddBoolToObject(object, "shown", 1);
  return finish(object, json);
}

static enum ui_agent_answer run(const struct agent_api_hooks *hooks,
  struct agent_request *request) {
  enum ui_agent_answer answer = UI_AGENT_BUSY;
  snprintf(request->caller, sizeof request->caller, "%s", hooks->caller ? hooks->caller : "");
  return hooks->run(request, &answer) ? UI_AGENT_BUSY : answer;
}

static int list_agents(char **json) {
  struct agent_access_view *view = malloc(sizeof *view);
  if (!view) return agent_api_refusal(UI_AGENT_BUSY, json);
  agent_access_view(view);
  cJSON *object = cJSON_CreateObject();
  cJSON_AddBoolToObject(object, "enabled", view->enabled != 0);
  cJSON_AddBoolToObject(object, "delete_allowed", view->delete_allowed != 0);
  cJSON *list = cJSON_AddArrayToObject(object, "agents");
  for (int i = 0; i < view->count; i++) {
    cJSON *item = cJSON_CreateObject();
    cJSON_AddStringToObject(item, "id", view->agents[i].id);
    cJSON_AddStringToObject(item, "name", view->agents[i].name);
    cJSON_AddNumberToObject(item, "added_at", (double)view->agents[i].added_at);
    cJSON_AddNumberToObject(item, "used_at", (double)view->agents[i].used_at);
    cJSON_AddItemToArray(list, item);
  }
  cJSON_AddNumberToObject(object, "limit", AGENT_LIMIT);
  free(view);
  return finish(object, json);
}

static int add_agent(const cJSON *body, const struct agent_api_hooks *hooks, char **json) {
  const char *name = text_of(body, "name");
  struct agent added;
  char key[AGENT_KEY_SIZE];
  const int fits = name && ui_utf8_characters(name) <= UI_AGENT_NAME_CHARACTERS;
  const enum agent_access_answer answer = !agent_access_enabled() ? AGENT_ACCESS_OFF
    : fits ? agent_access_add(name, hooks->now(), &added, key) : AGENT_ACCESS_BAD_NAME;
  if (answer != AGENT_ACCESS_OK) return access_refusal(answer, json);
  cJSON *object = cJSON_CreateObject();
  cJSON_AddStringToObject(object, "id", added.id);
  cJSON_AddStringToObject(object, "name", added.name);
  cJSON_AddStringToObject(object, "key", key);
  memset(key, 0, sizeof key);
  return finish(object, json);
}

static int check_agent(const cJSON *body, const struct agent_api_hooks *hooks, char **json) {
  const char *key = text_of(body, "key");
  struct agent found;
  const int64_t now = hooks->now();
  const enum agent_access_answer answer = !agent_access_enabled() ? AGENT_ACCESS_OFF
    : key ? agent_access_check(key, now, &found) : AGENT_ACCESS_UNKNOWN;
  if (answer == AGENT_ACCESS_UNKNOWN) return refuse(401, "wrong_key", "Wrong key", json);
  if (answer != AGENT_ACCESS_OK) return access_refusal(answer, json);
  cJSON *object = cJSON_CreateObject();
  cJSON_AddStringToObject(object, "id", found.id);
  cJSON_AddStringToObject(object, "name", found.name);
  cJSON_AddBoolToObject(object, "delete_allowed", agent_access_delete_allowed());
  cJSON_AddBoolToObject(object, "clock_set", now > 0);
  return finish(object, json);
}

static int remove_agent(const char *id_text, char **json) {
  char id[AGENT_ID_DIGITS + 1];
  snprintf(id, sizeof id, "%.*s", (int)strcspn(id_text, " /?"), id_text);
  const enum agent_access_answer answer = path_is(id_text, id) ? agent_access_remove(id)
    : AGENT_ACCESS_UNKNOWN;
  return answer == AGENT_ACCESS_OK ? list_agents(json) : access_refusal(answer, json);
}

static int access_refusal(enum agent_access_answer answer, char **json) {
  if (answer == AGENT_ACCESS_OFF) return agent_api_refusal(UI_AGENT_OFF, json);
  if (answer == AGENT_ACCESS_BAD_NAME) {
    return bad_input("name is 1 to 40 letters, digits and simple signs, and not like the name "
      "of the box", json);
  }
  if (answer == AGENT_ACCESS_FULL) {
    return refuse(409, "agents_full", "This box has 16 keys. Remove one first", json);
  }
  if (answer == AGENT_ACCESS_NAME_TAKEN) {
    return refuse(409, "name_taken", "Another key has that name", json);
  }
  if (answer == AGENT_ACCESS_UNKNOWN) return refuse(404, "no_agent", "No key with that id", json);
  return refuse(503, "box_busy", "The key could not be saved. Check the recordings disk", json);
}

static cJSON *playing_json(const struct ui_now_playing *playing) {
  static const char *const kinds[] = {"", "channel", "stream", "recording", "media"};
  static const char *const states[] = {"starting", "playing", "paused", "not_playing", "blocked"};
  if (playing->kind == UI_PLAYING_NOTHING) return cJSON_CreateNull();
  const int live = playing->kind == UI_PLAYING_CHANNEL || playing->kind == UI_PLAYING_STREAM;
  cJSON *object = cJSON_CreateObject();
  cJSON_AddStringToObject(object, "kind", kinds[playing->kind]);
  cJSON_AddStringToObject(object, "state", states[playing->state]);
  add_text(object, "message", playing->message);
  add_text(object, "title", playing->title);
  add_text(object, "channel", playing->channel_uuid);
  add_text(object, "channel_name", playing->channel_name);
  if (live) cJSON_AddNumberToObject(object, "number", playing->number);
  add_text(object, "recording_id", playing->recording_uuid);
  cJSON_AddBoolToObject(object, "paused", playing->paused != 0);
  if (!live && playing->length_seconds > 0) {
    cJSON_AddNumberToObject(object, "position_seconds", playing->position_seconds);
    cJSON_AddNumberToObject(object, "length_seconds", playing->length_seconds);
  }
  if (playing->kind == UI_PLAYING_CHANNEL) {
    cJSON_AddNumberToObject(object, "behind_live_seconds", playing->behind_live_seconds);
  }
  return object;
}

static void add_text(cJSON *object, const char *name, const char *text) {
  if (text[0]) cJSON_AddStringToObject(object, name, text);
}

static int bad_input(const char *words, char **json) {
  return refuse(400, "bad_input", words, json);
}

static int refuse(int status, const char *code, const char *words, char **json) {
  cJSON *object = cJSON_CreateObject();
  cJSON_AddStringToObject(object, "error", words);
  cJSON_AddStringToObject(object, "code", code);
  finish(object, json);
  return status;
}

static int finish(cJSON *object, char **json) {
  *json = cJSON_PrintUnformatted(object);
  cJSON_Delete(object);
  return 200;
}

static const char *text_of(const cJSON *object, const char *name) {
  const cJSON *item = cJSON_GetObjectItemCaseSensitive(object, name);
  return cJSON_IsString(item) ? item->valuestring : NULL;
}

static int whole_number(const cJSON *item, int *out) {
  if (!cJSON_IsNumber(item) || item->valuedouble != (double)item->valueint) return 0;
  *out = item->valueint;
  return 1;
}

static int path_is(const char *path, const char *name) {
  const size_t length = strlen(name);
  return !strncmp(path, name, length) && (path[length] == ' ' || !path[length]);
}
