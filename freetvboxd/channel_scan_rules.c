#include <stdlib.h>
#include <string.h>
#include "channel_scan_rules.h"

#define MHZ 1000000.0

static const double au_vhf_mhz[] = {177.5, 184.5, 191.5, 198.5, 205.625, 212.5, 219.5, 226.5};

static int add_tuning(struct channel_scan_tuning *out, int count, int limit, double mhz,
  int bandwidth);
static int australian_plan(struct channel_scan_tuning *out, int limit);
static int european_plan(struct channel_scan_tuning *out, int limit);
static int has_frequency(const struct channel_scan_mux *muxes, int count, uint32_t frequency);
static int same_stream(const struct channel_scan_mux *a, const struct channel_scan_mux *b);
static int kept_original(const struct channel_scan_mux *muxes, int count,
  const struct channel_scan_mux *added);
static int channels_kept_elsewhere(const struct channel_scan_mux *muxes, int count,
  const struct channel_scan_mux *weak);
static int doomed(const struct channel_scan_mux *muxes, int count,
  const struct channel_scan_mux *mux);

int channel_scan_plan(const char *zone, struct channel_scan_tuning *out, int limit) {
  if (zone && !strncmp(zone, "Europe/", 7)) return european_plan(out, limit);
  return australian_plan(out, limit);
}

int channel_scan_worst_case_seconds(enum ui_channel_scan_stage stage, int frequencies_left) {
  const int map = CHANNEL_SCAN_MAP_SECONDS;
  const int scans = 2 * CHANNEL_SCAN_SCAN_SECONDS;
  if (stage == UI_CHANNEL_SCAN_ADDING_CHANNELS) return map;
  if (stage == UI_CHANNEL_SCAN_SCANNING) return scans + map;
  return frequencies_left * CHANNEL_SCAN_LOCK_SECONDS + scans + map;
}

enum channel_scan_finding channel_scan_finding(const struct channel_scan_reading *reading) {
  if (!reading->tuner_found) return CHANNEL_SCAN_UNCHECKED;
  return reading->locked ? CHANNEL_SCAN_SIGNAL : CHANNEL_SCAN_NO_SIGNAL;
}

int channel_scan_weak(const struct channel_scan_reading *reading) {
  if (!reading->tuner_found || !reading->locked) return 0;
  return reading->strength_percent < UI_SIGNAL_WEAK_PERCENT || reading->errors > 0 ||
    reading->errors == CHANNEL_SCAN_UNREADABLE;
}

struct channel_scan_reading channel_scan_better(const struct channel_scan_reading *first,
  const struct channel_scan_reading *second) {
  if (!second->tuner_found || !second->locked) return *first;
  if (channel_scan_weak(first) != channel_scan_weak(second)) {
    return channel_scan_weak(first) ? *second : *first;
  }
  if (second->errors == CHANNEL_SCAN_UNREADABLE) return *first;
  if (first->errors == CHANNEL_SCAN_UNREADABLE) return *second;
  return second->errors < first->errors ? *second : *first;
}

int channel_scan_mapped(const struct channel_scan_mux *mux) {
  return channel_scan_unsettled(mux) && !mux->weak;
}

int channel_scan_set_aside(const struct channel_scan_mux *muxes, int count, int *out) {
  int found = 0;
  for (int i = 0; i < count; i++) {
    const struct channel_scan_mux *mux = &muxes[i];
    if (mux->weak && !mux->channels && !doomed(muxes, count, mux)) out[found++] = i;
  }
  return found;
}

int channel_scan_unsettled(const struct channel_scan_mux *mux) {
  return mux->added_now || mux->channels == 0;
}

enum ui_channel_scan_refusal channel_scan_refusal(const struct channel_scan_booking *bookings,
  int count, int64_t now, int window_seconds) {
  enum ui_channel_scan_refusal refusal = UI_CHANNEL_SCAN_ALLOWED;
  for (int i = 0; i < count; i++) {
    const struct channel_scan_booking *booking = &bookings[i];
    if (booking->recording_now) return UI_CHANNEL_SCAN_RECORDING_NOW;
    const int starts_soon = booking->start < now + window_seconds &&
      booking->stop > now;
    if (starts_soon) refusal = UI_CHANNEL_SCAN_RECORDING_SOON;
  }
  return refusal;
}

uint32_t channel_scan_mux_frequency(const char *iptv_url) {
  const size_t prefix = strlen(CHANNEL_SCAN_MUX_URL);
  if (!iptv_url || strncmp(iptv_url, CHANNEL_SCAN_MUX_URL, prefix)) return 0;
  char *end = NULL;
  const unsigned long frequency = strtoul(iptv_url + prefix, &end, 10);
  if (end == iptv_url + prefix || (*end && *end != '/' && *end != '?')) return 0;
  return (uint32_t)frequency;
}

int channel_scan_unknown(const struct channel_scan_tuning *plan, int plan_count,
  const struct channel_scan_mux *muxes, int mux_count, struct channel_scan_tuning *out) {
  int count = 0;
  for (int i = 0; i < plan_count; i++) {
    if (!has_frequency(muxes, mux_count, plan[i].frequency_hz)) out[count++] = plan[i];
  }
  return count;
}

int channel_scan_duplicates(const struct channel_scan_mux *muxes, int count, int *out) {
  int found = 0;
  for (int i = 0; i < count; i++) {
    if (doomed(muxes, count, &muxes[i])) out[found++] = i;
  }
  return found;
}

static int australian_plan(struct channel_scan_tuning *out, int limit) {
  int count = 0;
  for (size_t i = 0; i < sizeof au_vhf_mhz / sizeof au_vhf_mhz[0]; i++) {
    count = add_tuning(out, count, limit, au_vhf_mhz[i], 7);
  }
  for (int number = 28; number <= 51; number++) {
    count = add_tuning(out, count, limit, 529.5 + 7 * (number - 28), 7);
  }
  return count;
}

static int european_plan(struct channel_scan_tuning *out, int limit) {
  int count = 0;
  for (int number = 5; number <= 12; number++) {
    count = add_tuning(out, count, limit, 177.5 + 7 * (number - 5), 7);
  }
  for (int number = 21; number <= 60; number++) {
    count = add_tuning(out, count, limit, 474 + 8 * (number - 21), 8);
  }
  return count;
}

static int add_tuning(struct channel_scan_tuning *out, int count, int limit, double mhz,
  int bandwidth) {
  if (count >= limit) return count;
  out[count].frequency_hz = (uint32_t)(mhz * MHZ + 0.5);
  out[count].bandwidth_mhz = bandwidth;
  return count + 1;
}

static int has_frequency(const struct channel_scan_mux *muxes, int count, uint32_t frequency) {
  for (int i = 0; i < count; i++) if (muxes[i].frequency_hz == frequency) return 1;
  return 0;
}

static int same_stream(const struct channel_scan_mux *a, const struct channel_scan_mux *b) {
  return a->onid == b->onid && a->tsid == b->tsid;
}

static int doomed(const struct channel_scan_mux *muxes, int count,
  const struct channel_scan_mux *mux) {
  if (mux->channels || !channel_scan_unsettled(mux)) return 0;
  if (mux->weak) return channels_kept_elsewhere(muxes, count, mux);
  return !mux->scanned_ok || !mux->services || kept_original(muxes, count, mux);
}

static int channels_kept_elsewhere(const struct channel_scan_mux *muxes, int count,
  const struct channel_scan_mux *weak) {
  if (!weak->scanned_ok) return 0;
  for (int i = 0; i < count; i++) {
    const struct channel_scan_mux *other = &muxes[i];
    if (other == weak || !same_stream(other, weak)) continue;
    if (other->channels) return 1;
    const int usable = other->scanned_ok && other->services;
    if (!usable) continue;
    if (!other->weak) return 1;
    if (other->services > weak->services) return 1;
    if (other->services == weak->services && other < weak) return 1;
  }
  return 0;
}

static int kept_original(const struct channel_scan_mux *muxes, int count,
  const struct channel_scan_mux *added) {
  for (int i = 0; i < count; i++) {
    const struct channel_scan_mux *other = &muxes[i];
    if (other == added || other->weak || !other->scanned_ok || !other->services) continue;
    if (!same_stream(other, added)) continue;
    if (!channel_scan_unsettled(other)) return 1;
    if (other->services > added->services) return 1;
    if (other->services == added->services && other < added) return 1;
  }
  return 0;
}
