#include <pthread.h>
#include <stdio.h>
#include <string.h>
#include "monotonic.h"
#include "vendor_call_log.h"

#define US_PER_MS 1000

struct quiet_line {
  int64_t at_us;
  unsigned unlogged;
};

struct call_record {
  unsigned count;
  unsigned slow;
  unsigned refused;
  int64_t began_us;
  int64_t longest_us;
  int64_t logged_us;
  struct quiet_line slow_line;
  struct quiet_line refused_line;
};

static struct call_record records[VENDOR_CALL_KINDS];
static pthread_mutex_t record_lock = PTHREAD_MUTEX_INITIALIZER;

static int note_length(struct call_record *record, int64_t length_us, int64_t now_us);
static int line_due(struct quiet_line *line, int64_t now_us, int urgent);
static size_t describe_record(char *out, size_t size, const char *name,
  const struct call_record *record, int64_t now_us);
static const char *name_of(enum vendor_call_kind kind);

struct vendor_call vendor_call_begin(enum vendor_call_kind kind) {
  const struct vendor_call call = {kind, monotonic_us()};
  pthread_mutex_lock(&record_lock);
  records[kind].began_us = call.began_us;
  pthread_mutex_unlock(&record_lock);
  return call;
}

int vendor_call_end(const struct vendor_call *call, int rc) {
  const int64_t now_us = monotonic_us();
  const int64_t length_us = now_us - call->began_us;
  struct call_record *record = &records[call->kind];
  pthread_mutex_lock(&record_lock);
  const unsigned unlogged = record->slow_line.unlogged;
  const int due = note_length(record, length_us, now_us);
  pthread_mutex_unlock(&record_lock);
  if (due) {
    printf("FREETVBOXD PLAYER VENDOR SLOW CALL=%s RC=%d MS=%lld UNLOGGED=%u\n",
      name_of(call->kind), rc, (long long)(length_us / US_PER_MS), unlogged);
  }
  return rc;
}

void vendor_call_refused(enum vendor_call_kind kind, const char *reason) {
  struct call_record *record = &records[kind];
  pthread_mutex_lock(&record_lock);
  record->refused++;
  const unsigned unlogged = record->refused_line.unlogged;
  const int due = line_due(&record->refused_line, monotonic_us(), 0);
  pthread_mutex_unlock(&record_lock);
  if (!due) return;
  printf("FREETVBOXD PLAYER VENDOR REFUSED CALL=%s REASON=%s UNLOGGED=%u\n", name_of(kind), reason,
    unlogged);
}

int64_t vendor_call_running_ms(const char **name) {
  int64_t longest_us = 0;
  *name = "NONE";
  pthread_mutex_lock(&record_lock);
  const int64_t now_us = monotonic_us();
  for (int kind = 0; kind < VENDOR_CALL_KINDS; kind++) {
    const int64_t running_us = records[kind].began_us ? now_us - records[kind].began_us : 0;
    if (running_us <= longest_us) continue;
    longest_us = running_us;
    *name = name_of((enum vendor_call_kind)kind);
  }
  pthread_mutex_unlock(&record_lock);
  return longest_us / US_PER_MS;
}

void vendor_calls_describe(char *out, size_t size) {
  struct call_record copy[VENDOR_CALL_KINDS];
  pthread_mutex_lock(&record_lock);
  memcpy(copy, records, sizeof copy);
  pthread_mutex_unlock(&record_lock);
  const int64_t now_us = monotonic_us();
  size_t used = 0;
  for (int kind = 0; kind < VENDOR_CALL_KINDS && used < size; kind++) {
    used += describe_record(out + used, size - used, name_of((enum vendor_call_kind)kind),
      &copy[kind], now_us);
  }
}

static int note_length(struct call_record *record, int64_t length_us, int64_t now_us) {
  record->count++;
  record->began_us = 0;
  if (length_us > record->longest_us) record->longest_us = length_us;
  if (length_us <= VENDOR_CALL_SLOW_MS * US_PER_MS) return 0;
  record->slow++;
  if (!line_due(&record->slow_line, now_us, length_us >= 2 * record->logged_us)) return 0;
  record->logged_us = length_us;
  return 1;
}

static int line_due(struct quiet_line *line, int64_t now_us, int urgent) {
  const int waited = !line->at_us ||
    now_us - line->at_us >= (int64_t)VENDOR_CALL_LINE_GAP_MS * US_PER_MS;
  if (!waited && !urgent) {
    line->unlogged++;
    return 0;
  }
  *line = (struct quiet_line){.at_us = now_us};
  return 1;
}

static size_t describe_record(char *out, size_t size, const char *name,
  const struct call_record *record, int64_t now_us) {
  const int64_t running_us = record->began_us ? now_us - record->began_us : 0;
  return (size_t)snprintf(out, size,
    "CALL=%s COUNT=%u LONGEST_MS=%.1f SLOW=%u REFUSED=%u RUNNING_MS=%lld\n", name, record->count,
    (double)record->longest_us / US_PER_MS, record->slow, record->refused,
    (long long)(running_us / US_PER_MS));
}

static const char *name_of(enum vendor_call_kind kind) {
  static const char *const names[VENDOR_CALL_KINDS] = {"START", "STOP", "PAUSE", "RESUME", "SEEK",
    "SPEED", "GROW"};
  return names[kind];
}
