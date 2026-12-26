#include <errno.h>
#include <fcntl.h>
#include <pthread.h>
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/stat.h>
#include <time.h>
#include <unistd.h>
#include "cjson/cJSON.h"
#include "developer_access.h"

#define MAINTENANCE_FILE "maintenance_keys"
#define DEVELOPER_FILE "developer_keys"
#define MODE_FILE "developer_mode"
#define COMPUTERS_FILE "computers"
#define TEMPORARY_SUFFIX ".freetvbox-new"
#define PATH_LIMIT 512
#define FILE_LIMIT (1024 * 1024)
#define LINE_LIMIT 16384
#define LIST_LIMIT 256
#define BASE64_MINIMUM 64
#define BLOB_LIMIT (DEVELOPER_KEY_LINE_LIMIT / 4 * 3)
#define FALLBACK_NAME "Developer key"
#define NAME_EXTRAS " ._@+-:()'"
#define ED25519_KEY_BYTES 32
#define RSA_MINIMUM_MODULUS_BYTES 256
#define ECDSA_POINT_PREFIX 0x04

struct blob_reader {
  const unsigned char *data;
  size_t size;
  size_t offset;
};

struct key_list {
  char *lines[LIST_LIMIT];
  int count;
};

static const char *const allowed_types[] = {
  "ssh-ed25519", "ssh-rsa", "ecdsa-sha2-nistp256", "ecdsa-sha2-nistp384", "ecdsa-sha2-nistp521",
};
#define ALLOWED_TYPE_COUNT (sizeof allowed_types / sizeof allowed_types[0])

static pthread_mutex_t access_lock = PTHREAD_MUTEX_INITIALIZER;
static char maintenance_path[PATH_LIMIT];
static char developer_path[PATH_LIMIT];
static char mode_path[PATH_LIMIT];
static char computers_path[PATH_LIMIT];
static char authorized_path[PATH_LIMIT];
static struct key_list developer_keys;
static int developer_keys_readable;
static int enabled;
static int ready;
static int applied;
static unsigned generation;

static int apply(const struct key_list *removed);
static int refresh_maintenance(struct key_list *maintenance, const struct key_list *removed);
static int write_authorized_keys(const struct key_list *maintenance);
static int save_developer_keys(void);
static int save_mode(void);
static void load_mode(void);
static enum developer_add_result add_line(const char *line);
static enum developer_add_result add_maintenance_line(const char *line);
static int note_computer(const char *line, const char *address, const char *name);
static void computer_record(const struct key_list *records, const char *id,
  struct developer_computer *out);
static int forget_computer_record(const char *id);
static int remove_maintenance(const char *id);
static int parse_key(const char *text, const char *fallback_name, char *line, size_t size);
static int allowed_type(const char *type);
static int valid_blob(const char *type, const char *base64);
static size_t decode_base64(const char *text, unsigned char *out, size_t limit);
static int valid_key_fields(const char *type, struct blob_reader *reader);
static int valid_ecdsa_fields(const char *type, struct blob_reader *reader);
static int read_field(struct blob_reader *reader, const unsigned char **field, size_t *length);
static int field_is(const unsigned char *field, size_t length, const char *text);
static size_t ecdsa_point_bytes(const char *type);
static void clean_name(const char *text, char *out, size_t size);
static void key_body(const char *line, char *out, size_t size);
static const char *key_name(const char *line);
static void key_id(const char *line, char out[DEVELOPER_ID_HEX + 1]);
static int find_key(const struct key_list *list, const char *line);
static int known_key(const struct key_list *list, const struct key_list *other, const char *line);
static int list_load(const char *path, struct key_list *list);
static int list_add(struct key_list *list, const char *line);
static void list_remove(struct key_list *list, int index, struct key_list *removed);
static void list_free(struct key_list *list);
static int remove_and_apply(struct key_list *removed);
static int remove_if_present(const char *path);
static char *list_text(const struct key_list *list, const struct key_list *extra);
static int read_text(const char *path, char **text);
static int write_atomic(const char *path, const char *text);
static int write_all(int fd, const char *text, size_t size);
static void join_path(char *out, const char *directory, const char *name);

void developer_access_start(const char *data_directory, const char *authorized_keys_path) {
  pthread_mutex_lock(&access_lock);
  join_path(maintenance_path, data_directory, MAINTENANCE_FILE);
  join_path(developer_path, data_directory, DEVELOPER_FILE);
  join_path(mode_path, data_directory, MODE_FILE);
  join_path(computers_path, data_directory, COMPUTERS_FILE);
  snprintf(authorized_path, sizeof authorized_path, "%s", authorized_keys_path);
  if (mkdir(data_directory, 0700) && errno != EEXIST) {
    printf("FREETVBOXD DEVELOPER MKDIR_FAILED %s errno=%d\n", data_directory, errno);
  }
  list_free(&developer_keys);
  developer_keys_readable = list_load(developer_path, &developer_keys) >= 0;
  load_mode();
  apply(NULL);
  printf("FREETVBOXD DEVELOPER START ENABLED=%d READY=%d APPLIED=%d KEYS=%d\n", enabled, ready,
    applied, developer_keys.count);
  pthread_mutex_unlock(&access_lock);
}

void developer_access_state(struct developer_state *state) {
  pthread_mutex_lock(&access_lock);
  state->enabled = enabled;
  state->ready = ready;
  state->applied = applied;
  state->key_count = developer_keys.count;
  state->generation = generation;
  pthread_mutex_unlock(&access_lock);
}

int developer_access_set_enabled(int wanted) {
  pthread_mutex_lock(&access_lock);
  enabled = wanted != 0;
  const int saved = save_mode();
  const int result = apply(NULL) || saved ? -1 : 0;
  printf("FREETVBOXD DEVELOPER MODE ENABLED=%d READY=%d APPLIED=%d\n", enabled, ready, applied);
  pthread_mutex_unlock(&access_lock);
  return result;
}

enum developer_add_result developer_access_add(const char *key_text, const char *fallback_name) {
  char line[DEVELOPER_KEY_LINE_LIMIT + DEVELOPER_NAME_LIMIT + 2];
  if (parse_key(key_text, fallback_name, line, sizeof line)) return DEVELOPER_INVALID_KEY;
  pthread_mutex_lock(&access_lock);
  const enum developer_add_result result = add_line(line);
  printf("FREETVBOXD DEVELOPER ADD RESULT=%d KEYS=%d APPLIED=%d\n", result, developer_keys.count,
    applied);
  pthread_mutex_unlock(&access_lock);
  return result;
}

enum developer_add_result developer_access_add_computer(const char *key_text,
  const char *name, const char *address) {
  char line[DEVELOPER_KEY_LINE_LIMIT + DEVELOPER_NAME_LIMIT + 2];
  if (parse_key(key_text, name, line, sizeof line)) return DEVELOPER_INVALID_KEY;
  pthread_mutex_lock(&access_lock);
  enum developer_add_result result = add_maintenance_line(line);
  const int kept = result == DEVELOPER_ADDED || result == DEVELOPER_ALREADY_ADDED;
  if (kept && note_computer(line, address, name)) result = DEVELOPER_SAVE_FAILED;
  printf("FREETVBOXD DEVELOPER COMPUTER_ADD RESULT=%d APPLIED=%d\n", result, applied);
  pthread_mutex_unlock(&access_lock);
  return result;
}

int developer_access_computers(struct developer_computer *out, int limit) {
  pthread_mutex_lock(&access_lock);
  struct key_list maintenance = {0};
  struct key_list records = {0};
  int count = 0;
  if (!refresh_maintenance(&maintenance, NULL)) {
    list_load(computers_path, &records);
    for (int i = 0; i < maintenance.count && count < limit; i++) {
      struct developer_computer *computer = &out[count++];
      memset(computer, 0, sizeof *computer);
      key_id(maintenance.lines[i], computer->id);
      snprintf(computer->name, sizeof computer->name, "%s", key_name(maintenance.lines[i]));
      computer_record(&records, computer->id, computer);
    }
  }
  list_free(&records);
  list_free(&maintenance);
  pthread_mutex_unlock(&access_lock);
  return count;
}

enum developer_remove_result developer_access_remove_computer(const char *id) {
  pthread_mutex_lock(&access_lock);
  const int failed = remove_maintenance(id);
  if (!failed) forget_computer_record(id);
  printf("FREETVBOXD DEVELOPER COMPUTER_REMOVE RESULT=%d\n", failed);
  pthread_mutex_unlock(&access_lock);
  if (failed > 0) return DEVELOPER_NOT_FOUND;
  return failed ? DEVELOPER_REMOVE_FAILED : DEVELOPER_REMOVED;
}

enum developer_remove_result developer_access_remove(const char *id) {
  pthread_mutex_lock(&access_lock);
  int found = -1;
  for (int i = 0; i < developer_keys.count && found < 0; i++) {
    char candidate[DEVELOPER_ID_HEX + 1];
    key_id(developer_keys.lines[i], candidate);
    if (!strcmp(candidate, id)) found = i;
  }
  enum developer_remove_result result = DEVELOPER_NOT_FOUND;
  if (found >= 0) {
    struct key_list removed = {0};
    list_remove(&developer_keys, found, &removed);
    const int failed = remove_and_apply(&removed);
    result = failed ? DEVELOPER_REMOVE_FAILED : DEVELOPER_REMOVED;
    list_free(&removed);
  }
  printf("FREETVBOXD DEVELOPER REMOVE RESULT=%d KEYS=%d\n", result, developer_keys.count);
  pthread_mutex_unlock(&access_lock);
  return result;
}

int developer_access_clear(void) {
  pthread_mutex_lock(&access_lock);
  struct key_list removed = {0};
  while (developer_keys.count) list_remove(&developer_keys, 0, &removed);
  const int failed = remove_and_apply(&removed);
  list_free(&removed);
  printf("FREETVBOXD DEVELOPER CLEAR FAILED=%d\n", failed);
  pthread_mutex_unlock(&access_lock);
  return failed ? -1 : 0;
}

int developer_access_forget_all(void) {
  pthread_mutex_lock(&access_lock);
  const char *const paths[] = {authorized_path, maintenance_path, developer_path, mode_path,
    computers_path};
  int failed = 0;
  for (size_t i = 0; i < sizeof paths / sizeof paths[0]; i++) failed |= remove_if_present(paths[i]);
  list_free(&developer_keys);
  developer_keys_readable = 1;
  enabled = 0;
  ready = 0;
  applied = 0;
  generation++;
  printf("FREETVBOXD DEVELOPER FORGET_ALL FAILED=%d\n", failed != 0);
  pthread_mutex_unlock(&access_lock);
  return failed ? -1 : 0;
}

char *developer_access_json(void) {
  cJSON *root = cJSON_CreateObject();
  pthread_mutex_lock(&access_lock);
  cJSON_AddBoolToObject(root, "enabled", enabled);
  cJSON_AddBoolToObject(root, "ready", ready);
  cJSON_AddBoolToObject(root, "applied", applied);
  cJSON *keys = cJSON_AddArrayToObject(root, "keys");
  for (int i = 0; i < developer_keys.count; i++) {
    const char *line = developer_keys.lines[i];
    char id[DEVELOPER_ID_HEX + 1];
    char type[32];
    key_id(line, id);
    sscanf(line, "%31s", type);
    cJSON *key = cJSON_CreateObject();
    cJSON_AddStringToObject(key, "id", id);
    cJSON_AddStringToObject(key, "name", key_name(line));
    cJSON_AddStringToObject(key, "type", type);
    cJSON_AddItemToArray(keys, key);
  }
  pthread_mutex_unlock(&access_lock);
  char *text = cJSON_PrintUnformatted(root);
  cJSON_Delete(root);
  return text;
}

void developer_access_status_json(char *out, size_t size) {
  struct developer_state state;
  developer_access_state(&state);
  snprintf(out, size, "{\"enabled\":%s,\"ready\":%s,\"applied\":%s,\"keys\":%d}",
    state.enabled ? "true" : "false", state.ready ? "true" : "false",
    state.applied ? "true" : "false", state.key_count);
}

static int apply(const struct key_list *removed) {
  generation++;
  struct key_list maintenance = {0};
  const int refreshed = developer_keys_readable && !refresh_maintenance(&maintenance, removed);
  ready = refreshed && maintenance.count > 0;
  if (!ready) {
    printf("FREETVBOXD DEVELOPER NOT_READY READABLE=%d MAINTENANCE_KEYS=%d authorized_keys left alone\n",
      developer_keys_readable, maintenance.count);
    applied = 0;
    list_free(&maintenance);
    return -1;
  }
  applied = !write_authorized_keys(&maintenance);
  if (!applied) printf("FREETVBOXD DEVELOPER WRITE_FAILED %s errno=%d\n", authorized_path, errno);
  list_free(&maintenance);
  return applied ? 0 : -1;
}

static int remove_and_apply(struct key_list *removed) {
  const int unwritten = apply(removed) && ready;
  if (!unwritten && !save_developer_keys()) return 0;
  for (int i = 0; i < removed->count; i++) developer_keys.lines[developer_keys.count++] =
    removed->lines[i];
  removed->count = 0;
  generation++;
  return -1;
}

static int remove_if_present(const char *path) {
  return unlink(path) && errno != ENOENT ? -1 : 0;
}

static int refresh_maintenance(struct key_list *maintenance, const struct key_list *removed) {
  const int loaded = list_load(maintenance_path, maintenance);
  struct key_list authorized = {0};
  if (loaded < 0 || list_load(authorized_path, &authorized) < 0) {
    list_free(&authorized);
    return -1;
  }
  int adopted = 0;
  int failed = 0;
  for (int i = 0; i < authorized.count && !failed; i++) {
    const char *line = authorized.lines[i];
    if (find_key(maintenance, line) >= 0 || known_key(&developer_keys, removed, line)) continue;
    failed = list_add(maintenance, line);
    adopted++;
  }
  list_free(&authorized);
  if (failed) return -1;
  if (!adopted) return 0;
  char *text = list_text(maintenance, NULL);
  const int saved = text ? write_atomic(maintenance_path, text) : -1;
  free(text);
  printf("FREETVBOXD DEVELOPER MAINTENANCE_ADOPTED=%d FIRST_RUN=%d SAVED=%d\n", adopted, loaded == 1,
    saved == 0);
  return saved;
}

static int write_authorized_keys(const struct key_list *maintenance) {
  char *wanted = list_text(maintenance, enabled ? &developer_keys : NULL);
  if (!wanted) return -1;
  char *current = NULL;
  const int unchanged = !read_text(authorized_path, &current) && !strcmp(current, wanted);
  const int result = unchanged ? 0 : write_atomic(authorized_path, wanted);
  if (!unchanged && !result) printf("FREETVBOXD DEVELOPER AUTHORIZED_KEYS_WRITTEN\n");
  free(current);
  free(wanted);
  return result;
}

static int save_developer_keys(void) {
  char *text = list_text(&developer_keys, NULL);
  const int result = text ? write_atomic(developer_path, text) : -1;
  free(text);
  return result;
}

static int save_mode(void) {
  return write_atomic(mode_path, enabled ? "1\n" : "0\n");
}

static void load_mode(void) {
  char *text = NULL;
  enabled = !read_text(mode_path, &text) && text[0] == '1';
  free(text);
}

static enum developer_add_result add_line(const char *line) {
  if (!enabled) return DEVELOPER_MODE_OFF;
  if (!developer_keys_readable) return DEVELOPER_NOT_READY;
  struct key_list maintenance = {0};
  const int refreshed = !refresh_maintenance(&maintenance, NULL);
  const int duplicate = refreshed &&
    (find_key(&maintenance, line) >= 0 || find_key(&developer_keys, line) >= 0);
  const int has_maintenance = maintenance.count > 0;
  list_free(&maintenance);
  if (!refreshed || !has_maintenance) {
    ready = 0;
    generation++;
    return DEVELOPER_NOT_READY;
  }
  if (duplicate) return DEVELOPER_ALREADY_ADDED;
  if (developer_keys.count >= DEVELOPER_KEYS_LIMIT) return DEVELOPER_TOO_MANY;
  if (list_add(&developer_keys, line)) return DEVELOPER_SAVE_FAILED;
  if (save_developer_keys()) {
    struct key_list dropped = {0};
    list_remove(&developer_keys, developer_keys.count - 1, &dropped);
    list_free(&dropped);
    generation++;
    return DEVELOPER_SAVE_FAILED;
  }
  return apply(NULL) ? DEVELOPER_SAVE_FAILED : DEVELOPER_ADDED;
}

static enum developer_add_result add_maintenance_line(const char *line) {
  struct key_list maintenance = {0};
  if (refresh_maintenance(&maintenance, NULL)) {
    list_free(&maintenance);
    return DEVELOPER_SAVE_FAILED;
  }
  if (find_key(&maintenance, line) >= 0) {
    list_free(&maintenance);
    return DEVELOPER_ALREADY_ADDED;
  }
  char *text = list_add(&maintenance, line) ? NULL : list_text(&maintenance, NULL);
  const int saved = text ? write_atomic(maintenance_path, text) : -1;
  free(text);
  list_free(&maintenance);
  if (saved) return DEVELOPER_SAVE_FAILED;
  return apply(NULL) ? DEVELOPER_SAVE_FAILED : DEVELOPER_ADDED;
}

static int note_computer(const char *line, const char *address, const char *name) {
  char id[DEVELOPER_ID_HEX + 1];
  key_id(line, id);
  forget_computer_record(id);
  char clean[DEVELOPER_NAME_LIMIT + 1];
  clean_name(name ? name : "", clean, sizeof clean);
  char record[LINE_LIMIT];
  snprintf(record, sizeof record, "%s %ld %s %s", id, (long)time(NULL),
    address && address[0] ? address : "-", clean[0] ? clean : key_name(line));
  struct key_list records = {0};
  list_load(computers_path, &records);
  const int failed = list_add(&records, record);
  char *text = failed ? NULL : list_text(&records, NULL);
  const int saved = text ? write_atomic(computers_path, text) : -1;
  free(text);
  list_free(&records);
  return saved;
}

static void computer_record(const struct key_list *records, const char *id,
  struct developer_computer *out) {
  for (int i = 0; i < records->count; i++) {
    char record_id[DEVELOPER_ID_HEX + 1] = "";
    long added = 0;
    char address[DEVELOPER_ADDRESS_LIMIT] = "";
    int name_at = 0;
    if (sscanf(records->lines[i], "%16s %ld %39s %n", record_id, &added, address, &name_at) < 3) {
      continue;
    }
    if (strcmp(record_id, id)) continue;
    out->added = added;
    if (strcmp(address, "-")) snprintf(out->address, sizeof out->address, "%s", address);
    if (name_at && records->lines[i][name_at]) {
      snprintf(out->name, sizeof out->name, "%s", records->lines[i] + name_at);
    }
  }
}

static int forget_computer_record(const char *id) {
  struct key_list records = {0};
  if (list_load(computers_path, &records)) {
    list_free(&records);
    return 0;
  }
  struct key_list dropped = {0};
  for (int i = records.count - 1; i >= 0; i--) {
    if (!strncmp(records.lines[i], id, DEVELOPER_ID_HEX)) list_remove(&records, i, &dropped);
  }
  char *text = dropped.count ? list_text(&records, NULL) : NULL;
  const int saved = text ? write_atomic(computers_path, text) : 0;
  free(text);
  list_free(&dropped);
  list_free(&records);
  return saved;
}

static int remove_maintenance(const char *id) {
  struct key_list maintenance = {0};
  if (refresh_maintenance(&maintenance, NULL)) {
    list_free(&maintenance);
    return -1;
  }
  int found = -1;
  for (int i = 0; i < maintenance.count && found < 0; i++) {
    char candidate[DEVELOPER_ID_HEX + 1];
    key_id(maintenance.lines[i], candidate);
    if (!strcmp(candidate, id)) found = i;
  }
  if (found < 0) {
    list_free(&maintenance);
    return 1;
  }
  struct key_list removed = {0};
  list_remove(&maintenance, found, &removed);
  char *text = list_text(&maintenance, NULL);
  int failed = !text || write_atomic(maintenance_path, text) || write_authorized_keys(&maintenance);
  free(text);
  list_free(&maintenance);
  if (!failed) apply(&removed);
  list_free(&removed);
  return failed ? -1 : 0;
}

static int parse_key(const char *text, const char *fallback_name, char *line, size_t size) {
  char copy[DEVELOPER_KEY_LINE_LIMIT + 1];
  const char *start = text ? text : "";
  while (*start == ' ' || *start == '\t') start++;
  size_t length = strlen(start);
  while (length && strchr(" \t\r\n", start[length - 1])) length--;
  if (!length || length > DEVELOPER_KEY_LINE_LIMIT) return -1;
  for (size_t i = 0; i < length; i++) {
    const unsigned char at = (unsigned char)start[i];
    copy[i] = at == '\t' ? ' ' : (char)at;
    if ((at < 0x20 && at != '\t') || at == 0x7f) return -1;
  }
  copy[length] = 0;
  char *type = copy;
  char *base64 = strchr(type, ' ');
  if (!base64) return -1;
  *base64++ = 0;
  while (*base64 == ' ') base64++;
  char *comment = strchr(base64, ' ');
  if (comment) *comment++ = 0;
  if (!allowed_type(type) || !valid_blob(type, base64)) return -1;
  char name[DEVELOPER_NAME_LIMIT + 1];
  clean_name(comment ? comment : "", name, sizeof name);
  if (!name[0]) clean_name(fallback_name ? fallback_name : "", name, sizeof name);
  if (!name[0]) snprintf(name, sizeof name, "%s", FALLBACK_NAME);
  const int written = snprintf(line, size, "%s %s %s", type, base64, name);
  return written < 0 || (size_t)written >= size;
}

static int allowed_type(const char *type) {
  for (size_t i = 0; i < ALLOWED_TYPE_COUNT; i++) if (!strcmp(type, allowed_types[i])) return 1;
  return 0;
}

static int valid_blob(const char *type, const char *base64) {
  static const char alphabet[] =
    "ABCDEFGHIJKLMNOPQRSTUVWXYZabcdefghijklmnopqrstuvwxyz0123456789+/";
  const size_t length = strlen(base64);
  if (length < BASE64_MINIMUM || length % 4) return 0;
  const size_t body = strspn(base64, alphabet);
  const size_t padding = length - body;
  if (padding > 2 || strspn(base64 + body, "=") != padding) return 0;
  unsigned char blob[BLOB_LIMIT];
  struct blob_reader reader = {blob, decode_base64(base64, blob, sizeof blob), 0};
  const unsigned char *declared;
  size_t declared_length;
  if (read_field(&reader, &declared, &declared_length)) return 0;
  if (!field_is(declared, declared_length, type)) return 0;
  return valid_key_fields(type, &reader) && reader.offset == reader.size;
}

static int valid_key_fields(const char *type, struct blob_reader *reader) {
  const unsigned char *first;
  const unsigned char *second;
  size_t first_length;
  size_t second_length;
  if (!strcmp(type, "ssh-ed25519")) {
    return !read_field(reader, &first, &first_length) && first_length == ED25519_KEY_BYTES;
  }
  if (!strcmp(type, "ssh-rsa")) {
    if (read_field(reader, &first, &first_length) || !first_length) return 0;
    if (read_field(reader, &second, &second_length)) return 0;
    const size_t modulus = second_length && !second[0] ? second_length - 1 : second_length;
    return modulus >= RSA_MINIMUM_MODULUS_BYTES;
  }
  return valid_ecdsa_fields(type, reader);
}

static int valid_ecdsa_fields(const char *type, struct blob_reader *reader) {
  const unsigned char *curve;
  const unsigned char *point;
  size_t curve_length;
  size_t point_length;
  if (read_field(reader, &curve, &curve_length)) return 0;
  if (!field_is(curve, curve_length, type + strlen("ecdsa-sha2-"))) return 0;
  if (read_field(reader, &point, &point_length)) return 0;
  return point_length == ecdsa_point_bytes(type) && point[0] == ECDSA_POINT_PREFIX;
}

static int read_field(struct blob_reader *reader, const unsigned char **field, size_t *length) {
  if (reader->size - reader->offset < 4) return -1;
  const unsigned char *at = reader->data + reader->offset;
  const size_t declared = (size_t)at[0] << 24 | (size_t)at[1] << 16 | (size_t)at[2] << 8 | at[3];
  if (declared > reader->size - reader->offset - 4) return -1;
  *field = at + 4;
  *length = declared;
  reader->offset += 4 + declared;
  return 0;
}

static int field_is(const unsigned char *field, size_t length, const char *text) {
  return length == strlen(text) && !memcmp(field, text, length);
}

static size_t ecdsa_point_bytes(const char *type) {
  if (!strcmp(type, "ecdsa-sha2-nistp256")) return 65;
  if (!strcmp(type, "ecdsa-sha2-nistp384")) return 97;
  return 133;
}

static size_t decode_base64(const char *text, unsigned char *out, size_t limit) {
  static const char alphabet[] =
    "ABCDEFGHIJKLMNOPQRSTUVWXYZabcdefghijklmnopqrstuvwxyz0123456789+/";
  size_t used = 0;
  uint32_t bits = 0;
  int bit_count = 0;
  for (const char *at = text; *at && *at != '='; at++) {
    const char *found = strchr(alphabet, *at);
    if (!found) return 0;
    bits = bits << 6 | (uint32_t)(found - alphabet);
    bit_count += 6;
    if (bit_count < 8) continue;
    bit_count -= 8;
    if (used == limit) return 0;
    out[used++] = (unsigned char)(bits >> bit_count);
  }
  return used;
}

static void clean_name(const char *text, char *out, size_t size) {
  size_t used = 0;
  for (const char *at = text; *at && used + 1 < size; at++) {
    const unsigned char letter = (unsigned char)*at;
    const int allowed = (letter < 0x80 && ((letter >= '0' && letter <= '9') ||
      (letter >= 'a' && letter <= 'z') || (letter >= 'A' && letter <= 'Z'))) ||
      (letter && strchr(NAME_EXTRAS, letter));
    const char kept = allowed ? (char)letter : '_';
    if (kept == ' ' && (!used || out[used - 1] == ' ')) continue;
    out[used++] = kept;
  }
  while (used && out[used - 1] == ' ') used--;
  out[used] = 0;
}

static void key_body(const char *line, char *out, size_t size) {
  const char *at = line;
  while (*at) {
    while (*at == ' ' || *at == '\t') at++;
    const size_t token = strcspn(at, " \t");
    const char *next = at + token;
    while (*next == ' ' || *next == '\t') next++;
    const int typed = !strncmp(at, "ssh-", 4) || !strncmp(at, "ecdsa-", 6) ||
      !strncmp(at, "sk-", 3);
    if (typed && *next) {
      snprintf(out, size, "%.*s %.*s", (int)token, at, (int)strcspn(next, " \t"), next);
      return;
    }
    at += token;
  }
  snprintf(out, size, "%s", line);
}

static const char *key_name(const char *line) {
  const char *at = strchr(line, ' ');
  at = at ? strchr(at + 1, ' ') : NULL;
  return at ? at + 1 : "";
}

static void key_id(const char *line, char out[DEVELOPER_ID_HEX + 1]) {
  char body[DEVELOPER_KEY_LINE_LIMIT + 1];
  key_body(line, body, sizeof body);
  uint64_t hash = 0xcbf29ce484222325ULL;
  for (const char *at = body; *at; at++) {
    hash ^= (unsigned char)*at;
    hash *= 0x100000001b3ULL;
  }
  snprintf(out, DEVELOPER_ID_HEX + 1, "%016llx", (unsigned long long)hash);
}

static int find_key(const struct key_list *list, const char *line) {
  if (!list) return -1;
  char wanted[LINE_LIMIT];
  char candidate[LINE_LIMIT];
  key_body(line, wanted, sizeof wanted);
  for (int i = 0; i < list->count; i++) {
    key_body(list->lines[i], candidate, sizeof candidate);
    if (!strcmp(candidate, wanted)) return i;
  }
  return -1;
}

static int known_key(const struct key_list *list, const struct key_list *other, const char *line) {
  return find_key(list, line) >= 0 || find_key(other, line) >= 0;
}

static int list_load(const char *path, struct key_list *list) {
  char *text = NULL;
  const int read = read_text(path, &text);
  if (read) return read;
  int failed = 0;
  char *position = NULL;
  for (char *line = strtok_r(text, "\n", &position); line && !failed;
    line = strtok_r(NULL, "\n", &position)) {
    size_t length = strlen(line);
    while (length && strchr(" \t\r", line[length - 1])) line[--length] = 0;
    while (*line == ' ' || *line == '\t') line++;
    if (!*line || *line == '#') continue;
    failed = strlen(line) >= LINE_LIMIT || list_add(list, line);
  }
  free(text);
  if (failed) {
    printf("FREETVBOXD DEVELOPER UNREADABLE %s\n", path);
    list_free(list);
    return -1;
  }
  return 0;
}

static int list_add(struct key_list *list, const char *line) {
  if (list->count >= LIST_LIMIT) return -1;
  char *copy = strdup(line);
  if (!copy) return -1;
  list->lines[list->count++] = copy;
  return 0;
}

static void list_remove(struct key_list *list, int index, struct key_list *removed) {
  char *line = list->lines[index];
  memmove(&list->lines[index], &list->lines[index + 1],
    sizeof list->lines[0] * (size_t)(list->count - index - 1));
  list->count--;
  if (removed->count < LIST_LIMIT) removed->lines[removed->count++] = line;
  else free(line);
}

static void list_free(struct key_list *list) {
  for (int i = 0; i < list->count; i++) free(list->lines[i]);
  list->count = 0;
}

static char *list_text(const struct key_list *list, const struct key_list *extra) {
  size_t size = 1;
  for (int i = 0; i < list->count; i++) size += strlen(list->lines[i]) + 1;
  for (int i = 0; extra && i < extra->count; i++) size += strlen(extra->lines[i]) + 1;
  char *text = malloc(size);
  if (!text) return NULL;
  size_t used = 0;
  for (int i = 0; i < list->count; i++) {
    used += (size_t)sprintf(text + used, "%s\n", list->lines[i]);
  }
  for (int i = 0; extra && i < extra->count; i++) {
    if (find_key(list, extra->lines[i]) >= 0) continue;
    used += (size_t)sprintf(text + used, "%s\n", extra->lines[i]);
  }
  text[used] = 0;
  return text;
}

static int read_text(const char *path, char **text) {
  *text = NULL;
  FILE *file = fopen(path, "r");
  if (!file) return errno == ENOENT ? 1 : -1;
  char *buffer = malloc(FILE_LIMIT + 1);
  const size_t got = buffer ? fread(buffer, 1, FILE_LIMIT + 1, file) : 0;
  const int failed = !buffer || ferror(file) || got > FILE_LIMIT || memchr(buffer, 0, got);
  fclose(file);
  if (failed) {
    free(buffer);
    return -1;
  }
  buffer[got] = 0;
  *text = buffer;
  return 0;
}

static int write_atomic(const char *path, const char *text) {
  char temporary[PATH_LIMIT + sizeof TEMPORARY_SUFFIX];
  snprintf(temporary, sizeof temporary, "%s%s", path, TEMPORARY_SUFFIX);
  const int fd = open(temporary, O_WRONLY | O_CREAT | O_TRUNC, 0600);
  if (fd < 0) return -1;
  int failed = write_all(fd, text, strlen(text)) || fsync(fd) || fchmod(fd, 0600);
  if (!failed && fchown(fd, 0, 0) && geteuid() == 0) failed = 1;
  if (close(fd)) failed = 1;
  if (!failed && rename(temporary, path)) failed = 1;
  if (failed) unlink(temporary);
  return failed ? -1 : 0;
}

static int write_all(int fd, const char *text, size_t size) {
  size_t done = 0;
  while (done < size) {
    const ssize_t wrote = write(fd, text + done, size - done);
    if (wrote < 0 && errno == EINTR) continue;
    if (wrote <= 0) return -1;
    done += (size_t)wrote;
  }
  return 0;
}

static void join_path(char *out, const char *directory, const char *name) {
  snprintf(out, PATH_LIMIT, "%s/%s", directory, name);
}
