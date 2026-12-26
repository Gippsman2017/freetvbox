#ifndef FREETVBOX_TIMESHIFT_H
#define FREETVBOX_TIMESHIFT_H

#include <stdint.h>

#define TIMESHIFT_PATH_TEXT 160

struct timeshift_spot {
  unsigned segment;
  char path[TIMESHIFT_PATH_TEXT];
  int64_t started_ms;
  int64_t available_ms;
  int closed;
  int newest;
  int64_t offset_ms;
};

enum timeshift_codec {
  TIMESHIFT_MPEG2,
  TIMESHIFT_H264,
  TIMESHIFT_HEVC,
};

struct timeshift_pids {
  uint16_t video;
  uint16_t audio;
  uint16_t pcr;
  enum timeshift_codec codec;
};

struct timeshift_picture {
  unsigned segment;
  unsigned long long offset;
  uint32_t pts;
  int64_t at_ms;
};

void timeshift_clear_leftovers(void);
int timeshift_begin(int tuner, const struct timeshift_pids *pids);
void timeshift_end(void);
int timeshift_restart_with_space(void);
void timeshift_set_limits(int hours, int64_t bytes_per_hour, int64_t wanted_free);
int timeshift_hours_now(void);
int timeshift_disk_full(void);
int64_t timeshift_held_bytes(void);
int timeshift_ready(void);
int64_t timeshift_oldest_ms(void);
int64_t timeshift_kept_since(int64_t wall_seconds);
int timeshift_stream(int client, int64_t from_ms);
int timeshift_stream_picture(int client, unsigned segment, unsigned long long offset);
int timeshift_find_picture(uint32_t pts, struct timeshift_picture *picture);
int64_t timeshift_now_ms(void);
int timeshift_find(int64_t at_ms, struct timeshift_spot *spot);
int timeshift_refresh(unsigned segment, struct timeshift_spot *spot);
int timeshift_neighbour(unsigned segment, int direction, struct timeshift_spot *spot);

#endif
