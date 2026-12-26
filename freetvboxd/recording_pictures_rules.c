#include "recording_pictures_rules.h"

static int recording_soon(const struct pictures_inputs *inputs);
static int heat_allows(int celsius, int *too_hot);

enum pictures_verdict pictures_decide(const struct pictures_inputs *inputs, int *too_hot) {
  if (inputs->switched_off) return PICTURES_OFF;
  if (inputs->recording_now || recording_soon(inputs)) return PICTURES_WAIT_RECORDING;
  if (!heat_allows(inputs->celsius, too_hot)) return PICTURES_WAIT_HEAT;
  if (inputs->free_bytes < PICTURES_FREE_BYTES_FLOOR) return PICTURES_WAIT_DISK;
  if (inputs->watched_needs_pictures) return PICTURES_RUN_WATCHED;
  if (inputs->playing) return PICTURES_WAIT_TV;
  if (!inputs->standing_by && inputs->idle_seconds < PICTURES_IDLE_SECONDS) {
    return PICTURES_WAIT_USE;
  }
  return inputs->ad_scan_working ? PICTURES_WAIT_AD_SCAN : PICTURES_RUN_IDLE;
}

const char *pictures_verdict_name(enum pictures_verdict verdict) {
  static const char *const names[] = {
    [PICTURES_OFF] = "off", [PICTURES_WAIT_RECORDING] = "recording",
    [PICTURES_WAIT_HEAT] = "heat", [PICTURES_WAIT_DISK] = "disk", [PICTURES_WAIT_TV] = "tv",
    [PICTURES_WAIT_USE] = "use", [PICTURES_WAIT_AD_SCAN] = "ad_scan",
    [PICTURES_RUN_WATCHED] = "run_watched", [PICTURES_RUN_IDLE] = "run_idle",
  };
  return verdict <= PICTURES_RUN_IDLE ? names[verdict] : "unknown";
}

static int recording_soon(const struct pictures_inputs *inputs) {
  return inputs->next_recording_start &&
    inputs->next_recording_start - inputs->now <= PICTURES_RECORDING_LEAD_SECONDS;
}

static int heat_allows(int celsius, int *too_hot) {
  if (celsius <= 0) return 0;
  if (celsius >= PICTURES_STOP_CELSIUS) *too_hot = 1;
  if (*too_hot && celsius <= PICTURES_RESUME_CELSIUS) *too_hot = 0;
  return !*too_hot;
}
