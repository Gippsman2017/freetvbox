#ifndef FREETVBOX_APPS_TUNERS_H
#define FREETVBOX_APPS_TUNERS_H

#include <stddef.h>
#include <stdint.h>
#include "cjson/cJSON.h"

#define APPS_TUNERS_PATH "/apps/tuners"
#define APPS_TUNERS_LIMIT 8
#define APPS_TUNERS_FETCH_MS 2000
#define APPS_TUNERS_FETCH_BYTES (2 * 1024 * 1024)
#define APPS_TUNERS_FRESH_MS 2000
#define APPS_TUNERS_CATALOGUE_MS 60000
#define APPS_TUNERS_BUILD_MS 2500
#define APPS_TUNERS_RETRY_MS 2000

enum apps_tuner_holder {
  APPS_TUNER_FREE,
  APPS_TUNER_TV,
  APPS_TUNER_TVHEADEND,
};

enum apps_login_state {
  APPS_LOGIN_OFF,
  APPS_LOGIN_ON,
  APPS_LOGIN_CHANGING,
};

struct apps_tuner {
  int tuner;
  enum apps_tuner_holder holder;
  uint32_t frequency_hz;
};

struct apps_tuners_hooks {
  int (*allowed_peer)(unsigned address, int from_this_box);
  enum apps_login_state (*app_password)(char *out, size_t size);
  int (*read_tuners)(struct apps_tuner *tuners, int limit);
  unsigned (*measured_height)(const char *service);
  cJSON *(*tvheadend_get)(const char *path, int budget_ms);
  int64_t (*clock_ms)(void);
  const char *version;
};

void apps_tuners_configure(const struct apps_tuners_hooks *hooks);
char *apps_tuners_answer(const char *method, const char *request_text, unsigned peer,
  int from_this_box, size_t *size);
void apps_tuners_wipe(void *data, size_t size);

#endif
