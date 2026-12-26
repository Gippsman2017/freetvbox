#ifndef FREETVBOX_RECORDING_PICTURES_FILE_H
#define FREETVBOX_RECORDING_PICTURES_FILE_H

#include <stddef.h>
#include <stdint.h>

#define PICTURES_WIDTH 360
#define PICTURES_HEIGHT 202
#define PICTURES_STEP_MS 10000
#define PICTURES_SLOT_LIMIT 8640
#define PICTURES_PICTURE_LIMIT (48 * 1024)
#define PICTURES_FILE_LIMIT (256 * 1024 * 1024)
#define PICTURES_TIME_LIMIT_MS (48 * 3600 * 1000)
#define PICTURES_TRY_LIMIT 2
#define PICTURES_OPEN_LIMIT 3
#define PICTURES_PATH_LIMIT 512

enum pictures_slot_state {
  PICTURES_SLOT_EMPTY,
  PICTURES_SLOT_READY,
  PICTURES_SLOT_FAILED,
};

struct pictures_header {
  char magic[8];
  uint32_t version;
  uint32_t slots;
  uint32_t step_ms;
  uint32_t duration_ms;
  uint16_t width;
  uint16_t height;
  uint32_t complete;
  uint64_t recording_size;
  char recording[PICTURES_PATH_LIMIT];
  uint32_t opens;
  uint32_t checksum;
};

struct pictures_slot {
  int32_t time_ms;
  uint32_t offset;
  uint32_t length;
  uint32_t checksum;
  uint32_t state;
  uint32_t tries;
};

int pictures_file_describe(struct pictures_header *header, const char *recording,
  uint64_t recording_size, int duration_seconds);
int pictures_file_create(int fd, struct pictures_header *header);
int pictures_file_write_header(int fd, struct pictures_header *header);
int pictures_file_read_header(int fd, struct pictures_header *header);
int pictures_file_read_slots(int fd, const struct pictures_header *header,
  struct pictures_slot *slots);
int pictures_file_write_slot(int fd, uint32_t index, const struct pictures_slot *slot);
int pictures_file_add_picture(int fd, uint32_t index, struct pictures_slot *slot,
  const uint8_t *bytes);
int pictures_file_read_picture(int fd, const struct pictures_slot *slot, uint8_t *bytes);
uint32_t pictures_file_end(const struct pictures_header *header,
  const struct pictures_slot *slots);
int pictures_file_nearest(const struct pictures_slot *slots, int count, int64_t time_ms,
  int tolerance_ms);
int pictures_file_ready_count(const struct pictures_slot *slots, int count);

#endif
