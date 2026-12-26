#include "sound_pack.h"

#include <stdlib.h>
#include <string.h>
#include "sound_adpcm.h"

#define MAGIC "FTSB"
#define VERSION 1
#define HEADER_BYTES 12u
#define ENTRY_BYTES 32u
#define RATE_LOWEST 8000u
#define RATE_HIGHEST 48000u

struct entry {
  char name[SOUND_PACK_NAME_BYTES];
  uint32_t offset;
  uint32_t samples;
};

static int read_header(const unsigned char *bytes, size_t size, uint32_t *rate);
static int read_entry(const unsigned char *bytes, size_t size, uint32_t rate, int index,
  struct entry *out);
static int wanted(const char *name, unsigned parts);
static struct sound_pack *allocate(int count, size_t encoded_size);
static uint16_t read_u16(const unsigned char *bytes);
static uint32_t read_u32(const unsigned char *bytes);

struct sound_pack *sound_pack_parse(const unsigned char *bytes, size_t size, unsigned parts) {
  uint32_t rate = 0;
  const int count = read_header(bytes, size, &rate);
  if (!count) return NULL;
  struct entry entries[SOUND_PACK_CLIP_LIMIT];
  int kept = 0;
  size_t encoded_size = 0;
  for (int i = 0; i < count; i++) {
    if (read_entry(bytes, size, rate, i, &entries[kept])) return NULL;
    if (!wanted(entries[kept].name, parts)) continue;
    encoded_size += sound_adpcm_bytes(entries[kept].samples);
    kept++;
  }
  if (!kept) return NULL;
  struct sound_pack *pack = allocate(kept, encoded_size);
  if (!pack) return NULL;
  uint8_t *encoded = pack->encoded;
  for (int i = 0; i < kept; i++) {
    const uint32_t clip_bytes = sound_adpcm_bytes(entries[i].samples);
    memcpy(pack->names[i], entries[i].name, SOUND_PACK_NAME_BYTES);
    if (pack->names[i][0] == 'u') pack->names[i][0] = 'v';
    memcpy(encoded, bytes + entries[i].offset, clip_bytes);
    pack->clips[i] = (struct sound_clip){pack->names[i], NULL, entries[i].samples, rate, encoded};
    encoded += clip_bytes;
  }
  return pack;
}

int sound_pack_find(const unsigned char *bytes, size_t size, const char *name,
  struct sound_clip *clip) {
  uint32_t rate = 0;
  const int count = read_header(bytes, size, &rate);
  for (int i = 0; i < count; i++) {
    struct entry entry;
    if (read_entry(bytes, size, rate, i, &entry)) return 0;
    if (strcmp(entry.name, name)) continue;
    const char *kept_name = (const char *)bytes + HEADER_BYTES + (size_t)i * ENTRY_BYTES;
    *clip = (struct sound_clip){kept_name, NULL, entry.samples, rate, bytes + entry.offset};
    return 1;
  }
  return 0;
}

void sound_pack_free(struct sound_pack *pack) {
  if (!pack) return;
  free(pack->clips);
  free(pack->names);
  free(pack->encoded);
  free(pack);
}

void sound_pack_decode(const struct sound_clip *clip, int16_t *out) {
  if (!clip->adpcm) {
    memcpy(out, clip->samples, clip->length * sizeof out[0]);
    return;
  }
  struct sound_adpcm state;
  out[0] = sound_adpcm_start(&state, clip->adpcm);
  for (uint32_t i = 1; i < clip->length; i++) out[i] = sound_adpcm_sample(&state, clip->adpcm, i);
}

const struct sound_clip *sound_pack_effect(const struct sound_pack *pack, const char *name) {
  if (!pack || !name || sound_pack_is_cue(name)) return NULL;
  int first = 0;
  return sound_pack_takes(pack, name, &first) ? &pack->clips[first] : NULL;
}

int sound_pack_takes(const struct sound_pack *pack, const char *name, int *first) {
  if (!pack || !name) return 0;
  int takes = 0;
  for (int i = 0; i < pack->count; i++) {
    if (strcmp(pack->names[i], name)) continue;
    if (!takes) *first = i;
    takes++;
  }
  return takes;
}

int sound_pack_is_cue(const char *name) {
  return name && (name[0] == 'v' || name[0] == 'u' || name[0] == 'c') && name[1] == '-';
}

size_t sound_pack_bytes(const struct sound_pack *pack) {
  if (!pack) return 0;
  return sizeof *pack + (size_t)pack->count * (sizeof pack->clips[0] + sizeof pack->names[0]) +
    pack->encoded_size;
}

static int read_header(const unsigned char *bytes, size_t size, uint32_t *rate) {
  if (!bytes || size < HEADER_BYTES || memcmp(bytes, MAGIC, 4)) return 0;
  if (read_u16(bytes + 4) != VERSION) return 0;
  const int count = read_u16(bytes + 6);
  *rate = read_u32(bytes + 8);
  if (count < 1 || count > SOUND_PACK_CLIP_LIMIT) return 0;
  if (*rate < RATE_LOWEST || *rate > RATE_HIGHEST) return 0;
  return HEADER_BYTES + (size_t)count * ENTRY_BYTES > size ? 0 : count;
}

static int read_entry(const unsigned char *bytes, size_t size, uint32_t rate, int index,
  struct entry *out) {
  const unsigned char *at = bytes + HEADER_BYTES + (size_t)index * ENTRY_BYTES;
  memcpy(out->name, at, SOUND_PACK_NAME_BYTES);
  if (!out->name[0] || !memchr(out->name, 0, SOUND_PACK_NAME_BYTES)) return 1;
  out->offset = read_u32(at + SOUND_PACK_NAME_BYTES);
  out->samples = read_u32(at + SOUND_PACK_NAME_BYTES + 4);
  const size_t data_start = HEADER_BYTES + (size_t)read_u16(bytes + 6) * ENTRY_BYTES;
  if (out->samples < 1 || out->samples > rate * SOUND_PACK_CLIP_SECONDS) return 1;
  if (out->offset < data_start || out->offset > size) return 1;
  return sound_adpcm_bytes(out->samples) > size - out->offset;
}

static int wanted(const char *name, unsigned parts) {
  if (!sound_pack_is_cue(name)) return (parts & SOUND_PACK_EFFECTS) != 0;
  if (!(parts & SOUND_PACK_CUES)) return 0;
  const int american = (parts & SOUND_PACK_AMERICAN) != 0;
  if (name[0] == 'v') return !american;
  if (name[0] == 'u') return american;
  return 1;
}

static struct sound_pack *allocate(int count, size_t encoded_size) {
  struct sound_pack *pack = calloc(1, sizeof *pack);
  if (!pack) return NULL;
  pack->count = count;
  pack->encoded_size = encoded_size;
  pack->clips = calloc((size_t)count, sizeof pack->clips[0]);
  pack->names = calloc((size_t)count, sizeof pack->names[0]);
  pack->encoded = malloc(encoded_size);
  if (pack->clips && pack->names && pack->encoded) return pack;
  sound_pack_free(pack);
  return NULL;
}

static uint16_t read_u16(const unsigned char *bytes) {
  return (uint16_t)(bytes[0] | bytes[1] << 8);
}

static uint32_t read_u32(const unsigned char *bytes) {
  return (uint32_t)bytes[0] | (uint32_t)bytes[1] << 8 | (uint32_t)bytes[2] << 16 |
    (uint32_t)bytes[3] << 24;
}
