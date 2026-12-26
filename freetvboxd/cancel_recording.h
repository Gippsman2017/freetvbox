#ifndef FREETVBOX_CANCEL_RECORDING_H
#define FREETVBOX_CANCEL_RECORDING_H

#include "cjson/cJSON.h"

enum cancel_result {
  CANCEL_DONE,
  CANCEL_ALREADY_RECORDING,
  CANCEL_GONE,
  CANCEL_FAILED,
};

struct cancel_port {
  cJSON *(*get)(const char *path);
  int (*post)(const char *path, const char *form);
};

enum cancel_result cancel_recording(const struct cancel_port *port, const char *uuid);

#endif
