#ifndef FREETVBOX_RECORDED_LENGTH_H
#define FREETVBOX_RECORDED_LENGTH_H

#include <stddef.h>
#include <stdint.h>

int recorded_length_from_ts(const unsigned char *head, size_t head_size,
  const unsigned char *tail, size_t tail_size);
int recorded_length_choose(int planned_seconds, int probed_seconds);
int recorded_length_of_file(const char *path, int planned_seconds);
int recorded_length_between(const char *first, const char *last);
int recorded_clock_before(const char *path, uint64_t limit, uint64_t *size, uint64_t *ticks);
void recorded_length_use_store(const char *path);

#endif
