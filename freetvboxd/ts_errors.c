#include <string.h>
#include "ts_errors.h"

#define PACKET 188
#define SYNC 0x47
#define NULL_PID 0x1fff
#define COUNTER_KNOWN 0x80

static unsigned judge(struct ts_errors *errors, const uint8_t *header);

void ts_errors_reset(struct ts_errors *errors) {
  memset(errors, 0, sizeof *errors);
}

unsigned ts_errors_feed(struct ts_errors *errors, const void *data, size_t size) {
  const uint8_t *bytes = data;
  unsigned found = 0;
  size_t i = 0;
  while (i < size) {
    if (!errors->at && bytes[i] != SYNC) {
      i++;
      continue;
    }
    const size_t left_in_packet = PACKET - errors->at;
    const size_t step = left_in_packet < size - i ? left_in_packet : size - i;
    for (size_t k = 0; k < step && errors->at + k < TS_ERRORS_HEADER; k++) {
      errors->header[errors->at + k] = bytes[i + k];
    }
    i += step;
    errors->at += step;
    if (errors->at < PACKET) continue;
    errors->at = 0;
    found += judge(errors, errors->header);
  }
  return found;
}

static unsigned judge(struct ts_errors *errors, const uint8_t *header) {
  const unsigned pid = ((header[1] & 0x1fu) << 8) | header[2];
  if (header[1] & 0x80) {
    errors->next_counter[pid] = 0;
    return 1;
  }
  const int has_payload = header[3] & 0x10;
  if (pid == NULL_PID || !has_payload) return 0;
  const int has_adaptation = header[3] & 0x20;
  const int restarts = has_adaptation && header[4] > 0 && (header[5] & 0x80);
  const uint8_t counter = header[3] & 0x0f;
  const uint8_t expected = errors->next_counter[pid];
  errors->next_counter[pid] = COUNTER_KNOWN | ((counter + 1) & 0x0f);
  if (!(expected & COUNTER_KNOWN) || restarts) return 0;
  const int repeated = counter == ((expected - 1) & 0x0f);
  return counter != (expected & 0x0f) && !repeated;
}
