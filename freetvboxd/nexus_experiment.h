#ifndef FREETVBOX_NEXUS_EXPERIMENT_H
#define FREETVBOX_NEXUS_EXPERIMENT_H

#include <stddef.h>
#include <stdint.h>
#include "nexus_spike_plan.h"

struct nexus_layer {
  uint32_t handle;
  uint8_t *memory;
  uint32_t pitch;
  int width;
  int height;
};

void nexus_experiment_pcm_tone(const struct spike_state *state, int add_to_mixer, int over_tv,
  char *out, size_t size);
void nexus_experiment_blit(const struct spike_state *state, const struct nexus_layer *layer,
  char *out, size_t size);

#endif
