#ifndef FREETVBOX_SOUND_ENGINE_H
#define FREETVBOX_SOUND_ENGINE_H

#include <stdint.h>

#define SOUND_ENGINE_TIMEOUT_FRAMES 9600u
#define SOUND_ENGINE_IDLE_REV 0.5f
#define SOUND_ENGINE_LOWEST_REV 0.4f
#define SOUND_ENGINE_HIGHEST_REV 2.0f

struct sound_clip;

struct sound_engine_drive {
  float rev;
  float load;
  float squeal;
};

struct sound_engine_loop {
  uint32_t position;
  uint32_t phase;
};

struct sound_engine {
  const struct sound_clip *on_throttle;
  const struct sound_clip *off_throttle;
  const struct sound_clip *squeal;
  struct sound_engine_loop engine_loop;
  struct sound_engine_loop squeal_loop;
  struct sound_engine_drive target;
  struct sound_engine_drive now;
  float presence;
  float presence_target;
  uint32_t quiet_frames;
};

void sound_engine_use(struct sound_engine *engine, const struct sound_clip *on_throttle,
  const struct sound_clip *off_throttle, const struct sound_clip *squeal);
void sound_engine_drive(struct sound_engine *engine, const struct sound_engine_drive *drive);
void sound_engine_stop(struct sound_engine *engine);
void sound_engine_silence(struct sound_engine *engine);
int sound_engine_active(const struct sound_engine *engine);
void sound_engine_mix(struct sound_engine *engine, int32_t *sum, uint32_t frames);

#endif
