#ifndef FREETVBOX_CHANNEL_SCAN_RULES_H
#define FREETVBOX_CHANNEL_SCAN_RULES_H

#include <stdint.h>
#include "ui.h"

#define CHANNEL_SCAN_PLAN_LIMIT 64
#define CHANNEL_SCAN_MUX_LIMIT 128
#define CHANNEL_SCAN_LOCK_SECONDS 20
#define CHANNEL_SCAN_SCAN_SECONDS (15 * 60)
#define CHANNEL_SCAN_MAP_SECONDS (5 * 60)
#define CHANNEL_SCAN_GROUP_SECONDS (5 * 60)
#define CHANNEL_SCAN_STALL_SECONDS (2 * 60)
#define CHANNEL_SCAN_UNREADABLE UI_WEAK_UNREADABLE
#define CHANNEL_SCAN_MUX_URL "http://127.0.0.1:9990/mux/"

struct channel_scan_tuning {
  uint32_t frequency_hz;
  int bandwidth_mhz;
};

struct channel_scan_reading {
  int tuner_found;
  int locked;
  int strength_percent;
  int errors;
};

enum channel_scan_finding {
  CHANNEL_SCAN_UNCHECKED,
  CHANNEL_SCAN_NO_SIGNAL,
  CHANNEL_SCAN_SIGNAL,
};

struct channel_scan_booking {
  int64_t start;
  int64_t stop;
  int recording_now;
};

struct channel_scan_mux {
  char uuid[40];
  uint32_t frequency_hz;
  int scanned_ok;
  int services;
  int onid;
  int tsid;
  int channels;
  int added_now;
  int weak;
};

int channel_scan_plan(const char *zone, struct channel_scan_tuning *out, int limit);
int channel_scan_worst_case_seconds(enum ui_channel_scan_stage stage, int frequencies_left);
enum ui_channel_scan_refusal channel_scan_refusal(const struct channel_scan_booking *bookings,
  int count, int64_t now, int window_seconds);
enum channel_scan_finding channel_scan_finding(const struct channel_scan_reading *reading);
int channel_scan_weak(const struct channel_scan_reading *reading);
struct channel_scan_reading channel_scan_better(const struct channel_scan_reading *first,
  const struct channel_scan_reading *second);
int channel_scan_mapped(const struct channel_scan_mux *mux);
int channel_scan_set_aside(const struct channel_scan_mux *muxes, int count, int *out);
int channel_scan_unsettled(const struct channel_scan_mux *mux);
uint32_t channel_scan_mux_frequency(const char *iptv_url);
int channel_scan_unknown(const struct channel_scan_tuning *plan, int plan_count,
  const struct channel_scan_mux *muxes, int mux_count, struct channel_scan_tuning *out);
int channel_scan_duplicates(const struct channel_scan_mux *muxes, int count, int *out);

#endif
