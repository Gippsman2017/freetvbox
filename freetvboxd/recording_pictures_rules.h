#ifndef FREETVBOX_RECORDING_PICTURES_RULES_H
#define FREETVBOX_RECORDING_PICTURES_RULES_H

#include <stdint.h>

#define PICTURES_STOP_CELSIUS 88
#define PICTURES_RESUME_CELSIUS 82
#define PICTURES_RECORDING_LEAD_SECONDS 120
#define PICTURES_IDLE_SECONDS 300
#define PICTURES_FREE_BYTES_FLOOR (5LL * 1024 * 1024 * 1024)

enum pictures_verdict {
  PICTURES_OFF,
  PICTURES_WAIT_RECORDING,
  PICTURES_WAIT_HEAT,
  PICTURES_WAIT_DISK,
  PICTURES_WAIT_TV,
  PICTURES_WAIT_USE,
  PICTURES_WAIT_AD_SCAN,
  PICTURES_RUN_WATCHED,
  PICTURES_RUN_IDLE,
};

struct pictures_inputs {
  int switched_off;
  int recording_now;
  int64_t now;
  int64_t next_recording_start;
  int celsius;
  int64_t free_bytes;
  int watched_needs_pictures;
  int playing;
  int standing_by;
  int idle_seconds;
  int ad_scan_working;
};

enum pictures_verdict pictures_decide(const struct pictures_inputs *inputs, int *too_hot);
const char *pictures_verdict_name(enum pictures_verdict verdict);

#endif
