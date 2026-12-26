#include <stdio.h>
#include <time.h>
#include <unistd.h>
#include "saved_clock.h"

#define CLOCK_SET_AFTER 1577836800
#define SAVE_INTERVAL_SECONDS 60
#define SAVED_CLOCK_FILE "/tmp/sda1/freetvbox/clock.saved"
#define SAVED_CLOCK_TEMP_FILE SAVED_CLOCK_FILE ".new"
#ifndef CLOCK_SYNCED_MARKER
#define CLOCK_SYNCED_MARKER "/tmp/freetvbox-clock-synced"
#endif
#ifndef CLOCK_RESTORED_MARKER
#define CLOCK_RESTORED_MARKER "/tmp/freetvbox-clock-restored"
#endif

static int restored_clock_trusted;

static int write_saved_clock(time_t now);
static long monotonic_seconds(void);

int saved_clock_set(void) {
  return time(NULL) >= CLOCK_SET_AFTER;
}

int saved_clock_synced(void) {
  return saved_clock_set() && access(CLOCK_SYNCED_MARKER, F_OK) == 0;
}

int saved_clock_confirmed(void) {
  if (!saved_clock_set()) return 0;
  return access(CLOCK_RESTORED_MARKER, F_OK) != 0 || saved_clock_synced();
}

void saved_clock_trust_restored(int trusted) {
  restored_clock_trusted = trusted;
}

int saved_clock_showable(void) {
  return saved_clock_confirmed() || (restored_clock_trusted && saved_clock_set());
}

void saved_clock_keep(void) {
  static long last_saved = -SAVE_INTERVAL_SECONDS;
  const long now_monotonic = monotonic_seconds();
  if (now_monotonic - last_saved < SAVE_INTERVAL_SECONDS) return;
  if (!saved_clock_synced()) return;
  const time_t now = time(NULL);
  if (write_saved_clock(now)) {
    printf("FREETVBOXD CLOCK_SAVE_FAILED\n");
    return;
  }
  last_saved = now_monotonic;
}

static int write_saved_clock(time_t now) {
  FILE *file = fopen(SAVED_CLOCK_TEMP_FILE, "w");
  if (!file) return 1;
  const int printed = fprintf(file, "%ld\n", (long)now) > 0;
  const int flushed = !fflush(file) && !fsync(fileno(file));
  const int closed = !fclose(file);
  if (printed && flushed && closed && !rename(SAVED_CLOCK_TEMP_FILE, SAVED_CLOCK_FILE)) return 0;
  unlink(SAVED_CLOCK_TEMP_FILE);
  return 2;
}

static long monotonic_seconds(void) {
  struct timespec now;
  clock_gettime(CLOCK_MONOTONIC, &now);
  return (long)now.tv_sec;
}
