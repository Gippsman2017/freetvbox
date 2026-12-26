#ifndef FREETVBOX_LATE_RECORDINGS_H
#define FREETVBOX_LATE_RECORDINGS_H

#include <stdint.h>
#include "cjson/cJSON.h"

#define LATE_RECORDINGS_LONGEST_SECONDS (90 * 60)
#define LATE_RECORDINGS_GRACE_SECONDS 15
#define LATE_RECORDINGS_CHECK_SECONDS 30
#define LATE_RECORDINGS_LEAD_SECONDS 45
#define LATE_RECORDINGS_LEAD_CHECK_SECONDS 15
#define LATE_RECORDINGS_AHEAD_SECONDS 105
#define LATE_RECORDINGS_GUIDE_GAP_SECONDS (30 * 60)

enum late_recording_state {
  LATE_RECORDING_ON_TIME,
  LATE_RECORDING_RUNNING_LATE,
  LATE_RECORDING_OVERDUE,
};

typedef int (*late_recordings_stop_fn)(const char *uuid);

#define LATE_RECORDINGS_START_SHIFT_SECONDS 120

struct late_programme {
  const char *recording_uuid;
  uint32_t event_id;
  uint16_t dvb_event_id;
  int64_t start;
};

typedef int (*late_recordings_on_air_fn)(uint16_t service_id, uint16_t dvb_event_id);

struct late_recordings_steps {
  int (*still_on)(const char *channel_uuid, struct late_programme programme, int64_t now);
  int (*tuner_free_until)(const char *uuid, int64_t stop);
  int (*save_extra_minutes)(const char *uuid, int minutes, int64_t stop);
};

enum late_recording_state late_recordings_state(int64_t planned_stop, int recording_now, int follow,
  int64_t now);
int64_t late_recordings_busy_until(int64_t planned_stop, int recording_now, int64_t now);
int late_recordings_stop_overdue(const cJSON *upcoming, int follow, int64_t now,
  late_recordings_stop_fn stop);
void late_recordings_remember_events(cJSON *upcoming);
int late_recordings_extend(const cJSON *upcoming, int64_t now,
  const struct late_recordings_steps *steps);
int late_recordings_still_on(const cJSON *first_listed, struct late_programme programme,
  int64_t now);
int late_recordings_still_broadcast(const cJSON *services, const char *channel_uuid,
  uint16_t dvb_event_id, late_recordings_on_air_fn on_air);
int late_recordings_next_check(const cJSON *upcoming, int follow, int64_t now, int longest_wait);

#endif
