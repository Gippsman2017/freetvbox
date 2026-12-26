#include "ui_snake_chomp.h"

#include <math.h>

#define OPEN_MS 60
#define SNAP_MS 30
#define AFTER_SNAP_MS 420
#define SEGMENT_DELAY_MS 60
#define GEM_FROM 0.5f
#define GEM_TO 0.08f
#define GEM_SHRINK 0.35f
#define GEM_STRETCH 0.18f
#define SPRING_DECAY_MS 80.0f
#define SPRING_PERIOD_MS 150.0f
#define HEAD_SQUASH 0.08f
#define HEAD_WIDEN 0.06f
#define BULGE_MS 45.0f
#define SETTLE_DELAY_MS 70.0f
#define SETTLE_MS 35.0f
#define SETTLE_DIP 0.3f
#define BULGE_WIDEN 0.14f
#define BULGE_LENGTHEN 0.03f
#define BULGE_FADE 0.88f
#define PI_F 3.14159265f
#define SEED_STRIDE 0x9e3779b9u
#define SEED_SALT 0x85ebca6bu
#define SEED_MIX 0xc2b2ae35u

static float share(int elapsed_ms, int duration_ms);
static float ease_in(float t);
static float ease_out(float t);
static float spring(int elapsed_ms);
static float bulge(int elapsed_ms);

void snake_chomp_start(struct snake_chomp *chomp, struct snake_meal meal, int approach_ms,
  int elapsed_ms) {
  *chomp = (struct snake_chomp){1, elapsed_ms, approach_ms > SNAP_MS ? approach_ms : SNAP_MS, meal};
}

int snake_chomp_age(struct snake_chomp *chomp, int elapsed_ms) {
  if (!chomp->running) return 0;
  const int before_ms = chomp->ms;
  chomp->ms += elapsed_ms;
  if (chomp->ms >= chomp->approach_ms + AFTER_SNAP_MS) chomp->running = 0;
  return before_ms < chomp->approach_ms && chomp->ms >= chomp->approach_ms;
}

int snake_chomp_live(const struct snake_chomp *chomp) {
  return chomp->running;
}

float snake_chomp_open(const struct snake_chomp *chomp) {
  if (!snake_chomp_live(chomp)) return 0.0f;
  const float opening = ease_out(share(chomp->ms, OPEN_MS));
  const int snap_start_ms = chomp->approach_ms - SNAP_MS;
  return opening * (1.0f - ease_in(share(chomp->ms - snap_start_ms, SNAP_MS)));
}

struct snake_chomp_gem snake_chomp_gem_pose(const struct snake_chomp *chomp) {
  if (!snake_chomp_live(chomp) || chomp->ms >= chomp->approach_ms) {
    return (struct snake_chomp_gem){0};
  }
  const float t = share(chomp->ms, chomp->approach_ms);
  const float pulled = ease_in(t);
  return (struct snake_chomp_gem){1, GEM_FROM + (GEM_TO - GEM_FROM) * pulled,
    1.0f - GEM_SHRINK * pulled, 1.0f + GEM_STRETCH * sinf(PI_F * t)};
}

struct snake_stretch snake_chomp_stretch(const struct snake_chomp *chomp, int index) {
  const struct snake_stretch still = {1.0f, 1.0f};
  if (!snake_chomp_live(chomp) || index > SNAKE_CHOMP_SEGMENTS) return still;
  if (!index) {
    const float amount = spring(chomp->ms - chomp->approach_ms);
    return (struct snake_stretch){1.0f - HEAD_SQUASH * amount, 1.0f + HEAD_WIDEN * amount};
  }
  const float amount = bulge(chomp->ms - chomp->approach_ms - SEGMENT_DELAY_MS * index) *
    powf(BULGE_FADE, (float)(index - 1));
  return (struct snake_stretch){1.0f + BULGE_LENGTHEN * amount, 1.0f + BULGE_WIDEN * amount};
}

struct snake_cell snake_chomp_mouth(struct snake_cell head, enum snake_direction heading) {
  const int across = heading == SNAKE_RIGHT ? 1 : heading == SNAKE_LEFT ? -1 : 0;
  const int down = heading == SNAKE_DOWN ? 1 : heading == SNAKE_UP ? -1 : 0;
  return (struct snake_cell){(int8_t)(head.x + across), (int8_t)(head.y + down)};
}

enum snake_direction snake_chomp_next_heading(const struct snake_game *game) {
  return game->turn_count ? game->turns[0] : game->heading;
}

uint32_t snake_chomp_seed(int eats, int eater) {
  uint32_t mixed = (uint32_t)eats * SEED_STRIDE ^ (uint32_t)(eater + 1) * SEED_SALT;
  mixed ^= mixed >> 16;
  mixed *= SEED_MIX;
  mixed ^= mixed >> 13;
  return mixed | 1u;
}

static float share(int elapsed_ms, int duration_ms) {
  if (elapsed_ms <= 0) return 0.0f;
  return elapsed_ms >= duration_ms ? 1.0f : (float)elapsed_ms / (float)duration_ms;
}

static float ease_in(float t) {
  return t * t;
}

static float ease_out(float t) {
  const float left = 1.0f - t;
  return 1.0f - left * left * left;
}

static float spring(int elapsed_ms) {
  if (elapsed_ms < 0) return 0.0f;
  const float t = (float)elapsed_ms;
  return expf(-t / SPRING_DECAY_MS) * cosf(2.0f * PI_F * t / SPRING_PERIOD_MS);
}

static float bulge(int elapsed_ms) {
  const float t = (float)elapsed_ms;
  const float swell = expf(-(t / BULGE_MS) * (t / BULGE_MS));
  const float settle = (t - SETTLE_DELAY_MS) / SETTLE_MS;
  return swell - SETTLE_DIP * expf(-settle * settle);
}
