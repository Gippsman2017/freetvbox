#include <ctype.h>
#include <string.h>
#include "cjson/cJSON.h"
#include "kit_manifest.h"

static const char *const voice_files[] = {
  "freetvbox-voice", "ld-linux-armhf.so.3", "libc.so.6", "libm.so.6", "libstdc++.so.6",
  "libgcc_s.so.1", "libonnxruntime.so", "libsherpa-onnx-c-api.so", "encoder_model.ort",
  "decoder_model_merged.ort", "tokens.txt", "NOTICES.txt",
};

static const char *const tailnet_files[] = {"freetvbox-tailnet", "NOTICES.txt"};

const struct kit_spec voice_kit_spec = {
  "freetvbox-voice-kit", "voice-kit-1", "voice-kit.json", "voice-kit.sig", voice_files,
  (int)(sizeof voice_files / sizeof voice_files[0]), 48L * 1024 * 1024, 0,
};

const struct kit_spec tailnet_kit_spec = {
  "freetvbox-tailnet-kit", "tailnet-kit-3", "tailnet-kit.json", "tailnet-kit.sig",
  tailnet_files,
  (int)(sizeof tailnet_files / sizeof tailnet_files[0]), 40L * 1024 * 1024, 0,
};

static enum kit_result read_fields(const struct kit_spec *spec, const cJSON *root,
  struct kit *kit);
static enum kit_result read_file(const struct kit_spec *spec, const cJSON *entry,
  struct kit *kit);
static int known_file(const struct kit_spec *spec, const char *name);
static int has_file(const struct kit *kit, const char *name);
static int file_limit(const struct kit_spec *spec);
static int safe_name(const char *name);
static int copy_string(const cJSON *object, const char *name, char *out, size_t size);
static int lowercase_hex(const char *text, size_t length);

enum kit_result kit_read(const struct kit_spec *spec, const char *text, size_t size,
  const char *signature_hex, const uint8_t public_key[ED25519_PUBLIC_KEY_BYTES],
  struct kit *kit) {
  memset(kit, 0, sizeof *kit);
  if (size > KIT_DESCRIPTOR_BYTES_LIMIT) return KIT_TOO_LARGE;
  uint8_t signature[ED25519_SIGNATURE_BYTES];
  if (update_parse_hex(signature_hex, signature, sizeof signature)) return KIT_BAD_SIGNATURE;
  if (ed25519_verify(signature, text, size, public_key)) return KIT_BAD_SIGNATURE;
  cJSON *root = cJSON_ParseWithLength(text, size);
  const enum kit_result result = cJSON_IsObject(root)
    ? read_fields(spec, root, kit)
    : KIT_BAD_FORMAT;
  cJSON_Delete(root);
  if (result != KIT_OK) memset(kit, 0, sizeof *kit);
  return result;
}

long kit_bytes(const struct kit *kit) {
  long total = 0;
  for (int i = 0; i < kit->file_count; i++) total += kit->files[i].bytes;
  return total;
}

static enum kit_result read_fields(const struct kit_spec *spec, const cJSON *root,
  struct kit *kit) {
  char product[24];
  if (copy_string(root, "product", product, sizeof product) || strcmp(product, spec->product)) {
    return KIT_BAD_FORMAT;
  }
  if (copy_string(root, "tag", kit->tag, sizeof kit->tag) || strcmp(kit->tag, spec->tag)) {
    return KIT_BAD_FORMAT;
  }
  const cJSON *files = cJSON_GetObjectItemCaseSensitive(root, "files");
  if (!cJSON_IsArray(files)) return KIT_BAD_FORMAT;
  const cJSON *entry;
  cJSON_ArrayForEach(entry, files) {
    const enum kit_result result = read_file(spec, entry, kit);
    if (result != KIT_OK) return result;
  }
  if (!spec->files) return kit->file_count > 0 ? KIT_OK : KIT_BAD_FORMAT;
  return kit->file_count == spec->file_count ? KIT_OK : KIT_BAD_FORMAT;
}

static enum kit_result read_file(const struct kit_spec *spec, const cJSON *entry,
  struct kit *kit) {
  if (!cJSON_IsObject(entry)) return KIT_BAD_FORMAT;
  if (kit->file_count == file_limit(spec)) return KIT_UNKNOWN_FILE;
  struct update_file *file = &kit->files[kit->file_count];
  if (copy_string(entry, "name", file->name, sizeof file->name)) return KIT_BAD_FORMAT;
  if (!known_file(spec, file->name)) return KIT_UNKNOWN_FILE;
  if (has_file(kit, file->name)) return KIT_BAD_FORMAT;
  if (copy_string(entry, "sha256", file->sha256, sizeof file->sha256)) return KIT_BAD_FORMAT;
  if (!lowercase_hex(file->sha256, 2 * SHA256_BYTES)) return KIT_BAD_FORMAT;
  const cJSON *bytes = cJSON_GetObjectItemCaseSensitive(entry, "bytes");
  if (!cJSON_IsNumber(bytes) || bytes->valuedouble < 1) return KIT_BAD_FORMAT;
  if (bytes->valuedouble > spec->file_bytes_limit) return KIT_TOO_LARGE;
  file->bytes = (long)bytes->valuedouble;
  kit->file_count++;
  return KIT_OK;
}

static int known_file(const struct kit_spec *spec, const char *name) {
  if (!spec->files) return safe_name(name);
  for (int i = 0; i < spec->file_count; i++) if (!strcmp(name, spec->files[i])) return 1;
  return 0;
}

static int file_limit(const struct kit_spec *spec) {
  return spec->files ? spec->file_count : KIT_FILE_LIMIT;
}

static int safe_name(const char *name) {
  const size_t length = strlen(name);
  if (!length || length > 31 || name[0] == '.' || !strcmp(name, "kit.tag")) return 0;
  for (size_t i = 0; i < length; i++) {
    const char c = name[i];
    const int allowed = (c >= 'a' && c <= 'z') || (c >= 'A' && c <= 'Z') ||
      (c >= '0' && c <= '9') || c == '.' || c == '_' || c == '-';
    if (!allowed) return 0;
  }
  return 1;
}

static int has_file(const struct kit *kit, const char *name) {
  for (int i = 0; i < kit->file_count; i++) if (!strcmp(kit->files[i].name, name)) return 1;
  return 0;
}

static int copy_string(const cJSON *object, const char *name, char *out, size_t size) {
  const cJSON *item = cJSON_GetObjectItemCaseSensitive(object, name);
  if (!cJSON_IsString(item) || strlen(item->valuestring) >= size) return -1;
  memcpy(out, item->valuestring, strlen(item->valuestring) + 1);
  return 0;
}

static int lowercase_hex(const char *text, size_t length) {
  if (strlen(text) != length) return 0;
  for (size_t i = 0; i < length; i++) {
    if (!isdigit((unsigned char)text[i]) && (text[i] < 'a' || text[i] > 'f')) return 0;
  }
  return 1;
}
