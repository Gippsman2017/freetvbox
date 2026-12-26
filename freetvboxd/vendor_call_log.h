#ifndef FREETVBOX_VENDOR_CALL_LOG_H
#define FREETVBOX_VENDOR_CALL_LOG_H

#include <stddef.h>
#include <stdint.h>

#define VENDOR_CALL_SLOW_MS 200
#define VENDOR_CALL_LINE_GAP_MS 10000
#define VENDOR_CALLS_TEXT 1024

enum vendor_call_kind {
  VENDOR_START,
  VENDOR_STOP,
  VENDOR_PAUSE,
  VENDOR_RESUME,
  VENDOR_SEEK,
  VENDOR_SPEED,
  VENDOR_GROW,
  VENDOR_CALL_KINDS,
};

struct vendor_call {
  enum vendor_call_kind kind;
  int64_t began_us;
};

struct vendor_call vendor_call_begin(enum vendor_call_kind kind);
int vendor_call_end(const struct vendor_call *call, int rc);
void vendor_call_refused(enum vendor_call_kind kind, const char *reason);
int64_t vendor_call_running_ms(const char **name);
void vendor_calls_describe(char *out, size_t size);

#endif
