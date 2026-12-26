#include <string.h>
#include <unistd.h>
#include "recording_pictures_file.h"

#define MAGIC "FTVPICTS"
#define VERSION 1

static uint32_t header_checksum(const struct pictures_header *header);
static uint32_t picture_checksum(const struct pictures_slot *slot, const uint8_t *bytes);
static uint32_t checksum_add(uint32_t checksum, const void *data, size_t size);
static uint32_t pictures_start(uint32_t slots);
static int slot_is_sane(const struct pictures_header *header, const struct pictures_slot *slot);
static int write_all(int fd, const void *data, size_t size, uint32_t offset);
static int read_all(int fd, void *data, size_t size, uint32_t offset);

int pictures_file_describe(struct pictures_header *header, const char *recording,
  uint64_t recording_size, int duration_seconds) {
  memset(header, 0, sizeof *header);
  if (duration_seconds <= 0 || duration_seconds > PICTURES_TIME_LIMIT_MS / 1000) return 1;
  if (strlen(recording) >= sizeof header->recording) return 1;
  memcpy(header->magic, MAGIC, sizeof header->magic);
  header->version = VERSION;
  header->width = PICTURES_WIDTH;
  header->height = PICTURES_HEIGHT;
  header->recording_size = recording_size;
  header->duration_ms = (uint32_t)duration_seconds * 1000;
  const uint32_t widest_step = header->duration_ms / PICTURES_SLOT_LIMIT + 1;
  header->step_ms = widest_step > PICTURES_STEP_MS ? widest_step : PICTURES_STEP_MS;
  header->slots = (header->duration_ms + header->step_ms - 1) / header->step_ms;
  strcpy(header->recording, recording);
  return 0;
}

int pictures_file_create(int fd, struct pictures_header *header) {
  static const struct pictures_slot empty[64];
  if (ftruncate(fd, 0)) return 1;
  for (uint32_t at = 0; at < header->slots; at += 64) {
    const uint32_t left = header->slots - at;
    const uint32_t count = left < 64 ? left : 64;
    if (write_all(fd, empty, count * sizeof empty[0], sizeof *header + at * sizeof empty[0])) {
      return 1;
    }
  }
  return pictures_file_write_header(fd, header);
}

int pictures_file_write_header(int fd, struct pictures_header *header) {
  header->checksum = header_checksum(header);
  return write_all(fd, header, sizeof *header, 0);
}

int pictures_file_read_header(int fd, struct pictures_header *header) {
  if (read_all(fd, header, sizeof *header, 0)) return 1;
  if (memcmp(header->magic, MAGIC, sizeof header->magic) || header->version != VERSION) return 1;
  if (header->checksum != header_checksum(header)) return 1;
  if (header->width != PICTURES_WIDTH || header->height != PICTURES_HEIGHT) return 1;
  if (!header->slots || header->slots > PICTURES_SLOT_LIMIT || !header->step_ms) return 1;
  return memchr(header->recording, 0, sizeof header->recording) ? 0 : 1;
}

int pictures_file_read_slots(int fd, const struct pictures_header *header,
  struct pictures_slot *slots) {
  if (read_all(fd, slots, header->slots * sizeof *slots, sizeof *header)) return 1;
  for (uint32_t i = 0; i < header->slots; i++) {
    if (!slot_is_sane(header, &slots[i])) return 1;
  }
  return 0;
}

int pictures_file_write_slot(int fd, uint32_t index, const struct pictures_slot *slot) {
  return write_all(fd, slot, sizeof *slot,
    sizeof(struct pictures_header) + index * (uint32_t)sizeof *slot);
}

int pictures_file_add_picture(int fd, uint32_t index, struct pictures_slot *slot,
  const uint8_t *bytes) {
  if (!slot->length || slot->length > PICTURES_PICTURE_LIMIT ||
    slot->offset > PICTURES_FILE_LIMIT - slot->length) return 1;
  slot->state = PICTURES_SLOT_READY;
  slot->checksum = picture_checksum(slot, bytes);
  return write_all(fd, bytes, slot->length, slot->offset) ||
    pictures_file_write_slot(fd, index, slot);
}

int pictures_file_read_picture(int fd, const struct pictures_slot *slot, uint8_t *bytes) {
  if (slot->state != PICTURES_SLOT_READY || !slot->length ||
    slot->length > PICTURES_PICTURE_LIMIT) return 1;
  if (read_all(fd, bytes, slot->length, slot->offset)) return 1;
  return slot->checksum != picture_checksum(slot, bytes);
}

uint32_t pictures_file_end(const struct pictures_header *header,
  const struct pictures_slot *slots) {
  uint32_t end = pictures_start(header->slots);
  for (uint32_t i = 0; i < header->slots; i++) {
    const uint32_t slot_end = slots[i].offset + slots[i].length;
    if (slots[i].state == PICTURES_SLOT_READY && slot_end > end) end = slot_end;
  }
  return end;
}

int pictures_file_nearest(const struct pictures_slot *slots, int count, int64_t time_ms,
  int tolerance_ms) {
  int nearest = -1;
  int64_t nearest_distance = (int64_t)tolerance_ms + 1;
  for (int i = 0; i < count; i++) {
    if (slots[i].state != PICTURES_SLOT_READY) continue;
    const int64_t apart = slots[i].time_ms - time_ms;
    const int64_t distance = apart < 0 ? -apart : apart;
    if (distance >= nearest_distance) continue;
    nearest = i;
    nearest_distance = distance;
  }
  return nearest;
}

int pictures_file_ready_count(const struct pictures_slot *slots, int count) {
  int ready = 0;
  for (int i = 0; i < count; i++) ready += slots[i].state == PICTURES_SLOT_READY;
  return ready;
}

static uint32_t header_checksum(const struct pictures_header *header) {
  return checksum_add(0, header, offsetof(struct pictures_header, checksum));
}

static uint32_t picture_checksum(const struct pictures_slot *slot, const uint8_t *bytes) {
  const uint32_t checksum = checksum_add(0, slot, offsetof(struct pictures_slot, checksum));
  return checksum_add(checksum, bytes, slot->length);
}

static uint32_t checksum_add(uint32_t checksum, const void *data, size_t size) {
  static const uint32_t table[16] = {
    0x00000000, 0x1db71064, 0x3b6e20c8, 0x26d930ac, 0x76dc4190, 0x6b6b51f4, 0x4db26158, 0x5005713c,
    0xedb88320, 0xf00f9344, 0xd6d6a3e8, 0xcb61b38c, 0x9b64c2b0, 0x86d3d2d4, 0xa00ae278, 0xbdbdf21c,
  };
  const uint8_t *bytes = data;
  checksum = ~checksum;
  for (size_t i = 0; i < size; i++) {
    checksum ^= bytes[i];
    checksum = checksum >> 4 ^ table[checksum & 15];
    checksum = checksum >> 4 ^ table[checksum & 15];
  }
  return ~checksum;
}

static uint32_t pictures_start(uint32_t slots) {
  return (uint32_t)(sizeof(struct pictures_header) + slots * sizeof(struct pictures_slot));
}

static int slot_is_sane(const struct pictures_header *header, const struct pictures_slot *slot) {
  if (slot->state > PICTURES_SLOT_FAILED) return 0;
  if (slot->state != PICTURES_SLOT_READY) return 1;
  return slot->time_ms >= 0 && slot->time_ms <= PICTURES_TIME_LIMIT_MS && slot->length &&
    slot->length <= PICTURES_PICTURE_LIMIT && slot->offset >= pictures_start(header->slots) &&
    slot->offset <= PICTURES_FILE_LIMIT - slot->length;
}

static int write_all(int fd, const void *data, size_t size, uint32_t offset) {
  return pwrite(fd, data, size, (off_t)offset) != (ssize_t)size;
}

static int read_all(int fd, void *data, size_t size, uint32_t offset) {
  return pread(fd, data, size, (off_t)offset) != (ssize_t)size;
}
