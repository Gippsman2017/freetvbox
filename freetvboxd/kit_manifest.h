#ifndef FREETVBOX_KIT_MANIFEST_H
#define FREETVBOX_KIT_MANIFEST_H

#include <stddef.h>
#include <stdint.h>
#include "update_manifest.h"

#define KIT_FILE_LIMIT 160
#define KIT_DESCRIPTOR_BYTES_LIMIT 40960

enum kit_result {
  KIT_OK,
  KIT_TOO_LARGE,
  KIT_BAD_SIGNATURE,
  KIT_BAD_FORMAT,
  KIT_UNKNOWN_FILE,
};

struct kit_spec {
  const char *product;
  const char *tag;
  const char *descriptor_name;
  const char *signature_name;
  const char *const *files;
  int file_count;
  long file_bytes_limit;
  int data_only;
};

struct kit {
  char tag[UPDATE_TAG_TEXT];
  int file_count;
  struct update_file files[KIT_FILE_LIMIT];
};

extern const struct kit_spec voice_kit_spec;
extern const struct kit_spec tailnet_kit_spec;
extern const struct kit_spec game_art_kit_spec;

enum kit_result kit_read(const struct kit_spec *spec, const char *text, size_t size,
  const char *signature_hex, const uint8_t public_key[ED25519_PUBLIC_KEY_BYTES],
  struct kit *kit);
long kit_bytes(const struct kit *kit);

#endif
