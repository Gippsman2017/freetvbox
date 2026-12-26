#ifndef FREETVBOX_TS_ERRORS_H
#define FREETVBOX_TS_ERRORS_H

#include <stddef.h>
#include <stdint.h>

#define TS_ERRORS_PIDS 8192
#define TS_ERRORS_HEADER 6

struct ts_errors {
  uint8_t next_counter[TS_ERRORS_PIDS];
  uint8_t header[TS_ERRORS_HEADER];
  size_t at;
};

void ts_errors_reset(struct ts_errors *errors);
unsigned ts_errors_feed(struct ts_errors *errors, const void *data, size_t size);

#endif
