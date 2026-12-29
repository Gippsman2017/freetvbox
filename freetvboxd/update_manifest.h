#ifndef FREETVBOX_UPDATE_MANIFEST_H
#define FREETVBOX_UPDATE_MANIFEST_H

#include <stddef.h>
#include <stdint.h>
#include "ed25519.h"
#include "sha256.h"

#define UPDATE_FILE_LIMIT 16
#define UPDATE_VERSION_TEXT 16
#define UPDATE_TAG_TEXT 24
#define UPDATE_NAME_TEXT 32
#define UPDATE_MANIFEST_BYTES_LIMIT 16384
#define UPDATE_FILE_BYTES_LIMIT (32L * 1024 * 1024)

enum update_manifest_result {
  UPDATE_MANIFEST_OK,
  UPDATE_MANIFEST_TOO_LARGE,
  UPDATE_MANIFEST_BAD_SIGNATURE,
  UPDATE_MANIFEST_BAD_FORMAT,
  UPDATE_MANIFEST_UNKNOWN_FILE,
};

struct update_file {
  char name[UPDATE_NAME_TEXT];
  char sha256[2 * SHA256_BYTES + 1];
  long bytes;
};

struct update_manifest {
  char version[UPDATE_VERSION_TEXT];
  char tag[UPDATE_TAG_TEXT];
  char game_art[UPDATE_TAG_TEXT];
  int file_count;
  struct update_file files[UPDATE_FILE_LIMIT];
};

int update_parse_hex(const char *text, uint8_t *out, size_t size);
enum update_manifest_result update_manifest_read(const char *text, size_t size,
  const char *signature_hex, const uint8_t public_key[ED25519_PUBLIC_KEY_BYTES],
  struct update_manifest *manifest);
int update_version_valid(const char *version);
int update_version_compare(const char *a, const char *b);
int update_version_newer(const char *candidate, const char *running);
int update_file_known(const char *name);

#endif
