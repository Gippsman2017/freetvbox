#include <unistd.h>
#include "channel_scan_signal.h"
#include "freetvboxd.h"

#ifndef CHANNEL_SCAN_TUNER_WAIT_SECONDS
#define CHANNEL_SCAN_TUNER_WAIT_SECONDS CHANNEL_SCAN_LOCK_SECONDS
#endif

static struct channel_scan_reading read_when_tuner_free(const struct channel_scan_tuning *tuning);
static struct channel_scan_reading read_once(const struct channel_scan_tuning *tuning);

struct channel_scan_reading channel_scan_read_signal(const struct channel_scan_tuning *tuning) {
  const struct channel_scan_reading first = read_when_tuner_free(tuning);
  if (!channel_scan_weak(&first)) return first;
  const struct channel_scan_reading second = read_when_tuner_free(tuning);
  if (!second.tuner_found) return second;
  return channel_scan_better(&first, &second);
}

static struct channel_scan_reading read_when_tuner_free(const struct channel_scan_tuning *tuning) {
  struct channel_scan_reading reading = read_once(tuning);
  for (int waited = 0; !reading.tuner_found && waited < CHANNEL_SCAN_TUNER_WAIT_SECONDS; waited++) {
    sleep(1);
    reading = read_once(tuning);
  }
  return reading;
}

static struct channel_scan_reading read_once(const struct channel_scan_tuning *tuning) {
  const struct freetvboxd_signal signal = freetvboxd_check_signal(tuning->frequency_hz,
    (uint32_t)tuning->bandwidth_mhz);
  return (struct channel_scan_reading){
    .tuner_found = signal.state != FREETVBOXD_SIGNAL_NO_TUNER,
    .locked = signal.state == FREETVBOXD_SIGNAL_LOCKED,
    .strength_percent = signal.strength_percent,
    .errors = signal.errors == FREETVBOXD_SIGNAL_UNREADABLE ? CHANNEL_SCAN_UNREADABLE
      : signal.errors,
  };
}
