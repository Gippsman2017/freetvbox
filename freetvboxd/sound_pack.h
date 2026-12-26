#ifndef FREETVBOX_SOUND_PACK_H
#define FREETVBOX_SOUND_PACK_H

#include <stddef.h>
#include <stdint.h>
#include "sound_mix.h"

#define SOUND_PACK_NAME_BYTES 24
#define SOUND_PACK_CLIP_LIMIT 256
#define SOUND_PACK_CLIP_SECONDS 8u

enum sound_pack_part {
  SOUND_PACK_EFFECTS = 1 << 0,
  SOUND_PACK_CUES = 1 << 1,
  SOUND_PACK_AMERICAN = 1 << 2,
};

struct sound_pack {
  int count;
  struct sound_clip *clips;
  char (*names)[SOUND_PACK_NAME_BYTES];
  uint8_t *encoded;
  size_t encoded_size;
};

struct sound_pack *sound_pack_parse(const unsigned char *bytes, size_t size, unsigned parts);
int sound_pack_find(const unsigned char *bytes, size_t size, const char *name,
  struct sound_clip *clip);
void sound_pack_free(struct sound_pack *pack);
void sound_pack_decode(const struct sound_clip *clip, int16_t *out);
const struct sound_clip *sound_pack_effect(const struct sound_pack *pack, const char *name);
int sound_pack_takes(const struct sound_pack *pack, const char *name, int *first);
int sound_pack_is_cue(const char *name);
size_t sound_pack_bytes(const struct sound_pack *pack);

#endif
