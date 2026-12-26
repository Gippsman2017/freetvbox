#include <ctype.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include "media_api.h"
#include "media_helper.h"
#include "media_home.h"
#include "media_progress.h"
#include "player.h"

#define PATH_CHARACTERS "/._-~"
#define ENCODED_LIMIT (MEDIA_PATH_LIMIT * 3)

static const char *const kind_names[] = {"folder", "video", "music", "photo", "other"};
static const char *const order_names[] = {"name", "newest", "size"};

static cJSON *entry_json(const char *folder, const struct media_entry *entry, int name_is_path);
static void add_progress(cJSON *item, int64_t bytes, const char *path);
static cJSON *tracks_json(const struct media_track *tracks, int count);
static int text_of(const cJSON *object, const char *name, char *out, size_t size);
static int number_of(const cJSON *object, const char *name, int missing);
static int wants_pause(void);
static int hex_digit(char letter);
static char *print_and_free(cJSON *root);

int media_target_read(const cJSON *request, struct media_target *target) {
  char encoded[ENCODED_LIMIT] = "";
  if (text_of(request, "place", target->place, sizeof target->place)) return -1;
  if (cJSON_GetObjectItemCaseSensitive(request, "path") &&
    text_of(request, "path", encoded, sizeof encoded)) return -1;
  return media_path_decode(encoded, target->path, sizeof target->path);
}

void media_path_encode(const char *path, char *out, size_t size) {
  size_t used = 0;
  for (const unsigned char *at = (const unsigned char *)path; *at && used + 4 < size; at++) {
    if (isalnum(*at) || strchr(PATH_CHARACTERS, *at)) out[used++] = (char)*at;
    else used += (size_t)snprintf(out + used, size - used, "%%%02X", *at);
  }
  out[used] = 0;
}

int media_path_decode(const char *text, char *out, size_t size) {
  size_t used = 0;
  while (*text) {
    if (used + 1 >= size) return -1;
    if (*text != '%') {
      out[used++] = *text++;
      continue;
    }
    const int high = hex_digit(text[1]);
    const int low = high < 0 ? -1 : hex_digit(text[2]);
    if (low < 0 || !(high | low)) return -1;
    out[used++] = (char)(high << 4 | low);
    text += 3;
  }
  out[used] = 0;
  return 0;
}

char *media_places_json(void) {
  const struct media_place_sources sources = media_places_of_box();
  struct media_place places[MEDIA_PLACE_LIMIT];
  const int count = media_places_read(&sources, places, MEDIA_PLACE_LIMIT);
  cJSON *root = cJSON_CreateObject();
  cJSON_AddBoolToObject(root, "ready", media_helper_ready());
  cJSON_AddBoolToObject(root, "searching", media_home_searching());
  cJSON *list = cJSON_AddArrayToObject(root, "places");
  for (int i = 0; i < count; i++) {
    cJSON *item = cJSON_CreateObject();
    cJSON_AddStringToObject(item, "id", places[i].id);
    cJSON_AddStringToObject(item, "kind", places[i].kind == MEDIA_PLACE_USB ? "usb" : "home");
    cJSON_AddStringToObject(item, "name", places[i].name);
    cJSON_AddBoolToObject(item, "opened_before", places[i].opened_before);
    cJSON_AddStringToObject(item, "maker", places[i].maker);
    cJSON_AddNumberToObject(item, "bytes", (double)places[i].bytes);
    cJSON_AddBoolToObject(item, "readable", places[i].readable);
    cJSON_AddStringToObject(item, "format", places[i].format);
    cJSON_AddItemToArray(list, item);
  }
  return print_and_free(root);
}

char *media_list_json(const cJSON *request, int *status) {
  struct media_target target;
  char wanted[16] = "name";
  text_of(request, "order", wanted, sizeof wanted);
  int order = 0;
  while (order < 3 && strcmp(order_names[order], wanted)) order++;
  if (media_target_read(request, &target) || order == 3) {
    return media_answer_json(MEDIA_NOT_FOUND, status);
  }
  const struct media_place_sources sources = media_places_of_box();
  struct media_listing listing;
  const enum media_answer answer = media_place_list(&sources, target.place, target.path,
    (enum media_order)order, &listing);
  if (answer != MEDIA_OK) return media_answer_json(answer, status);
  const int offset = number_of(request, "offset", 0);
  const int asked = number_of(request, "limit", MEDIA_LIST_PAGE);
  const int limit = asked > 0 && asked < MEDIA_LIST_PAGE ? asked : MEDIA_LIST_PAGE;
  cJSON *root = cJSON_CreateObject();
  cJSON_AddNumberToObject(root, "count", listing.count);
  cJSON_AddBoolToObject(root, "more", listing.more);
  cJSON_AddBoolToObject(root, "has_games", listing.has_games);
  cJSON *entries = cJSON_AddArrayToObject(root, "entries");
  for (int i = offset < 0 ? 0 : offset; i < listing.count && i - offset < limit; i++) {
    cJSON_AddItemToArray(entries, entry_json(target.path, &listing.entries[i],
      listing.names_are_paths));
  }
  media_listing_free(&listing);
  *status = 200;
  return print_and_free(root);
}

char *media_facts_json(const struct media_facts *facts, int64_t bytes) {
  cJSON *root = cJSON_CreateObject();
  cJSON_AddStringToObject(root, "kind", kind_names[facts->kind]);
  cJSON_AddBoolToObject(root, "plays", facts->plays);
  cJSON_AddStringToObject(root, "refusal", facts->refusal);
  cJSON_AddNumberToObject(root, "length_ms", facts->length_ms);
  cJSON_AddStringToObject(root, "title", facts->title);
  cJSON_AddStringToObject(root, "artist", facts->artist);
  cJSON_AddStringToObject(root, "album", facts->album);
  cJSON_AddStringToObject(root, "video_codec", facts->video_codec);
  cJSON_AddNumberToObject(root, "width", facts->width);
  cJSON_AddNumberToObject(root, "height", facts->height);
  cJSON_AddBoolToObject(root, "waits_for_box_test", facts->waits_for_box_test);
  cJSON_AddBoolToObject(root, "sound_plays", facts->first_audio >= 0 || !facts->audio_count);
  cJSON_AddItemToObject(root, "audio", tracks_json(facts->audio, facts->audio_count));
  cJSON_AddItemToObject(root, "subtitles", tracks_json(facts->subtitles, facts->subtitle_count));
  cJSON_AddBoolToObject(root, "subtitle_file", facts->subtitle_file);
  add_progress(root, bytes, facts->name);
  return print_and_free(root);
}

char *media_now_json(void) {
  static const char *const states[] = {"idle", "starting", "playing", "failed", "paused",
    "starting"};
  struct player_view view;
  player_read(&view);
  cJSON *root = cJSON_CreateObject();
  cJSON_AddNumberToObject(root, "request", view.request);
  cJSON_AddStringToObject(root, "state", states[view.state]);
  cJSON_AddStringToObject(root, "message", view.message);
  cJSON_AddNumberToObject(root, "position_request", view.position_request);
  cJSON_AddNumberToObject(root, "position_ms", view.position_ms);
  cJSON_AddNumberToObject(root, "length_ms", view.total_ms);
  cJSON_AddNumberToObject(root, "ended_request", view.ended_request);
  cJSON_AddNumberToObject(root, "audio", view.choices.current);
  return print_and_free(root);
}

char *media_answer_json(enum media_answer answer, int *status) {
  static const char *const words[] = {"ok", "not_found", "gone", "unreadable", "no_memory",
    "locked"};
  *status = answer == MEDIA_OK ? 200 : answer == MEDIA_NO_MEMORY ? 503 : 404;
  cJSON *root = cJSON_CreateObject();
  cJSON_AddStringToObject(root, "error", words[answer]);
  return print_and_free(root);
}

int media_control(const cJSON *request) {
  char action[16];
  char place[MEDIA_PLACE_ID];
  if (text_of(request, "action", action, sizeof action)) return -1;
  const int value = number_of(request, "value", 0);
  if (!strcmp(action, "pause")) player_set_paused(number_of(request, "value", !wants_pause()) != 0);
  else if (!strcmp(action, "skip")) player_skip(value);
  else if (!strcmp(action, "seek") && value >= 0) player_seek_media((unsigned)value);
  else if (!strcmp(action, "audio")) player_set_audio_track(value);
  else if (!strcmp(action, "subtitles")) player_choose_subtitles(value);
  else if (!strcmp(action, "stop")) player_stop();
  else if (!strcmp(action, "search")) media_home_search();
  else if (!strcmp(action, "forget") && !text_of(request, "place", place, sizeof place)) {
    return media_home_forget(place);
  } else return -1;
  return 0;
}

static int wants_pause(void) {
  struct player_view view;
  player_read(&view);
  return view.wanted_paused;
}

static cJSON *entry_json(const char *folder, const struct media_entry *entry, int name_is_path) {
  char path[MEDIA_PATH_LIMIT + MEDIA_NAME_LIMIT];
  char encoded[ENCODED_LIMIT + MEDIA_NAME_LIMIT * 3];
  char shown[MEDIA_SHOWN_NAME_LIMIT];
  const int in_folder = folder[0] && !name_is_path;
  snprintf(path, sizeof path, "%s%s%s", in_folder ? folder : "", in_folder ? "/" : "",
    entry->name);
  media_path_encode(path, encoded, sizeof encoded);
  const char *name = entry->title ? entry->title : entry->name;
  media_shown_name(name, shown, sizeof shown);
  cJSON *item = cJSON_CreateObject();
  cJSON_AddStringToObject(item, "name", shown);
  cJSON_AddStringToObject(item, "path", encoded);
  cJSON_AddStringToObject(item, "kind", kind_names[entry->kind]);
  cJSON_AddNumberToObject(item, "bytes", (double)entry->bytes);
  cJSON_AddNumberToObject(item, "modified", (double)entry->modified);
  if (entry->children >= 0) cJSON_AddNumberToObject(item, "children", entry->children);
  if (entry->kind == MEDIA_VIDEO || entry->kind == MEDIA_MUSIC) {
    if (entry->artist) cJSON_AddStringToObject(item, "artist", entry->artist);
    if (entry->album) cJSON_AddStringToObject(item, "album", entry->album);
    if (entry->seconds) cJSON_AddNumberToObject(item, "seconds", entry->seconds);
    add_progress(item, entry->bytes, name);
  }
  return item;
}

static void add_progress(cJSON *item, int64_t bytes, const char *path) {
  struct media_progress progress;
  if (!media_progress_find(bytes, path, &progress)) return;
  cJSON *watched = cJSON_AddObjectToObject(item, "progress");
  cJSON_AddNumberToObject(watched, "position_seconds", progress.position_seconds);
  cJSON_AddNumberToObject(watched, "length_seconds", progress.length_seconds);
  cJSON_AddBoolToObject(watched, "finished", progress.finished);
  cJSON_AddStringToObject(watched, "refusal", progress.refusal);
}

static cJSON *tracks_json(const struct media_track *tracks, int count) {
  cJSON *list = cJSON_CreateArray();
  for (int i = 0; i < count; i++) {
    cJSON *item = cJSON_CreateObject();
    cJSON_AddStringToObject(item, "codec", tracks[i].codec);
    cJSON_AddStringToObject(item, "language", tracks[i].language);
    cJSON_AddStringToObject(item, "title", tracks[i].title);
    cJSON_AddNumberToObject(item, "channels", tracks[i].channels);
    cJSON_AddBoolToObject(item, "plays", tracks[i].plays);
    cJSON_AddItemToArray(list, item);
  }
  return list;
}

static int text_of(const cJSON *object, const char *name, char *out, size_t size) {
  const cJSON *item = cJSON_GetObjectItemCaseSensitive(object, name);
  if (!cJSON_IsString(item) || strlen(item->valuestring) >= size) return -1;
  snprintf(out, size, "%s", item->valuestring);
  return 0;
}

static int number_of(const cJSON *object, const char *name, int missing) {
  const cJSON *item = cJSON_GetObjectItemCaseSensitive(object, name);
  return cJSON_IsNumber(item) ? item->valueint : missing;
}

static int hex_digit(char letter) {
  if (letter >= '0' && letter <= '9') return letter - '0';
  const char lower = (char)tolower((unsigned char)letter);
  return lower >= 'a' && lower <= 'f' ? lower - 'a' + 10 : -1;
}

static char *print_and_free(cJSON *root) {
  char *text = cJSON_PrintUnformatted(root);
  cJSON_Delete(root);
  return text;
}
