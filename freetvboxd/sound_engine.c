#include <string.h>
#include "sound_engine.h"
#include "sound_mix.h"

#define CHANNELS 2
#define REV_RISE_PER_SECOND 1.2f
#define REV_FALL_PER_SECOND 1.6f
#define LOAD_PER_SECOND 6.0f
#define SQUEAL_RISE_PER_SECOND 12.0f
#define SQUEAL_FALL_PER_SECOND 5.0f
#define PRESENCE_RISE_PER_SECOND 4.0f
#define PRESENCE_FALL_PER_SECOND 6.0f
#define QUIET_LEVEL 0.09f
#define LOUD_LEVEL 0.2f
#define SQUEAL_LEVEL 0.3f
#define SQUEAL_REV_SHARE 0.15f

struct gains {
  float on_throttle;
  float off_throttle;
  float squeal;
};

static void move_toward_targets(struct sound_engine *engine, float seconds);
static struct gains gains_now(const struct sound_engine *engine);
static void mix_gliding(struct sound_engine *engine, int32_t *sum, uint32_t frames,
  struct gains from, struct gains to);
static int loops_ready(const struct sound_engine *engine);
static float loop_sample(const struct sound_clip *clip, const struct sound_engine_loop *loop);
static void step_loop(struct sound_engine_loop *loop, uint32_t step, uint32_t length);
static uint32_t engine_length(const struct sound_engine *engine);
static float toward(float value, float target, float rise, float fall);
static float clamped(float value, float lowest, float highest);

void sound_engine_use(struct sound_engine *engine, const struct sound_clip *on_throttle,
  const struct sound_clip *off_throttle, const struct sound_clip *squeal) {
  engine->on_throttle = on_throttle;
  engine->off_throttle = off_throttle;
  engine->squeal = squeal;
}

void sound_engine_drive(struct sound_engine *engine, const struct sound_engine_drive *drive) {
  engine->quiet_frames = 0;
  if (!(drive->rev > 0)) {
    sound_engine_stop(engine);
    return;
  }
  engine->target.rev = clamped(drive->rev, SOUND_ENGINE_LOWEST_REV, SOUND_ENGINE_HIGHEST_REV);
  engine->target.load = clamped(drive->load, 0, 1);
  engine->target.squeal = clamped(drive->squeal, 0, 1);
  engine->presence_target = 1;
  if (engine->presence > 0) return;
  engine->now.rev = SOUND_ENGINE_IDLE_REV;
  engine->now.load = engine->target.load;
  engine->now.squeal = 0;
}

void sound_engine_stop(struct sound_engine *engine) {
  engine->presence_target = 0;
  engine->target.squeal = 0;
}

void sound_engine_silence(struct sound_engine *engine) {
  const struct sound_clip *on_throttle = engine->on_throttle;
  const struct sound_clip *off_throttle = engine->off_throttle;
  const struct sound_clip *squeal = engine->squeal;
  memset(engine, 0, sizeof *engine);
  sound_engine_use(engine, on_throttle, off_throttle, squeal);
}

int sound_engine_active(const struct sound_engine *engine) {
  return loops_ready(engine) && (engine->presence > 0 || engine->presence_target > 0);
}

void sound_engine_mix(struct sound_engine *engine, int32_t *sum, uint32_t frames) {
  if (engine->quiet_frames < SOUND_ENGINE_TIMEOUT_FRAMES) engine->quiet_frames += frames;
  if (engine->quiet_frames >= SOUND_ENGINE_TIMEOUT_FRAMES) sound_engine_stop(engine);
  if (!sound_engine_active(engine) || !frames) return;
  const struct gains from = gains_now(engine);
  move_toward_targets(engine, (float)frames / (float)SOUND_OUTPUT_RATE);
  mix_gliding(engine, sum, frames, from, gains_now(engine));
}

static void move_toward_targets(struct sound_engine *engine, float seconds) {
  struct sound_engine_drive *now = &engine->now;
  const struct sound_engine_drive *target = &engine->target;
  engine->presence = toward(engine->presence, engine->presence_target,
    PRESENCE_RISE_PER_SECOND * seconds, PRESENCE_FALL_PER_SECOND * seconds);
  now->rev = toward(now->rev, target->rev, REV_RISE_PER_SECOND * seconds,
    REV_FALL_PER_SECOND * seconds);
  now->load = toward(now->load, target->load, LOAD_PER_SECOND * seconds,
    LOAD_PER_SECOND * seconds);
  now->squeal = toward(now->squeal, target->squeal, SQUEAL_RISE_PER_SECOND * seconds,
    SQUEAL_FALL_PER_SECOND * seconds);
}

static struct gains gains_now(const struct sound_engine *engine) {
  const float load = engine->now.load;
  const float level = engine->presence * (QUIET_LEVEL + (LOUD_LEVEL - QUIET_LEVEL) * load);
  return (struct gains){level * load, level * (1 - load),
    engine->presence * engine->now.squeal * SQUEAL_LEVEL};
}

static void mix_gliding(struct sound_engine *engine, int32_t *sum, uint32_t frames,
  struct gains from, struct gains to) {
  const float share = 1.0f / (float)frames;
  const struct gains slope = {(to.on_throttle - from.on_throttle) * share,
    (to.off_throttle - from.off_throttle) * share, (to.squeal - from.squeal) * share};
  const uint32_t engine_step = (uint32_t)(engine->now.rev * SOUND_PHASE_ONE);
  const float squeal_rev = 1 - SQUEAL_REV_SHARE + SQUEAL_REV_SHARE * engine->now.rev;
  const uint32_t squeal_step = (uint32_t)(squeal_rev * SOUND_PHASE_ONE);
  const int squealing = from.squeal > 0 || to.squeal > 0;
  const uint32_t length = engine_length(engine);
  struct gains gain = from;
  for (uint32_t i = 0; i < frames; i++) {
    float value = loop_sample(engine->on_throttle, &engine->engine_loop) * gain.on_throttle +
      loop_sample(engine->off_throttle, &engine->engine_loop) * gain.off_throttle;
    step_loop(&engine->engine_loop, engine_step, length);
    if (squealing) {
      value += loop_sample(engine->squeal, &engine->squeal_loop) * gain.squeal;
      step_loop(&engine->squeal_loop, squeal_step, engine->squeal->length);
    }
    sum[i * CHANNELS] += (int32_t)value;
    sum[i * CHANNELS + 1] += (int32_t)value;
    gain.on_throttle += slope.on_throttle;
    gain.off_throttle += slope.off_throttle;
    gain.squeal += slope.squeal;
  }
}

static int loops_ready(const struct sound_engine *engine) {
  return engine->on_throttle && engine->off_throttle && engine->squeal &&
    engine->on_throttle->length > 1 && engine->off_throttle->length > 1 &&
    engine->squeal->length > 1;
}

static float loop_sample(const struct sound_clip *clip, const struct sound_engine_loop *loop) {
  const uint32_t next = loop->position + 1 < clip->length ? loop->position + 1 : 0;
  const float now = clip->samples[loop->position];
  const float later = clip->samples[next];
  return now + (later - now) * (float)loop->phase * (1.0f / SOUND_PHASE_ONE);
}

static void step_loop(struct sound_engine_loop *loop, uint32_t step, uint32_t length) {
  loop->phase += step;
  loop->position += loop->phase >> 16;
  loop->phase &= SOUND_PHASE_ONE - 1;
  while (loop->position >= length) loop->position -= length;
}

static uint32_t engine_length(const struct sound_engine *engine) {
  const uint32_t on_length = engine->on_throttle->length;
  const uint32_t off_length = engine->off_throttle->length;
  return on_length < off_length ? on_length : off_length;
}

static float toward(float value, float target, float rise, float fall) {
  if (value < target) return value + rise < target ? value + rise : target;
  return value - fall > target ? value - fall : target;
}

static float clamped(float value, float lowest, float highest) {
  if (!(value >= lowest)) return lowest;
  return value > highest ? highest : value;
}
