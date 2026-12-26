#include "ad_scan_rules.h"

#define NIGHT_TURNS_AT_SECONDS (12 * 3600)
#define DAY_SECONDS 86400

static int recording_soon(const struct ad_scan_inputs *inputs);
static int heat_allows(int celsius, int *too_hot);

enum ad_scan_verdict ad_scan_decide(const struct ad_scan_inputs *inputs, int *too_hot) {
  if (!inputs->enabled) return AD_SCAN_OFF;
  if (inputs->recording_now || recording_soon(inputs)) return AD_SCAN_WAIT_RECORDING;
  if (!inputs->standing_by) return AD_SCAN_WAIT_AWAKE;
  if (!heat_allows(inputs->celsius, too_hot)) return AD_SCAN_WAIT_HEAT;
  if (inputs->night_cpu_seconds >= AD_SCAN_NIGHT_CPU_SECONDS) return AD_SCAN_WAIT_BUDGET;
  return AD_SCAN_RUN;
}

const char *ad_scan_verdict_name(enum ad_scan_verdict verdict) {
  static const char *const names[] = {
    [AD_SCAN_OFF] = "off", [AD_SCAN_WAIT_RECORDING] = "recording",
    [AD_SCAN_WAIT_AWAKE] = "awake", [AD_SCAN_WAIT_HEAT] = "heat",
    [AD_SCAN_WAIT_BUDGET] = "budget", [AD_SCAN_RUN] = "run",
  };
  return verdict <= AD_SCAN_RUN ? names[verdict] : "unknown";
}

long ad_scan_night_of(int64_t now, long utc_offset_seconds) {
  const int64_t local = now + utc_offset_seconds - NIGHT_TURNS_AT_SECONDS;
  const int64_t day = local >= 0 ? local / DAY_SECONDS : (local - DAY_SECONDS + 1) / DAY_SECONDS;
  return (long)day;
}

static int recording_soon(const struct ad_scan_inputs *inputs) {
  if (!inputs->next_recording_start) return 0;
  const int64_t until = inputs->next_recording_start - inputs->now;
  return until <= AD_SCAN_RECORDING_LEAD_SECONDS;
}

static int heat_allows(int celsius, int *too_hot) {
  if (celsius <= 0) return 0;
  if (celsius >= AD_SCAN_STOP_CELSIUS) *too_hot = 1;
  if (*too_hot && celsius <= AD_SCAN_RESUME_CELSIUS) *too_hot = 0;
  return !*too_hot;
}
