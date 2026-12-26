#ifndef FREETVBOX_TUNER_SHARING_H
#define FREETVBOX_TUNER_SHARING_H

#include <stdint.h>

#define TUNER_SHARING_PATH "/tuner-sharing"

struct tuner_sharing_state {
  int on;
  int allowed;
  const char *name;
  const char *mac;
};

unsigned tuner_sharing_peer_of(const char *path);
uint32_t tuner_sharing_device_id(const char *mac);
int tuner_sharing_id_valid(uint32_t id);
char *tuner_sharing_json(const struct tuner_sharing_state *state);

#endif
