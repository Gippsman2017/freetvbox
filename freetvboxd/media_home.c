#include <inttypes.h>
#include <pthread.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <time.h>
#include "cjson/cJSON.h"
#include "durable_save.h"
#include "media_helper.h"
#include "media_home.h"

#define SERVERS_BYTES (64 * 1024)
#define LISTING_BYTES (4 * 1024 * 1024)
#define ITEM_BYTES (16 * 1024)
#define TOP_OBJECT "0"
#define SAVE_DELAY_MS 1000
#define PATH_TEXT 160
#define HASH_START 14695981039346656037ULL
#define HASH_STEP 1099511628211ULL

struct server {
  char id[MEDIA_PLACE_ID];
  char name[MEDIA_PLACE_NAME];
  char control[MEDIA_ADDRESS_LIMIT];
  int present;
  int opened;
};

static pthread_mutex_t lock = PTHREAD_MUTEX_INITIALIZER;
static struct server servers[MEDIA_HOME_LIMIT];
static int server_count;
static int searching;
static char store_path[PATH_TEXT];

static void *search(void *argument);
static int index_of(const char *id);
static void drop(int index);
static int copy_control(const char *id, char *control, size_t size);
static void note_opened(const char *id);
static void fill(FILE *file);
static char *copy_filled(const cJSON *item, const char *name);
static int add_row(const cJSON *item, struct media_entry *entry);
static enum media_kind kind_named(const char *name);
static int64_t time_of(const char *date);
static const char *text_of(const cJSON *object, const char *name);
static double number_of(const cJSON *object, const char *name);
static void host_of(const char *address, char *out, size_t size);
static char own_host[MEDIA_HOST_LIMIT];
static void server_id(const char *udn, char *out, size_t size);

void media_home_use(const char *path) {
  pthread_mutex_lock(&lock);
  snprintf(store_path, sizeof store_path, "%s", path);
  server_count = 0;
  FILE *file = fopen(path, "r");
  char line[MEDIA_ADDRESS_LIMIT + 256];
  while (file && server_count < MEDIA_HOME_LIMIT && fgets(line, sizeof line, file)) {
    line[strcspn(line, "\n")] = 0;
    char *control = strchr(line, '\t');
    char *name = control ? strchr(control + 1, '\t') : NULL;
    if (!name || strncmp(line, MEDIA_HOME_ID, strlen(MEDIA_HOME_ID))) continue;
    *control++ = 0;
    *name++ = 0;
    struct server *server = &servers[server_count++];
    memset(server, 0, sizeof *server);
    snprintf(server->id, sizeof server->id, "%s", line);
    snprintf(server->control, sizeof server->control, "%s", control);
    snprintf(server->name, sizeof server->name, "%s", name);
    server->opened = 1;
  }
  if (file) fclose(file);
  pthread_mutex_unlock(&lock);
}

void media_home_leave_out(const char *host) {
  pthread_mutex_lock(&lock);
  snprintf(own_host, sizeof own_host, "%s", host);
  pthread_mutex_unlock(&lock);
}

void media_home_search(void) {
  pthread_mutex_lock(&lock);
  const int start = !searching;
  searching = 1;
  pthread_mutex_unlock(&lock);
  pthread_t thread;
  if (!start) return;
  if (pthread_create(&thread, NULL, search, NULL)) {
    pthread_mutex_lock(&lock);
    searching = 0;
    pthread_mutex_unlock(&lock);
  } else pthread_detach(thread);
}

int media_home_searching(void) {
  pthread_mutex_lock(&lock);
  const int now = searching;
  pthread_mutex_unlock(&lock);
  return now;
}

int media_home_places(struct media_place *out, int limit) {
  pthread_mutex_lock(&lock);
  int count = 0;
  for (int i = 0; i < server_count && count < limit; i++) {
    struct media_place *place = &out[count++];
    memset(place, 0, sizeof *place);
    place->kind = MEDIA_PLACE_HOME;
    snprintf(place->id, sizeof place->id, "%s", servers[i].id);
    snprintf(place->name, sizeof place->name, "%s", servers[i].name);
    place->readable = servers[i].present;
    place->opened_before = servers[i].opened;
  }
  pthread_mutex_unlock(&lock);
  return count;
}

int media_home_present(const char *id) {
  pthread_mutex_lock(&lock);
  const int index = index_of(id);
  const int present = index >= 0 && servers[index].present;
  pthread_mutex_unlock(&lock);
  return present;
}

int media_home_forget(const char *id) {
  pthread_mutex_lock(&lock);
  const int index = index_of(id);
  if (index >= 0) {
    drop(index);
    durable_save_later(store_path, fill, SAVE_DELAY_MS);
  }
  pthread_mutex_unlock(&lock);
  return index >= 0 ? 0 : -1;
}

enum media_answer media_home_list(const char *id, const char *object, enum media_order order,
  struct media_listing *listing) {
  char control[MEDIA_ADDRESS_LIMIT];
  char host[MEDIA_HOST_LIMIT];
  memset(listing, 0, sizeof *listing);
  if (copy_control(id, control, sizeof control)) return MEDIA_GONE;
  char *text = malloc(LISTING_BYTES);
  if (!text) return MEDIA_NO_MEMORY;
  host_of(control, host, sizeof host);
  const int failed = media_helper_browse(control, host, object[0] ? object : TOP_OBJECT, 0, text,
    LISTING_BYTES);
  const enum media_answer answer = failed ? MEDIA_GONE : media_home_read_listing(text, listing);
  free(text);
  if (answer != MEDIA_OK) return answer;
  note_opened(id);
  media_listing_sort(listing, order);
  return MEDIA_OK;
}

enum media_answer media_home_find(const char *id, const char *object,
  struct media_source *source) {
  char control[MEDIA_ADDRESS_LIMIT];
  if (!object[0]) return MEDIA_NOT_FOUND;
  if (copy_control(id, control, sizeof control)) return MEDIA_GONE;
  char *text = malloc(ITEM_BYTES);
  if (!text) return MEDIA_NO_MEMORY;
  host_of(control, source->host, sizeof source->host);
  const int failed = media_helper_browse(control, source->host, object, 1, text, ITEM_BYTES);
  cJSON *root = failed ? NULL : cJSON_Parse(text);
  free(text);
  source->subtitles[0] = 0;
  if (!root) return MEDIA_GONE;
  const cJSON *item = cJSON_GetArrayItem(cJSON_GetObjectItemCaseSensitive(root, "entries"), 0);
  const char *address = text_of(item, "address");
  const int found = address[0] && strlen(address) < sizeof source->address;
  if (found) {
    snprintf(source->address, sizeof source->address, "%s", address);
    snprintf(source->name, sizeof source->name, "%.*s", (int)sizeof source->name - 1,
      text_of(item, "title"));
    source->bytes = (int64_t)number_of(item, "bytes");
    const char *subtitles = text_of(item, "subtitles");
    if (strlen(subtitles) < sizeof source->subtitles) {
      snprintf(source->subtitles, sizeof source->subtitles, "%s", subtitles);
    }
  }
  cJSON_Delete(root);
  return found ? MEDIA_OK : MEDIA_NOT_FOUND;
}

int media_home_take_servers(const char *text) {
  cJSON *root = cJSON_Parse(text);
  const cJSON *list = cJSON_GetObjectItemCaseSensitive(root, "servers");
  if (!cJSON_IsArray(list)) {
    cJSON_Delete(root);
    return -1;
  }
  pthread_mutex_lock(&lock);
  for (int i = 0; i < server_count; i++) servers[i].present = 0;
  const cJSON *item;
  cJSON_ArrayForEach(item, list) {
    char id[MEDIA_PLACE_ID];
    char host[MEDIA_HOST_LIMIT];
    const char *control = text_of(item, "control");
    host_of(control, host, sizeof host);
    if (own_host[0] && !strcmp(host, own_host)) continue;
    if (!text_of(item, "id")[0] || !control[0] || strlen(control) >= MEDIA_ADDRESS_LIMIT) continue;
    server_id(text_of(item, "id"), id, sizeof id);
    int index = index_of(id);
    if (index < 0 && server_count == MEDIA_HOME_LIMIT) continue;
    if (index < 0) {
      index = server_count++;
      memset(&servers[index], 0, sizeof servers[index]);
    }
    struct server *server = &servers[index];
    snprintf(server->id, sizeof server->id, "%s", id);
    snprintf(server->control, sizeof server->control, "%s", control);
    char name[MEDIA_PLACE_NAME];
    snprintf(name, sizeof name, "%.*s", (int)sizeof name - 1, text_of(item, "name"));
    media_shown_name(name, server->name, sizeof server->name);
    server->present = 1;
  }
  for (int i = server_count - 1; i >= 0; i--) {
    if (!servers[i].present && !servers[i].opened) drop(i);
  }
  pthread_mutex_unlock(&lock);
  cJSON_Delete(root);
  return 0;
}

enum media_answer media_home_read_listing(const char *text, struct media_listing *listing) {
  memset(listing, 0, sizeof *listing);
  cJSON *root = cJSON_Parse(text);
  const cJSON *list = cJSON_GetObjectItemCaseSensitive(root, "entries");
  if (!cJSON_IsArray(list)) {
    cJSON_Delete(root);
    return MEDIA_UNREADABLE;
  }
  const int count = cJSON_GetArraySize(list);
  listing->names_are_paths = 1;
  listing->more = cJSON_IsTrue(cJSON_GetObjectItemCaseSensitive(root, "more"));
  listing->entries = calloc((size_t)count + 1, sizeof listing->entries[0]);
  enum media_answer answer = listing->entries ? MEDIA_OK : MEDIA_NO_MEMORY;
  const cJSON *item;
  cJSON_ArrayForEach(item, list) {
    if (answer != MEDIA_OK || listing->count == MEDIA_LIST_LIMIT) break;
    const int added = add_row(item, &listing->entries[listing->count]);
    if (added < 0) answer = MEDIA_NO_MEMORY;
    if (added > 0) listing->count++;
  }
  cJSON_Delete(root);
  if (answer != MEDIA_OK) media_listing_free(listing);
  return answer;
}

static void *search(void *argument) {
  (void)argument;
  char *text = malloc(SERVERS_BYTES);
  const int failed = !text || media_helper_servers(text, SERVERS_BYTES) ||
    media_home_take_servers(text);
  free(text);
  pthread_mutex_lock(&lock);
  searching = 0;
  const int count = server_count;
  pthread_mutex_unlock(&lock);
  printf("FREETVBOXD MEDIA HOME SEARCH FAILED=%d SERVERS=%d\n", failed, count);
  return NULL;
}

static int index_of(const char *id) {
  for (int i = 0; i < server_count; i++) if (!strcmp(servers[i].id, id)) return i;
  return -1;
}

static void drop(int index) {
  memmove(&servers[index], &servers[index + 1],
    (size_t)(server_count - index - 1) * sizeof servers[0]);
  server_count--;
}

static int copy_control(const char *id, char *control, size_t size) {
  pthread_mutex_lock(&lock);
  const int index = index_of(id);
  if (index >= 0) snprintf(control, size, "%s", servers[index].control);
  pthread_mutex_unlock(&lock);
  return index >= 0 ? 0 : -1;
}

static void note_opened(const char *id) {
  pthread_mutex_lock(&lock);
  const int index = index_of(id);
  if (index >= 0) {
    servers[index].present = 1;
    if (!servers[index].opened) durable_save_later(store_path, fill, SAVE_DELAY_MS);
    servers[index].opened = 1;
  }
  pthread_mutex_unlock(&lock);
}

static void fill(FILE *file) {
  pthread_mutex_lock(&lock);
  for (int i = 0; i < server_count; i++) {
    if (!servers[i].opened || strpbrk(servers[i].control, "\t\n")) continue;
    fprintf(file, "%s\t%s\t%s\n", servers[i].id, servers[i].control, servers[i].name);
  }
  pthread_mutex_unlock(&lock);
}

static int add_row(const cJSON *item, struct media_entry *entry) {
  const char *id = text_of(item, "id");
  const char *title = text_of(item, "title");
  const enum media_kind kind = kind_named(text_of(item, "kind"));
  if (!id[0] || strlen(id) >= MEDIA_PATH_LIMIT || kind == MEDIA_OTHER) return 0;
  entry->name = strdup(id);
  entry->title = strdup(title);
  entry->kind = kind;
  entry->artist = copy_filled(item, "artist");
  entry->album = copy_filled(item, "album");
  const cJSON *children = cJSON_GetObjectItemCaseSensitive(item, "children");
  entry->children = cJSON_IsNumber(children) && kind == MEDIA_FOLDER ? children->valueint : -1;
  entry->bytes = (int64_t)number_of(item, "bytes");
  entry->seconds = (int)number_of(item, "seconds");
  entry->modified = time_of(text_of(item, "date"));
  if (entry->name && entry->title) return 1;
  free(entry->name);
  free(entry->title);
  free(entry->artist);
  free(entry->album);
  memset(entry, 0, sizeof *entry);
  return -1;
}

static char *copy_filled(const cJSON *item, const char *name) {
  const char *text = text_of(item, name);
  return text[0] ? strdup(text) : NULL;
}

static enum media_kind kind_named(const char *name) {
  return !strcmp(name, "folder") ? MEDIA_FOLDER : !strcmp(name, "video") ? MEDIA_VIDEO
    : !strcmp(name, "music") ? MEDIA_MUSIC : !strcmp(name, "photo") ? MEDIA_PHOTO : MEDIA_OTHER;
}

static int64_t time_of(const char *date) {
  struct tm when = {.tm_isdst = -1};
  const int read = sscanf(date, "%d-%d-%dT%d:%d:%d", &when.tm_year, &when.tm_mon, &when.tm_mday,
    &when.tm_hour, &when.tm_min, &when.tm_sec);
  if (read < 3 || when.tm_year < 1970 || when.tm_year > 2037) return 0;
  when.tm_year -= 1900;
  when.tm_mon--;
  return (int64_t)mktime(&when);
}

static const char *text_of(const cJSON *object, const char *name) {
  const cJSON *item = cJSON_GetObjectItemCaseSensitive(object, name);
  return cJSON_IsString(item) ? item->valuestring : "";
}

static double number_of(const cJSON *object, const char *name) {
  const cJSON *item = cJSON_GetObjectItemCaseSensitive(object, name);
  return cJSON_IsNumber(item) && item->valuedouble > 0 ? item->valuedouble : 0;
}

static void host_of(const char *address, char *out, size_t size) {
  const char *host = strstr(address, "://");
  host = host ? host + 3 : address;
  snprintf(out, size, "%.*s", (int)strcspn(host, ":/?#"), host);
}

static void server_id(const char *udn, char *out, size_t size) {
  uint64_t hash = HASH_START;
  for (; *udn; udn++) hash = (hash ^ (unsigned char)*udn) * HASH_STEP;
  snprintf(out, size, MEDIA_HOME_ID "%016" PRIx64, hash);
}
