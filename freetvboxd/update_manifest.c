#include <ctype.h>
#include <stdlib.h>
#include <string.h>
#include "cjson/cJSON.h"
#include "update_manifest.h"

#define PRODUCT "freetvbox"
#define VERSION_PARTS 3
#define VERSION_PART_LIMIT 9999

static const char *const known_files[] = {
  "freetvboxd",
  "freetvbox-web",
  "freetvbox-games",
  "freetvbox-media",
  "freetvbox-recorder",
  "start-freetvboxd.sh",
  "start-alpine.sh",
  "wifi-up.sh",
  "watchdog.sh",
};

static enum update_manifest_result read_fields(const cJSON *root, struct update_manifest *out);
static int read_game_art(const cJSON *root, struct update_manifest *out);
static int game_art_tag_valid(const char *tag);
static enum update_manifest_result read_file(const cJSON *entry, struct update_manifest *out);
static int copy_string(const cJSON *object, const char *name, char *out, size_t size);
static int has_file(const struct update_manifest *manifest, const char *name);
static int lowercase_hex(const char *text, size_t length);
static int hex_digit(int c);
static int read_version(const char *version, long parts[VERSION_PARTS]);

int update_parse_hex(const char *text, uint8_t *out, size_t size) {
  if (!text) return -1;
  while (isspace((unsigned char)*text)) text++;
  for (size_t i = 0; i < size; i++) {
    const int high = hex_digit(text[2 * i]);
    const int low = high < 0 ? -1 : hex_digit(text[2 * i + 1]);
    if (low < 0) return -1;
    out[i] = (uint8_t)(high << 4 | low);
  }
  text += 2 * size;
  while (isspace((unsigned char)*text)) text++;
  return *text ? -1 : 0;
}

enum update_manifest_result update_manifest_read(const char *text, size_t size,
  const char *signature_hex, const uint8_t public_key[ED25519_PUBLIC_KEY_BYTES],
  struct update_manifest *manifest) {
  memset(manifest, 0, sizeof *manifest);
  if (size > UPDATE_MANIFEST_BYTES_LIMIT) return UPDATE_MANIFEST_TOO_LARGE;
  uint8_t signature[ED25519_SIGNATURE_BYTES];
  if (update_parse_hex(signature_hex, signature, sizeof signature)) {
    return UPDATE_MANIFEST_BAD_SIGNATURE;
  }
  if (ed25519_verify(signature, text, size, public_key)) return UPDATE_MANIFEST_BAD_SIGNATURE;
  cJSON *root = cJSON_ParseWithLength(text, size);
  const enum update_manifest_result result = cJSON_IsObject(root)
    ? read_fields(root, manifest)
    : UPDATE_MANIFEST_BAD_FORMAT;
  cJSON_Delete(root);
  if (result != UPDATE_MANIFEST_OK) memset(manifest, 0, sizeof *manifest);
  return result;
}

int update_version_valid(const char *version) {
  long parts[VERSION_PARTS];
  return read_version(version, parts) == 0;
}

int update_version_compare(const char *a, const char *b) {
  long left[VERSION_PARTS];
  long right[VERSION_PARTS];
  if (read_version(a, left) || read_version(b, right)) return 0;
  for (int i = 0; i < VERSION_PARTS; i++) {
    if (left[i] != right[i]) return left[i] < right[i] ? -1 : 1;
  }
  return 0;
}

int update_version_newer(const char *candidate, const char *running) {
  if (!update_version_valid(candidate)) return 0;
  return !update_version_valid(running) || update_version_compare(candidate, running) > 0;
}

int update_file_known(const char *name) {
  for (size_t i = 0; i < sizeof known_files / sizeof known_files[0]; i++) {
    if (!strcmp(name, known_files[i])) return 1;
  }
  return 0;
}

static enum update_manifest_result read_fields(const cJSON *root, struct update_manifest *out) {
  char product[16];
  if (copy_string(root, "product", product, sizeof product) || strcmp(product, PRODUCT)) {
    return UPDATE_MANIFEST_BAD_FORMAT;
  }
  if (copy_string(root, "version", out->version, sizeof out->version)) {
    return UPDATE_MANIFEST_BAD_FORMAT;
  }
  if (!update_version_valid(out->version)) return UPDATE_MANIFEST_BAD_FORMAT;
  if (copy_string(root, "tag", out->tag, sizeof out->tag)) return UPDATE_MANIFEST_BAD_FORMAT;
  if (out->tag[0] != 'v' || strcmp(out->tag + 1, out->version)) return UPDATE_MANIFEST_BAD_FORMAT;
  if (read_game_art(root, out)) return UPDATE_MANIFEST_BAD_FORMAT;
  const cJSON *files = cJSON_GetObjectItemCaseSensitive(root, "files");
  if (!cJSON_IsArray(files)) return UPDATE_MANIFEST_BAD_FORMAT;
  const cJSON *entry;
  cJSON_ArrayForEach(entry, files) {
    const enum update_manifest_result result = read_file(entry, out);
    if (result != UPDATE_MANIFEST_OK) return result;
  }
  return has_file(out, "freetvboxd") ? UPDATE_MANIFEST_OK : UPDATE_MANIFEST_BAD_FORMAT;
}

static int read_game_art(const cJSON *root, struct update_manifest *out) {
  if (!cJSON_GetObjectItemCaseSensitive(root, "game_art")) return 0;
  if (copy_string(root, "game_art", out->game_art, sizeof out->game_art)) return -1;
  return game_art_tag_valid(out->game_art) ? 0 : -1;
}

static int game_art_tag_valid(const char *tag) {
  static const char prefix[] = "game-art-";
  const size_t prefix_length = sizeof prefix - 1;
  if (strncmp(tag, prefix, prefix_length) || strlen(tag) != prefix_length + 8) return 0;
  for (const char *c = tag + prefix_length; *c; c++) {
    if (!((*c >= '0' && *c <= '9') || (*c >= 'a' && *c <= 'f'))) return 0;
  }
  return 1;
}

static enum update_manifest_result read_file(const cJSON *entry, struct update_manifest *out) {
  if (!cJSON_IsObject(entry)) return UPDATE_MANIFEST_BAD_FORMAT;
  if (out->file_count == UPDATE_FILE_LIMIT) return UPDATE_MANIFEST_TOO_LARGE;
  struct update_file *file = &out->files[out->file_count];
  if (copy_string(entry, "name", file->name, sizeof file->name)) return UPDATE_MANIFEST_BAD_FORMAT;
  if (!update_file_known(file->name)) return UPDATE_MANIFEST_UNKNOWN_FILE;
  if (has_file(out, file->name)) return UPDATE_MANIFEST_BAD_FORMAT;
  if (copy_string(entry, "sha256", file->sha256, sizeof file->sha256)) {
    return UPDATE_MANIFEST_BAD_FORMAT;
  }
  if (!lowercase_hex(file->sha256, 2 * SHA256_BYTES)) return UPDATE_MANIFEST_BAD_FORMAT;
  const cJSON *bytes = cJSON_GetObjectItemCaseSensitive(entry, "bytes");
  if (!cJSON_IsNumber(bytes) || bytes->valuedouble < 1) return UPDATE_MANIFEST_BAD_FORMAT;
  if (bytes->valuedouble > UPDATE_FILE_BYTES_LIMIT) return UPDATE_MANIFEST_TOO_LARGE;
  file->bytes = (long)bytes->valuedouble;
  out->file_count++;
  return UPDATE_MANIFEST_OK;
}

static int copy_string(const cJSON *object, const char *name, char *out, size_t size) {
  const cJSON *item = cJSON_GetObjectItemCaseSensitive(object, name);
  if (!cJSON_IsString(item) || strlen(item->valuestring) >= size) return -1;
  memcpy(out, item->valuestring, strlen(item->valuestring) + 1);
  return 0;
}

static int has_file(const struct update_manifest *manifest, const char *name) {
  for (int i = 0; i < manifest->file_count; i++) {
    if (!strcmp(manifest->files[i].name, name)) return 1;
  }
  return 0;
}

static int lowercase_hex(const char *text, size_t length) {
  if (strlen(text) != length) return 0;
  for (size_t i = 0; i < length; i++) {
    if (!isdigit((unsigned char)text[i]) && (text[i] < 'a' || text[i] > 'f')) return 0;
  }
  return 1;
}

static int hex_digit(int c) {
  if (c >= '0' && c <= '9') return c - '0';
  if (c >= 'a' && c <= 'f') return c - 'a' + 10;
  if (c >= 'A' && c <= 'F') return c - 'A' + 10;
  return -1;
}

static int read_version(const char *version, long parts[VERSION_PARTS]) {
  if (!version) return -1;
  const char *at = version;
  for (int i = 0; i < VERSION_PARTS; i++) {
    if (!isdigit((unsigned char)*at)) return -1;
    char *end;
    parts[i] = strtol(at, &end, 10);
    if (parts[i] > VERSION_PART_LIMIT || end - at > 4) return -1;
    at = end;
    if (i < VERSION_PARTS - 1 && *at++ != '.') return -1;
  }
  return *at ? -1 : 0;
}
