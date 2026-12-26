#ifndef FREETVBOX_OWN_STREAMS_API_H
#define FREETVBOX_OWN_STREAMS_API_H

#include <stddef.h>
#include "own_streams.h"

#define OWN_STREAMS_API_PREFIX "/streams"
#define OWN_STREAMS_BODY_LIMIT (192 * 1024)

struct own_streams_hooks {
  void (*changed)(void);
  int64_t (*now)(void);
  int (*play)(const char *id);
  int (*save_logo)(const char *id, const char *base64);
  void (*remove_logo)(const char *id);
  char *(*refuse_play)(int *status);
  char *(*refuse_change)(const char *id, const char *pin, int *status);
};

int own_streams_api_run(const char *method, const char *path, const char *body,
  const struct own_streams_hooks *hooks, char **json);

#endif
