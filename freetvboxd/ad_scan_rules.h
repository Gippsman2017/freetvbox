#ifndef FREETVBOX_AD_SCAN_RULES_H
#define FREETVBOX_AD_SCAN_RULES_H

#include <stdint.h>

#define AD_SCAN_STOP_CELSIUS 88
#define AD_SCAN_RESUME_CELSIUS 82
#define AD_SCAN_RECORDING_LEAD_SECONDS 900
#define AD_SCAN_NIGHT_CPU_SECONDS 1800
#define AD_SCAN_CHECK_SECONDS 5
#define AD_SCAN_FAILURE_LIMIT 2

enum ad_scan_verdict {
  AD_SCAN_OFF,
  AD_SCAN_WAIT_RECORDING,
  AD_SCAN_WAIT_AWAKE,
  AD_SCAN_WAIT_HEAT,
  AD_SCAN_WAIT_BUDGET,
  AD_SCAN_RUN,
};

struct ad_scan_inputs {
  int enabled;
  int standing_by;
  int recording_now;
  int64_t now;
  int64_t next_recording_start;
  int celsius;
  double night_cpu_seconds;
};

enum ad_scan_verdict ad_scan_decide(const struct ad_scan_inputs *inputs, int *too_hot);
const char *ad_scan_verdict_name(enum ad_scan_verdict verdict);
long ad_scan_night_of(int64_t now, long utc_offset_seconds);

#endif
